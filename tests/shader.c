/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Real Vulkan shader execution against independent pixel expectations. */
#include <libplacebo/vulkan.h>
#include <libplacebo/shaders/custom.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../native/geometry.h"
static const char source_code[]=
#include "processing.inc"
;

static void run(pl_gpu gpu,pl_dispatch dispatch,pl_tex input,pl_tex output,
                struct ug_geometry g,float *exposure,float *saturation,float *sharpness)
{
    float size[2]={g.width,g.height};
    struct pl_shader_var vars[]={
        {.var=pl_var_vec2("output_size"),.data=size,.dynamic=true},
        {.var=pl_var_vec3("map_x"),.data=g.matrix,.dynamic=true},
        {.var=pl_var_vec3("map_y"),.data=g.matrix+3,.dynamic=true},
        {.var=pl_var_vec3("exposure"),.data=exposure,.dynamic=true},
        {.var=pl_var_vec3("saturation"),.data=saturation,.dynamic=true},
        {.var=pl_var_vec3("sharpness"),.data=sharpness,.dynamic=true}};
    struct pl_shader_desc desc={.desc={.name="source",.type=PL_DESC_SAMPLED_TEX},
        .binding={.object=input,.address_mode=PL_TEX_ADDRESS_CLAMP,.sample_mode=PL_TEX_SAMPLE_LINEAR}};
    pl_shader sh=pl_dispatch_begin(dispatch);
    assert(pl_shader_custom(sh,&(struct pl_custom_shader){.header=source_code,
        .body="color=process();",.input=PL_SHADER_SIG_NONE,.output=PL_SHADER_SIG_COLOR,
        .variables=vars,.num_variables=6,.descriptors=&desc,.num_descriptors=1}));
    assert(pl_dispatch_finish(dispatch,pl_dispatch_params(.shader=&sh,.target=output)));
    (void)gpu;
}
int main(void)
{
    pl_log log=pl_log_create(PL_API_VER,pl_log_params(.log_cb=pl_log_simple,.log_priv=stderr,.log_level=PL_LOG_WARN));
    pl_vulkan vk=pl_vulkan_create(log,pl_vulkan_params(.allow_software=false)); assert(vk);
    pl_gpu gpu=vk->gpu; pl_dispatch dp=pl_dispatch_create(log,gpu);
    pl_fmt fmt=pl_find_fmt(gpu,PL_FMT_FLOAT,4,32,32,PL_FMT_CAP_SAMPLEABLE|PL_FMT_CAP_RENDERABLE|PL_FMT_CAP_LINEAR|PL_FMT_CAP_HOST_READABLE);
    assert(fmt && fmt->texel_size==16);
    float pixels[11][17][4],result[17*11*4];
    for(int y=0;y<11;y++)for(int x=0;x<17;x++) {
        pixels[y][x][0]=x/32.0; pixels[y][x][1]=y/32.0;
        pixels[y][x][2]=.125; pixels[y][x][3]=1;
    }
    pl_tex input=pl_tex_create(gpu,pl_tex_params(.w=17,.h=11,.format=fmt,.sampleable=true,.host_writable=true,.initial_data=pixels));assert(input);
    pl_tex output=NULL;
    float exposure[3]={0},sat[3]={1,1,1},sharp[3]={0};
    struct ug_geometry_state state={0};
    for(int angle=0;angle<360;angle+=90) {
        struct ug_geometry g=ug_geometry_compute(&state,17,11,angle,UG_NONE,0,0,0,0,0);
        assert(pl_tex_recreate(gpu,&output,pl_tex_params(.w=g.width,.h=g.height,.format=fmt,.renderable=true,.host_readable=true)));
        run(gpu,dp,input,output,g,exposure,sat,sharp);
        assert(pl_tex_download(gpu,pl_tex_transfer_params(.tex=output,.ptr=result)));
        for(int y=0;y<g.height;y++)for(int x=0;x<g.width;x++) {
            int sx=x,sy=y;
            if(angle==90){sx=y;sy=10-x;}
            if(angle==180){sx=16-x;sy=10-y;}
            if(angle==270){sx=16-y;sy=x;}
            for(int c=0;c<4;c++) assert(fabs(result[(y*g.width+x)*4+c]-pixels[sy][sx][c])<2e-5);
        }
    }
    struct ug_geometry g=ug_geometry_compute(&state,17,11,0,UG_NONE,0,0,0,0,0);
    assert(pl_tex_recreate(gpu,&output,pl_tex_params(.w=17,.h=11,.format=fmt,.renderable=true,.host_readable=true)));
    for(int i=0;i<3;i++)exposure[i]=1;
    run(gpu,dp,input,output,g,exposure,sat,sharp);
    assert(pl_tex_download(gpu,pl_tex_transfer_params(.tex=output,.ptr=result)));
    for(int y=0;y<11;y++)for(int x=0;x<17;x++)for(int c=0;c<3;c++)
        assert(fabs(result[(y*17+x)*4+c]-2*pixels[y][x][c])<2e-5);
    for(int i=0;i<3;i++){exposure[i]=0;sat[i]=0;}
    run(gpu,dp,input,output,g,exposure,sat,sharp);
    assert(pl_tex_download(gpu,pl_tex_transfer_params(.tex=output,.ptr=result)));
    for(int i=0;i<17*11;i++) {
        assert(fabs(result[i*4]-result[i*4+1])<2e-5);
        assert(fabs(result[i*4]-result[i*4+2])<2e-5);
    }
    /* Isolate each tonal mask at a known luminance: shadow, midtone, highlight. */
    const float levels[3]={.01f,.25f,.9f};
    for(int zone=0;zone<3;zone++) {
        float level=levels[zone];
        for(int y=0;y<11;y++)for(int x=0;x<17;x++) {
            pixels[y][x][0]=level*1.5f;
            pixels[y][x][1]=level*.9f;
            pixels[y][x][2]=level*(1-.2126f*1.5f-.7152f*.9f)/.0722f;
        }
        assert(pl_tex_upload(gpu,pl_tex_transfer_params(.tex=input,.ptr=pixels)));
        for(int selected=0;selected<3;selected++) {
            for(int i=0;i<3;i++){exposure[i]=i==selected?1:0;sat[i]=1;sharp[i]=0;}
            run(gpu,dp,input,output,g,exposure,sat,sharp);
            assert(pl_tex_download(gpu,pl_tex_transfer_params(.tex=output,.ptr=result)));
            for(int c=0;c<3;c++)
                assert(fabs(result[c]-pixels[0][0][c]*(zone==selected?2:1))<1e-4);
            for(int i=0;i<3;i++){exposure[i]=0;sat[i]=i==selected?0:1;}
            run(gpu,dp,input,output,g,exposure,sat,sharp);
            assert(pl_tex_download(gpu,pl_tex_transfer_params(.tex=output,.ptr=result)));
            for(int c=0;c<3;c++)
                assert(fabs(result[c]-(zone==selected?level:pixels[0][0][c]))<1e-4);
        }
        /* Non-extremal centre pixel: a bounded sharpness response is observable. */
        for(int y=0;y<11;y++)for(int x=0;x<17;x++)for(int c=0;c<3;c++)pixels[y][x][c]=level*.8f;
        for(int c=0;c<3;c++){pixels[5][8][c]=level;pixels[5][9][c]=level*1.8f;}
        assert(pl_tex_upload(gpu,pl_tex_transfer_params(.tex=input,.ptr=pixels)));
        for(int selected=0;selected<3;selected++) {
            for(int i=0;i<3;i++){exposure[i]=0;sat[i]=1;sharp[i]=i==selected?1:0;}
            run(gpu,dp,input,output,g,exposure,sat,sharp);
            assert(pl_tex_download(gpu,pl_tex_transfer_params(.tex=output,.ptr=result)));
            float expected=zone==selected?level*.95f:level;
            assert(fabs(result[(5*17+8)*4]-expected)<1e-4);
        }
    }
    /* A uniform white source must stay corner-free under arbitrary composed motion. */
    for(int y=0;y<11;y++)for(int x=0;x<17;x++)for(int c=0;c<4;c++)pixels[y][x][c]=1;
    assert(pl_tex_upload(gpu,pl_tex_transfer_params(.tex=input,.ptr=pixels)));
    for(int i=0;i<3;i++){exposure[i]=0;sat[i]=1;sharp[i]=0;}
    for(int angle=0;angle<360;angle+=7) {
        g=ug_geometry_compute(&state,17,11,angle,UG_INTELLIGENT,.08,-.04,.02,.15,angle/60.0);
        assert(pl_tex_recreate(gpu,&output,pl_tex_params(.w=g.width,.h=g.height,.format=fmt,.renderable=true,.host_readable=true)));
        run(gpu,dp,input,output,g,exposure,sat,sharp);
        assert(pl_tex_download(gpu,pl_tex_transfer_params(.tex=output,.ptr=result)));
        for(int i=0;i<17*11*4;i++)assert(fabs(result[i]-1)<1e-5);
    }
    pl_tex_destroy(gpu,&input);pl_tex_destroy(gpu,&output);pl_dispatch_destroy(&dp);
    pl_vulkan_destroy(&vk);pl_log_destroy(&log);
    puts("PASS: Vulkan shader neutral pixels, exact quarter-turn orientation, independent nine tonal controls, corner-free arbitrary composed geometry");
}
