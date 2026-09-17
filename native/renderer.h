/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef UGREEN_RENDERER_H
#define UGREEN_RENDERER_H
#include <libplacebo/renderer.h>
#include <mpv/client.h>
struct mp_image;
struct ug_renderer;
struct ug_renderer *ug_create(pl_log log, pl_gpu gpu);
void ug_destroy(struct ug_renderer **r);
void ug_reset(struct ug_renderer *r);
bool ug_settings(struct ug_renderer *r, struct mpv_node *settings);
void ug_get_settings(struct ug_renderer *r, struct mpv_node *settings);
void ug_status(struct ug_renderer *r, struct mpv_node *status);
bool ug_screenshot(struct ug_renderer *r,struct pl_frame *target,
                   const struct pl_render_params *params);
bool ug_render(struct ug_renderer *r, struct mp_image *mpi, uint64_t frame_id,
               const struct pl_frame *image, struct pl_frame *target,
               const struct pl_render_params *params);
#endif
