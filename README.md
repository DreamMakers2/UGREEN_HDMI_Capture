# UGREEN HDMI Capture

A real-time, video-only Linux preview for UGREEN/MacroSilicon USB HDMI capture
adapters, with GPU image processing and configurable stabilisation. The Vulkan
implementation is installed, hardware-tested, and user-accepted.

## Processing

```text
V4L2 / MJPEG → FFmpeg decode → optional hqdn3d denoise
            → mpv gpu-next / libplacebo / Vulkan
            → rotation + stabilisation + crop + tonal processing
            → GPU upscale to an independent render target → display
```

- Rotation through the full 0–359° range in 1° or exact 90° steps.
- None, fit, fill and intelligent crop modes, with automatic portrait/landscape
  orientation and bounded, rate-limited stabilisation crop.
- Configurable translation/roll stabilisation using downsampled-luma OpenCV
  tracking and causal motion smoothing that follows sustained pans.
- Independent exposure, saturation and sharpness for shadows, midtones and
  highlights in one application-owned GLSL stage.
- True 150–200% GPU rendering, including intermediate factors such as 173.3%.
  Render resolution is independent of the final window/display size.
- Lua controls, named presets, session state, watchdog and fresh-process recovery.
  Repeated right-clicks open the panel without freezing or pausing playback.

The player is a separately built, minimally patched **mpv 0.41.0**. System mpv is
not replaced. Full-resolution geometry, grading, sharpening and scaling stay on
the GPU; only the small tracking image is analysed on the CPU. NVIDIA uses its
Linux Vulkan driver. Maxine/RTX Video is not required. The application does not
record audio/video or generate interpolated frames.

## Get started

Follow [Setup](docs/SETUP.md) to install dependencies, build the pinned player,
and install the launcher and user service. Use [Native implementation](native/README.md)
for build details, crop semantics and renderer checks.

| Control | Action |
| --- | --- |
| Right-click | Open the processing panel; never pauses |
| Space | Pause/resume deliberately |
| `R` | Reconnect the current mode in a fresh process |
| `F2` | Switch between 1080p and 720p capture |
| `F` | Toggle fullscreen |
| Double-left-click | Toggle fullscreen when the panel is closed |
| Escape | Close the panel, then leave fullscreen |
| Page Up / Page Down | Change panel page |
| Enter | Enter an exact value for the slider under the pointer |
| `[` / `]` | Select a named preset while the panel is open |
| Ctrl+S / Ctrl+L | Save/load the selected preset |
| Close window | Stay closed until the next USB connection |

The panel also provides Save, Load and New preset buttons. Settings survive
reconnects within one USB activation. Named presets are stored in
`$XDG_CONFIG_HOME/ugreen-hdmi-capture/presets.json` (normally under `~/.config`).

## Verified hardware behavior

The launcher requests MJPEG at 60 fps in both capture modes. On the tested adapter:

| Capture mode | Usable decoded rate | Full-processing render target | Measured render rate |
| --- | --- | --- | --- |
| 1920×1080 | About 30 fps | 3840×2160 (200%) | 29.875 fps |
| 1280×720 | About 60 fps | 2560×1440 (200%) | 59.953 fps |

These ten-second hardware runs reported zero frame drops. At 1080p, the adapter
advertises 60 fps but alternates full JPEGs with four-byte stubs; this is not
60 usable images per second. The GPU path separately passed synthetic 1080p60
processing. Reconnect, mode switching, repeated right-clicks and physical USB
unplug/replug passed. Numerical glass-to-glass latency remains unmeasured.
See [Maintenance](docs/MAINTENANCE.md) for test conditions and limits.

## Project information

- [Changes](CHANGELOG.md)
- [Contribution checks](.github/CONTRIBUTING.md)
- [Security](.github/SECURITY.md)

Application code uses Apache 2.0 with Commons Clause. The native mpv extension
and marked native tests use GPL-2.0-or-later. See [LICENSE](LICENSE),
[NOTICE](NOTICE) and [native/COPYING](native/COPYING).
