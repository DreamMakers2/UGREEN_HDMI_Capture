/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * CPU frame-to-frame motion estimation for the preview stabilizer.
 *
 * This file is deliberately GPL-2.0-or-later.  It is used with a patched
 * mpv build and is not covered by this repository's Apache/Commons-Clause
 * license.
 */

#ifndef UGREEN_HDMI_CAPTURE_MOTION_H
#define UGREEN_HDMI_CAPTURE_MOTION_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct UgreenMotion UgreenMotion;

typedef struct UgreenMotionConfig {
    int enabled;
    /* [0, 1]: blend from no correction to the estimated correction. */
    float strength;
    /* Causal smoothing horizon in seconds; zero disables smoothing. */
    float smoothing_seconds;
    /* [0, .25]: retained for the renderer's crop policy and reporting. */
    float max_margin;
    /* Increment to invalidate accumulated analysis state, including after a
     * material change to the caller's denoise processing. */
    uint64_t reset_generation;
} UgreenMotionConfig;

typedef struct UgreenMotionResult {
    /* Translation in fractions of analysis image width and height. */
    float translation_x;
    float translation_y;
    /* Counter-rotation in radians, using image coordinates (x right, y down). */
    float roll_radians;
    /* Non-zero only when this frame has a reliable motion estimate. */
    int valid;
    int track_count;
    int inlier_count;
    float inlier_ratio;
    float median_reprojection_error;
    /* Non-zero when the current image starts a new scene. */
    int scene_cut;
} UgreenMotionResult;

/* The caller owns the grayscale frame and may reuse it after this returns. */
UgreenMotion *ugreen_motion_create(void);
void ugreen_motion_destroy(UgreenMotion *motion);

/*
 * Process one 8-bit grayscale image synchronously.  width, height and stride
 * describe the already-downscaled analysis image; timestamp_seconds must be
 * monotonic for smoothing.  The first frame establishes a reference and
 * returns an identity result.
 */
UgreenMotionResult ugreen_motion_process(UgreenMotion *motion,
                                         const uint8_t *gray,
                                         int width,
                                         int height,
                                         int stride,
                                         double timestamp_seconds,
                                         const UgreenMotionConfig *config);

#ifdef __cplusplus
}
#endif

#endif
