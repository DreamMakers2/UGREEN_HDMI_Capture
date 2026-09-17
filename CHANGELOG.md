# Changes

## 2026-09-17 — Vulkan processing and stabilisation

Replaces the plain mpv preview backend with a pinned mpv 0.41.0 `gpu-next`
extension using libplacebo and Vulkan. V4L2/MJPEG capture and fresh-process
recovery remain the foundation.

- Deterministic Lua input fixes repeated-right-click pause/freeze behavior.
- Adds full-range rotation, four crop policies and automatic orientation.
- Adds configurable OpenCV translation/roll stabilisation and causal smoothing.
- Adds denoise and independent exposure, saturation and sharpness in three tonal
  zones, plus true 150–200% intermediate rendering with GPU scaling.
- Adds a display-scaled processing panel, exact numeric entry, named presets and
  settings persistence across reconnects within a USB activation.
- Keeps capture, UI, state and recovery outside the minimal downstream mpv patch.
- Validates synthetic 1080p60 rendering, real capture, controls and physical
  reconnect. Observed usable device rates are 1080p30 and 720p60; measured
  glass-to-glass latency is not available.

Installed, verified and accepted by the user. The native extension and its
marked tests have a GPL-2.0-or-later license exception; application licensing is
unchanged. See [Maintenance](docs/MAINTENANCE.md) for evidence.

## 2026-09-16 — Initial public release

Video-only Linux preview with USB-triggered launch, explicit capture modes,
R/F2 fresh-process recovery and a timestamp watchdog.
