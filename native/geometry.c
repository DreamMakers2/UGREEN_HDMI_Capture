/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "geometry.h"
#include <math.h>

static double bound(double x, double lo, double hi) { return fmin(hi, fmax(lo, x)); }

/* Largest centered output rectangle inside the source polygon, expressed as zoom.
 * Translation is applied in source pixel coordinates before user rotation.
 * A half-texel guard keeps arbitrary-angle bilinear footprints inside the source. */
static double safe_zoom(int w, int h, int ow, int oh, double theta,
                        double user, double tx, double ty, double guard)
{
    double c = cos(theta), s = sin(theta);
    double ux = cos(user)*tx - sin(user)*ty;
    double uy = sin(user)*tx + cos(user)*ty;
    double cx = -c*ux - s*uy, cy = s*ux - c*uy;
    double available_x = w/2.0 - fabs(cx) - guard;
    double available_y = h/2.0 - fabs(cy) - guard;
    if (available_x <= 0 || available_y <= 0) return 1e6;
    return fmax((fabs(c)*ow + fabs(s)*oh)/(2*available_x),
                (fabs(s)*ow + fabs(c)*oh)/(2*available_y));
}

struct ug_geometry ug_geometry_compute(struct ug_geometry_state *state,
    int w, int h, int angle, enum ug_crop crop,
    double tx, double ty, double roll, double margin, double pts)
{
    angle = (angle % 360 + 360) % 360;
    bool portrait = (angle >= 45 && angle < 135) || (angle >= 225 && angle < 315);
    int ow = portrait ? h : w, oh = portrait ? w : h;
    double user = angle * (acos(-1.0)/180.0);
    double theta = user + roll;
    double guard = angle % 90 || fabs(roll) > 1e-9 ? 0.5 : 0;
    double base = safe_zoom(w,h,ow,oh,user,user,0,0,angle%90 ? .5 : 0);
    double zoom = 1, fraction = 1;
    bool reset = !state->ready || state->angle != angle || state->crop != (int)crop ||
        state->width != w || state->height != h || pts < state->pts || pts-state->pts > .5;
    if (crop == UG_INTELLIGENT) {
        double needed = safe_zoom(w,h,ow,oh,theta,user,tx*w,ty*h,guard);
        double limit = base / (1-bound(margin,0,.25));
        double desired = bound(needed, base, limit);
        /* 10% zoom-in and 3% zoom-out per second, independent of FPS. */
        double dt = reset ? 0 : bound(pts-state->pts, 0, .1);
        zoom = reset ? base : bound(desired, state->zoom*exp(-.03*dt),
                                                  state->zoom*exp(.10*dt));
        zoom = bound(zoom, base, limit);
        if (needed > zoom + 1e-9) {
            /* Keep today's crop safe while it catches up: reduce correction. */
            double lo=0, hi=1;
            for (int i=0; i<24; i++) {
                double f=(lo+hi)/2;
                double z=safe_zoom(w,h,ow,oh,user+roll*f,user,tx*w*f,ty*h*f,
                                  angle%90 || fabs(roll*f)>1e-9 ? .5 : 0);
                if (z <= zoom) lo=f; else hi=f;
            }
            fraction=lo; tx*=lo; ty*=lo; roll*=lo; theta=user+roll;
        }
    } else if (crop == UG_FIT || crop == UG_FILL) {
        double bw=fabs(cos(theta))*w+fabs(sin(theta))*h;
        double bh=fabs(sin(theta))*w+fabs(cos(theta))*h;
        zoom = crop == UG_FIT ? fmin(ow/bw,oh/bh) : fmax(ow/bw,oh/bh);
    }
    *state=(struct ug_geometry_state){zoom,pts,angle,crop,w,h,true};
    double c=cos(theta), s=sin(theta);
    double ux=cos(user)*tx*w-sin(user)*ty*h;
    double uy=sin(user)*tx*w+cos(user)*ty*h;
    struct ug_geometry g={.width=ow,.height=oh,.zoom=zoom,.correction_fraction=fraction};
    g.matrix[0]= c*ow/(zoom*w); g.matrix[1]=s*oh/(zoom*w);
    g.matrix[2]=.5-(c*ow+s*oh)/(2*zoom*w)-(c*ux+s*uy)/w;
    g.matrix[3]=-s*ow/(zoom*h); g.matrix[4]=c*oh/(zoom*h);
    g.matrix[5]=.5-(-s*ow+c*oh)/(2*zoom*h)-(-s*ux+c*uy)/h;
    return g;
}
