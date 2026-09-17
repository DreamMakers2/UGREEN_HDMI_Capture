# UGREEN HDMI Capture

A Linux, video-only preview for UGREEN/MacroSilicon USB HDMI capture adapters.
It opens the V4L2/MJPEG device with a custom, separately built mpv 0.41
`gpu-next` Vulkan renderer. The application does not record or capture audio.

Native, synthetic, and approved physical validation have passed; see
[the working state](docs/WORKING_STATE.md) for the record. Final installation
or deployment still requires explicit user authorization.

The launcher requests 1920x1080 or 1280x720 MJPEG at 60 fps. Hardware testing
shows 1080p has about 30 usable frames per second: although the adapter
advertises 60, its direct V4L2 stream alternates full JPEGs with four-byte
stubs sharing a PTS. Valid JPEGs arrive every 32–36 ms, and FFmpeg independently
reports progressive 30 fps. At 720p it delivers 60 usable fps. The custom GPU
path has also passed a synthetic 1080p60 run, which is not adapter evidence.

The latest 10-second hardware runs rendered 1080p at 29.923 fps with a
2880x1620 target and 29.875 fps with the full 3840x2160 target. Full processing
at 720p rendered 59.953 fps at 2560x1440. All runs reported zero drops and no
renderer or Lua errors. No numerical glass-to-glass latency measurement has
been made.

| Control | Action |
| --- | --- |
| Right-click | Open or close the processing panel; it never pauses playback |
| Space | Pause or resume deliberately |
| `R` | Reconnect the current capture mode in a fresh mpv process |
| `F2` | Toggle 1080p and 720p capture modes |
| `F` or double-click | Toggle fullscreen when the panel is closed |
| Escape | Close the panel, then leave fullscreen |
| `[` / `]` | Select the previous or next named preset while the panel is open |
| Ctrl+S / Ctrl+L | Save or load the selected named preset |
| Close window | Keep the preview closed until the next USB connection |

The Lua panel controls rotation, crop policy, render scale, stabilisation,
denoise, and independent shadows, midtones, and highlights exposure,
saturation, and sharpness. Press Enter to type an exact value for a selected
slider. Settings survive reconnects within one USB activation. Named presets
are stored at `$XDG_CONFIG_HOME/ugreen-hdmi-capture/presets.json` (by default,
under `~/.config`).

Render scale from 150 to 200% creates a matching GPU intermediate target; it
does not merely enlarge the window. The final image is fitted to the display
separately. Stabilisation tracks small decoded-luma images on the CPU, while
full-resolution geometry and image processing run through Vulkan. It does not
generate interpolated frames.

- [Setup and troubleshooting](docs/SETUP.md)
- [Native implementation, build, and validation](native/README.md)
- [Maintenance notes](docs/MAINTENANCE.md)
- [Contribution checks](.github/CONTRIBUTING.md)
- [Security](.github/SECURITY.md)

The application is Apache 2.0 with Commons Clause. The separately marked
native mpv extension and its native tests are GPL-2.0-or-later; see
[LICENSE](LICENSE), [NOTICE](NOTICE), and [native/COPYING](native/COPYING).
