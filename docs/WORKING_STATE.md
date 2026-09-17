# Processing implementation

## Objective and boundaries

Implement the approved Vulkan/libplacebo processing and stabilisation design.
The local software and physical capture/recovery tests pass. The user confirmed
the clock image looks good. Numerical glass-to-glass latency and distinct-source
image cadence (rather than decoded-frame cadence) have not been measured.
Installation of the new build is the remaining approval gate.

The installed capture service is active and unchanged. Meson/vulkan-headers and
temporary service interruption for hardware tests were explicitly approved.
Every isolated test restored the original path/service. Deployment and a public
repository push are not approved.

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

## Physical evidence (2026-09-17)

- Approved isolated launcher test: 1080 baseline 150% at 29.923 fps; full
  processing 200% at 29.875 fps and 3840x2160; 720 full processing at 59.953 fps
  and 2560x1440. Ten-second windows, zero decoder/render/delayed drops.
- Full processing used 37-degree rotation, stabilisation, sharpness 0.4 in all
  zones, and hqdn3d 1.5:1:2:1. No renderer or Lua runtime errors.
- 1080's advertised 60 fps is misleading: V4L2 verbose shows full ~530KB JPEGs
  alternating with 4-byte stub buffers at the same timestamp per pair. Usable
  JPEG timestamps advance 32–36ms. Standalone FFmpeg confirms progressive 30fps.
  V4L2's ~60 dequeues/s therefore does not prove 60 images/s. 720 delivers 60fps.
- Repeated right clicks never paused; Space did. R/F2 started fresh processes
  while retaining settings. Close left the launcher waiting for unplug.
- User physically unplugged/reconnected: old launcher exited normally; fresh
  activation opened default 1080 at 29.835 fps with zero drops. The harness
  emulates the unchanged path unit launching the uninstalled build on reconnect.
- User clock feedback: "yes its good". No numerical latency or source-frame
  uniqueness claim. CPU submit timing is not GPU completion or display latency.
- Hardware checks: `python tests/hardware.py --run` and
  `python tests/hardware.py --run --reconnect --duration 5`. Explicit permission
  is required because these temporarily stop and restore live user units.

## Continuation

1. Request installation of the tested binary and application files, followed by
   a controlled service restart. Do not replace system mpv.
2. Validate installed behavior and update final status. Public push remains
   unapproved. Do not claim a measured glass-to-glass latency.

Build output stays in ignored .build/native-build; pinned source remains under
.build/mpv-0.41.0 for continuation. Synthetic screenshots contain no capture data.
