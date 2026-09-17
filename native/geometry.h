/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef UGREEN_GEOMETRY_H
#define UGREEN_GEOMETRY_H
#include <stdbool.h>
enum ug_crop { UG_NONE, UG_FIT, UG_FILL, UG_INTELLIGENT };
struct ug_geometry {
    int width, height;
    /* Row-major inverse map from output UV to source UV. */
    float matrix[6];
    double zoom, correction_fraction;
};
struct ug_geometry_state { double zoom, pts; int angle, crop, width, height; bool ready; };
struct ug_geometry ug_geometry_compute(struct ug_geometry_state *state,
    int width, int height, int angle, enum ug_crop crop,
    double tx, double ty, double roll, double margin, double pts);
#endif
