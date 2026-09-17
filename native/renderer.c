/* SPDX-License-Identifier: GPL-2.0-or-later
 * UGREEN-only processing; capture, timing, presentation and UI remain mpv/Lua.
 */
#include "renderer.h"
#include "geometry.h"
#include "motion.h"
#include "misc/node.h"
#include "video/mp_image.h"
#include "osdep/timer.h"
#include <libplacebo/dispatch.h>
#include <libplacebo/shaders/custom.h>
#include <libplacebo/filters.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char shader_source[] =
#include "processing.inc"
;
static const char *crop_names[]={"none","fit","fill","intelligent"};
static const char *zone_names[]={"shadows","midtones","highlights"};
struct ug_settings {
    int angle, crop;
    float scale, exposure[3], saturation[3], sharpness[3];
    UgreenMotionConfig motion;
};
struct ug_renderer {
    pl_gpu gpu; pl_renderer renderer; pl_dispatch dispatch;
    pl_tex linear, geometry, scaled;
    struct ug_settings config;
    UgreenMotion *motion; UgreenMotionResult correction;
    struct ug_geometry_state geometry_state;
    struct ug_geometry transform;
    uint64_t last_frame, rendered_frames, generation;
    int source_w, source_h, presentation_w, presentation_h;
    double analysis_ms, submit_ms, pts;
    bool have_frame, supported_luma, linear_ready;
    uint8_t gray[320*320];
};

