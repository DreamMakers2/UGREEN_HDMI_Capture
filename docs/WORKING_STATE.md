# Processing implementation

## Objective and boundaries

Implement the approved Vulkan/libplacebo processing and stabilisation design.
The local software is built and tested. Physical capture, distinct source-frame
rate, latency, and reconnect acceptance remain open. Do not claim completion or
install the development build until those gates pass.

The installed capture service is still active and unchanged. Meson and
vulkan-headers installation was explicitly approved and completed. Temporary
service interruption, deployment, and a public repository push are not approved.

## Architecture

- Pinned mpv 0.41.0 with a small opt-in downstream patch; capture, recovery,
  Lua state/UI and presets remain outside the fork.
- V4L2/MJPEG software decode; optional hqdn3d; gpu-next/Vulkan linear-light
  geometry and nine tonal controls; libplacebo scaling; separate presentation.
- Stock mpv already supports arbitrary software-video rotation. Custom geometry
  composes translation/roll stabilisation, crop, orientation and render targets.
- OpenCV downsampled-luma LK/RANSAC; scale discarded; rigid SE(2) trajectory;
  causal pan-aware filtering, confidence rejection, bounded correction and
  rate-limited crop zoom. Portrait ranges are [45,135) and [225,315).
- Right-click opens the Lua panel without pausing. Preset entry overrides action
  keys temporarily. UI and hit-testing scale for HiDPI and 4K fullscreen.
- Native derivative and native tests are GPL-2.0-or-later; see native/COPYING.

## Verified evidence

- Native build succeeds on RTX 3080, NVIDIA 615.71.09, Vulkan 1.4.351,
  libplacebo 7.360.1, FFmpeg 9 and OpenCV 5.0.0.
- Geometry: all 360 angles and 64,440 composed motion cases pass containment,
  orientation, correction-bound and zoom-rate checks.
- Motion: confidence metrics, scale rejection, center-coordinate SE(2), scene
  cuts, variable timestamps, 60fps and sustained pans pass. Synthetic 320x180
  analysis alone measured 1.129ms mean / 1.304ms p95 over 599 frames.
- Real Vulkan pixels: neutral image, exact quarter turns, all nine independent
  tonal controls and corner-free composed arbitrary geometry pass.
- Native IPC: actual 150/175/200/173.3% targets, landscape/portrait dimensions,
  atomic invalid-map rejection and process continuity pass.
- Timed synthetic 1080p60 at 200% (3840x2160), 37-degree rotation, stabilisation,
  sharpening/grading and hqdn3d passes the 20-second gate: >=59 rendered fps,
  PTS progress within 0.25s and <=2 additional decoder/render drops. This is
  synthetic performance evidence, not physical capture or latency evidence.
- Lua real-window acceptance passes 800x600, 360x640, 640x360 and 4K fullscreen:
  repeated right-click/double-click, explicit pause, safe r0_test name entry,
  fullscreen Escape, display-scaled hit-testing, presets, runtime denoise,
  process continuity and restored session state. Screenshots visually reviewed.
- FFmpeg hqdn3d lacks runtime commands on this host; capability-probed labelled
  filter replacement works without stream restart. All-zero settings bypass it;
  epsilon substitutes prevent FFmpeg interpreting individual zeros as defaults.
- End-to-end video screenshots show cached processed pixels, rotation, target
  orientation and saturation changes; screenshot tests clean their own files.
- Shell/Lua syntax, launcher/watchdog/unit checks and git whitespace checks pass.
- Independent review found no remaining P0/P1 blocker. Final focused review
  covered new UI scaling, cached rendering and launcher isolation.

## Continuation

1. Obtain explicit approval to stop the live path/service temporarily, run the
   local custom build against 1080p/720p capture, then restore original service.
2. Validate physical rates, source uniqueness, latency, recovery and user visual
   acceptance. A changing source/timecode and physical reconnect may need user
   participation. CPU submit timing does not measure GPU completion or latency.
3. Resolve findings, update relevant evidence, and request deployment only when
   the concrete tested installation is ready. Public push remains unapproved.

Build output stays in ignored .build/native-build; pinned source remains under
.build/mpv-0.41.0 for continuation. Synthetic screenshots contain no capture data.
