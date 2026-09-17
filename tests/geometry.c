/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../native/geometry.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void corners(struct ug_geometry g)
{
    for (int x=0;x<2;x++) for (int y=0;y<2;y++) {
        double u=g.matrix[0]*x+g.matrix[1]*y+g.matrix[2];
        double v=g.matrix[3]*x+g.matrix[4]*y+g.matrix[5];
        assert(u>=-2e-6 && u<=1+2e-6 && v>=-2e-6 && v<=1+2e-6);
    }
}
int main(void)
{
    for(int angle=0;angle<360;angle++) {
        struct ug_geometry_state s={0};
        struct ug_geometry g=ug_geometry_compute(&s,1920,1080,angle,UG_INTELLIGENT,0,0,0,.1,0);
        corners(g);
        int portrait=(angle>=45 && angle<135)||(angle>=225 && angle<315);
        assert(g.width==(portrait?1080:1920));
        assert(g.height==(portrait?1920:1080));
        if(angle%90==0) assert(fabs(g.zoom-1)<1e-9);
        double zoom=g.zoom;
        for(int i=1;i<180;i++) {
            g=ug_geometry_compute(&s,1920,1080,angle,UG_INTELLIGENT,
                .2*sin(i*.7),.12*cos(i*.9),.07*sin(i*.3),.1,i/60.0);
            corners(g);
            assert(g.zoom<=zoom*exp(.1/60)+1e-9);
            assert(g.zoom>=zoom*exp(-.03/60)-1e-9);
            assert(g.correction_fraction>=0 && g.correction_fraction<=1);
            zoom=g.zoom;
        }
    }
    struct ug_geometry_state s={0};
    struct ug_geometry g=ug_geometry_compute(&s,1920,1080,0,UG_NONE,0,0,0,0,0);
    assert(fabs(g.matrix[0]-1)<1e-6 && fabs(g.matrix[4]-1)<1e-6);
    assert(fabs(g.matrix[2])<1e-6 && fabs(g.matrix[5])<1e-6);
    g=ug_geometry_compute(&s,1920,1080,90,UG_NONE,0,0,0,0,0);
    /* Clockwise quarter-turn maps upper-left output into lower-left source. */
    assert(fabs(g.matrix[2])<1e-6 && fabs(g.matrix[5]-1)<1e-6);
    puts("PASS: 360 angles, 64440 combined motion bounds, zoom rates, orientation, exact turns");
}