static bool number(struct mpv_node *map,const char *key,double lo,double hi,double *out)
{
    struct mpv_node *v=node_map_get(map,key);
    if (!v) return false;
    double n=v->format==MPV_FORMAT_DOUBLE?v->u.double_:
             v->format==MPV_FORMAT_INT64?(double)v->u.int64:NAN;
    if (!isfinite(n) || n<lo || n>hi) return false;
    *out=n; return true;
}
struct ug_renderer *ug_create(pl_log log,pl_gpu gpu)
{
    struct ug_renderer *r=calloc(1,sizeof(*r));
    if (!r) return NULL;
    r->gpu=gpu; r->renderer=pl_renderer_create(log,gpu);
    r->dispatch=pl_dispatch_create(log,gpu); r->motion=ugreen_motion_create();
    r->config=(struct ug_settings){.crop=UG_INTELLIGENT,.scale=1.5,
        .saturation={1,1,1},.motion={.strength=.8,.smoothing_seconds=.25,.max_margin=.1}};
    if (!r->renderer || !r->dispatch || !r->motion) { ug_destroy(&r); return NULL; }
    return r;
}
void ug_destroy(struct ug_renderer **ptr)
{
    struct ug_renderer *r=*ptr; if (!r) return;
    ugreen_motion_destroy(r->motion);
    pl_tex_destroy(r->gpu,&r->linear); pl_tex_destroy(r->gpu,&r->geometry);
    pl_tex_destroy(r->gpu,&r->scaled); pl_renderer_destroy(&r->renderer);
    pl_dispatch_destroy(&r->dispatch); free(r); *ptr=NULL;
}
void ug_reset(struct ug_renderer *r)
{
    if (!r) return;
    r->generation++; r->have_frame=false; r->linear_ready=false; r->geometry_state.ready=false;
    r->correction=(UgreenMotionResult){0}; pl_renderer_flush_cache(r->renderer);
}
bool ug_settings(struct ug_renderer *r,struct mpv_node *node)
{
    if (!node || node->format!=MPV_FORMAT_NODE_MAP) return false;
    struct ug_settings s=r->config; double n;
    if (!number(node,"angle",0,359,&n) || n!=floor(n)) return false;
    s.angle=n;
    if (!number(node,"scale",1.5,2,&n)) return false;
    s.scale=n;
    struct mpv_node *v=node_map_get(node,"crop");
    if (!v || v->format!=MPV_FORMAT_STRING) return false;
    s.crop=-1; for (int i=0;i<4;i++) if (!strcmp(v->u.string,crop_names[i])) s.crop=i;
    if (s.crop<0) return false;
    v=node_map_get(node,"stabilize");
    if (!v || v->format!=MPV_FORMAT_FLAG) return false;
    s.motion.enabled=v->u.flag;
    if (!number(node,"strength",0,1,&n)) return false;
    s.motion.strength=n;
    if (!number(node,"smoothing",0,2,&n)) return false;
    s.motion.smoothing_seconds=n;
    if (!number(node,"margin",0,.25,&n)) return false;
    s.motion.max_margin=n;
    if (!number(node,"reset",0,9007199254740991.0,&n) || n!=floor(n)) return false;
    s.motion.reset_generation=n;
    for (int i=0;i<3;i++) {
        v=node_map_get(node,zone_names[i]);
        if (!v || v->format!=MPV_FORMAT_NODE_MAP) return false;
        if (!number(v,"exposure",-4,4,&n)) return false;
    s.exposure[i]=n;
        if (!number(v,"saturation",0,2,&n)) return false;
    s.saturation[i]=n;
        if (!number(v,"sharpness",0,2,&n)) return false;
    s.sharpness[i]=n;
    }
    if (s.motion.enabled!=r->config.motion.enabled ||
        s.motion.reset_generation!=r->config.motion.reset_generation) ug_reset(r);
    r->config=s; return true;
}
void ug_get_settings(struct ug_renderer *r,struct mpv_node *out)
{
    struct ug_settings *s=&r->config;
    node_init(out,MPV_FORMAT_NODE_MAP,NULL);
    node_map_add_int64(out,"angle",s->angle); node_map_add_string(out,"crop",crop_names[s->crop]);
    node_map_add_double(out,"scale",s->scale); node_map_add_flag(out,"stabilize",s->motion.enabled);
    node_map_add_double(out,"strength",s->motion.strength);
    node_map_add_double(out,"smoothing",s->motion.smoothing_seconds);
    node_map_add_double(out,"margin",s->motion.max_margin);
    node_map_add_int64(out,"reset",s->motion.reset_generation);
    for (int i=0;i<3;i++) {
        struct mpv_node *z=node_map_add(out,zone_names[i],MPV_FORMAT_NODE_MAP);
        node_map_add_double(z,"exposure",s->exposure[i]);
        node_map_add_double(z,"saturation",s->saturation[i]);
        node_map_add_double(z,"sharpness",s->sharpness[i]);
    }
}
void ug_status(struct ug_renderer *r,struct mpv_node *out)
{
    node_init(out,MPV_FORMAT_NODE_MAP,NULL);
    node_map_add_string(out,"backend","gpu-next/libplacebo");
    node_map_add_int64(out,"render_width",r->scaled?r->scaled->params.w:0);
    node_map_add_int64(out,"render_height",r->scaled?r->scaled->params.h:0);
    node_map_add_int64(out,"presentation_width",r->presentation_w);
    node_map_add_int64(out,"presentation_height",r->presentation_h);
    node_map_add_int64(out,"rendered_frames",r->rendered_frames);
    node_map_add_double(out,"pts",r->pts);
    node_map_add_double(out,"analysis_ms",r->analysis_ms);
    node_map_add_double(out,"cpu_submit_ms",r->submit_ms);
    node_map_add_double(out,"zoom",r->transform.zoom);
    node_map_add_double(out,"correction_fraction",r->transform.correction_fraction);
    node_map_add_flag(out,"tracking_valid",r->correction.valid);
    node_map_add_flag(out,"supported_luma",r->supported_luma);
    node_map_add_int64(out,"tracks",r->correction.track_count);
    node_map_add_double(out,"inlier_ratio",r->correction.inlier_ratio);
    node_map_add_double(out,"reprojection_error",r->correction.median_reprojection_error);
}
static bool texture(struct ug_renderer *r,pl_tex *tex,int w,int h)
{
    pl_fmt fmt=pl_find_fmt(r->gpu,PL_FMT_FLOAT,4,16,0,
        PL_FMT_CAP_SAMPLEABLE|PL_FMT_CAP_RENDERABLE|PL_FMT_CAP_LINEAR);
    return fmt && pl_tex_recreate(r->gpu,tex,pl_tex_params(.w=w,.h=h,.format=fmt,
        .sampleable=true,.renderable=true));
}
static struct pl_frame rgb_frame(pl_tex tex)
{
    struct pl_color_space space=pl_color_space_srgb; space.transfer=PL_COLOR_TRC_LINEAR;
    return (struct pl_frame){.num_planes=1,.planes={{.texture=tex,.components=4,
        .component_mapping={0,1,2,3}}},.repr=pl_color_repr_rgb,.color=space};
}
static void analyze(struct ug_renderer *r,struct mp_image *mpi)
{
    struct UgreenMotionConfig config=r->config.motion;
    config.reset_generation+=r->generation;
    r->supported_luma=(mpi->fmt.flags & MP_IMGFLAG_YUV_P) &&
        mpi->fmt.comps[0].size==8 && mpi->fmt.comps[0].plane==0;
    if (!config.enabled || !r->supported_luma) {r->correction=(UgreenMotionResult){0};return;}
    int w=mpi->w<320?mpi->w:320, h=(int)lround((double)mpi->h*w/mpi->w);
    if (h>320 || h<1) {r->supported_luma=false;return;}
    /* Area averaging decoded luma; no RGB conversion, extra full frame or readback. */
    for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
        int x0=x*mpi->w/w,x1=(x+1)*mpi->w/w;
        int y0=y*mpi->h/h,y1=(y+1)*mpi->h/h;
        unsigned sum=0,count=0;
        for (int yy=y0;yy<y1;yy++) for (int xx=x0;xx<x1;xx++) {
            int row=mpi->params.vflip ? mpi->h-1-yy : yy;
            sum+=mpi->planes[0][row*mpi->stride[0]+xx]; count++;
        }
        r->gray[y*w+x]=sum/count;
    }
    r->correction=ugreen_motion_process(r->motion,r->gray,w,h,w,mpi->pts,&config);
}
static bool present(struct ug_renderer *r,struct pl_frame *target,
                    const struct pl_render_params *params,bool update_metrics)
{
    if (!r->scaled) return false;
    struct pl_render_params presentation=*params;
    presentation.hooks=NULL; presentation.num_hooks=0; presentation.distort_params=NULL;
    presentation.color_adjustment=NULL; presentation.deband_params=NULL;
    presentation.sigmoid_params=NULL; presentation.peak_detect_params=NULL;
    presentation.frame_mixer=NULL;
    /* Fit the completed oriented render target independently of mpv's source aspect. */
    int rw=r->scaled->params.w,rh=r->scaled->params.h;
    int tw=target->planes[0].texture->params.w,th=target->planes[0].texture->params.h;
    double factor=fmin((double)tw/rw,(double)th/rh);
    double dw=rw*factor,dh=rh*factor;
    target->crop=(pl_rect2df){(tw-dw)/2,(th-dh)/2,(tw+dw)/2,(th+dh)/2};
    if (update_metrics) {
        r->presentation_w=lround(dw); r->presentation_h=lround(dh);
    }
    struct pl_frame scaled=rgb_frame(r->scaled);
    return pl_render_image(r->renderer,&scaled,target,&presentation);
}
bool ug_screenshot(struct ug_renderer *r,struct pl_frame *target,
                   const struct pl_render_params *params)
{
    return present(r,target,params,false);
}
bool ug_render(struct ug_renderer *r,struct mp_image *mpi,uint64_t frame_id,
               const struct pl_frame *image,struct pl_frame *target,
               const struct pl_render_params *params)
{
    double start=mp_time_sec();
    if (r->source_w!=mpi->w || r->source_h!=mpi->h) ug_reset(r);
    r->source_w=mpi->w; r->source_h=mpi->h;
    bool fresh=!r->have_frame || frame_id!=r->last_frame;
    bool valid_pts=isfinite(mpi->pts) && mpi->pts!=MP_NOPTS_VALUE;
    double pts=valid_pts ? mpi->pts : start;
    if (!valid_pts) ug_reset(r);
    if (fresh) {
        double t=mp_time_sec();
        if (valid_pts) analyze(r,mpi);
        r->analysis_ms=(mp_time_sec()-t)*1000;
        r->last_frame=frame_id; r->have_frame=true; r->rendered_frames++;
    }
    r->pts=valid_pts ? mpi->pts : 0;
    r->transform=ug_geometry_compute(&r->geometry_state,mpi->w,mpi->h,
        r->config.angle,r->config.crop,r->correction.translation_x,
        r->correction.translation_y,r->correction.roll_radians,
        r->config.motion.enabled?r->config.motion.max_margin:0,pts);
    int w=r->transform.width,h=r->transform.height;
    int rw=lround(w*r->config.scale),rh=lround(h*r->config.scale);
    if (!texture(r,&r->linear,mpi->w,mpi->h) || !texture(r,&r->geometry,w,h) ||
        !texture(r,&r->scaled,rw,rh)) return false;
    struct pl_render_params plain=pl_render_default_params;
    plain.dither_params=NULL; plain.peak_detect_params=NULL;
    struct pl_frame input=*image; input.crop=(pl_rect2df){0,0,mpi->w,mpi->h};
    input.rotation=PL_ROTATION_0; input.num_overlays=0;
    if (mpi->params.vflip)
        for (int i=0;i<input.num_planes;i++) input.planes[i].flipped=!input.planes[i].flipped;
    struct pl_frame linear=rgb_frame(r->linear);
    if (fresh || !r->linear_ready) {
        if (!pl_render_image(r->renderer,&input,&linear,&plain)) return false;
        r->linear_ready=true;
    }
    pl_shader shader=pl_dispatch_begin(r->dispatch);
    float size[2]={w,h};
    struct pl_shader_var vars[]={
        {.var=pl_var_vec2("output_size"),.data=size,.dynamic=true},
        {.var=pl_var_vec3("map_x"),.data=r->transform.matrix,.dynamic=true},
        {.var=pl_var_vec3("map_y"),.data=r->transform.matrix+3,.dynamic=true},
        {.var=pl_var_vec3("exposure"),.data=r->config.exposure,.dynamic=true},
        {.var=pl_var_vec3("saturation"),.data=r->config.saturation,.dynamic=true},
        {.var=pl_var_vec3("sharpness"),.data=r->config.sharpness,.dynamic=true},
    };
    struct pl_shader_desc desc={.desc={.name="source",.type=PL_DESC_SAMPLED_TEX},
        .binding={.object=r->linear,.address_mode=PL_TEX_ADDRESS_CLAMP,.sample_mode=PL_TEX_SAMPLE_LINEAR}};
    bool ok=pl_shader_custom(shader,&(struct pl_custom_shader){.header=shader_source,
        .body="color=process();",.description="UGREEN linear geometry and tonal processing",
        .input=PL_SHADER_SIG_NONE,.output=PL_SHADER_SIG_COLOR,.descriptors=&desc,.num_descriptors=1,
        .variables=vars,.num_variables=sizeof(vars)/sizeof(vars[0])});
    if (!ok) {pl_dispatch_abort(r->dispatch,&shader);return false;}
    if (!pl_dispatch_finish(r->dispatch,pl_dispatch_params(.shader=&shader,.target=r->geometry))) return false;
    struct pl_frame geometry=rgb_frame(r->geometry),scaled=rgb_frame(r->scaled);
    plain.upscaler=&pl_filter_ewa_lanczos; plain.downscaler=&pl_filter_lanczos;
    if (!pl_render_image(r->renderer,&geometry,&scaled,&plain)) return false;
    ok=present(r,target,params,true);
    r->submit_ms=(mp_time_sec()-start)*1000;
    return ok;
}
