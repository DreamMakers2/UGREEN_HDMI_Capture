# Maintenance

Keep this hobby project small. The launcher and recovery script are in `src/`,
the processing-panel modules are in `src/lua/`, the user units are in
`systemd/`, the downstream mpv patch and native renderer are in `native/`, and
focused checks are in `tests/`. Run the relevant checks in
[Contributing](../.github/CONTRIBUTING.md) after a change.

## Behavior to preserve

- A USB activation starts an MJPEG 1080p request at 60 fps, with video only and
  no playback controls. The requested mode is not a validated physical rate.
- `R` starts a fresh process in the same mode. `F2` switches the 1080p and 720p
  requests for the activation. Lua exit codes 10 and 11 select those modes.
- The timestamp watchdog handles ten seconds without progress while respecting
  deliberate pause and stop. Corruption with advancing timestamps still needs
  `R` or `F2`.
- Right-click opens the processing panel and never pauses. Fullscreen, presets,
  numeric values, and session state follow the controls documented in the
  README.
- Normal window close keeps the preview closed until USB removal or an explicit
  service restart.

## Evidence and limits

The original hardware repair reproduced corrupted BIOS frames with both direct
mpv and FFmpeg capture. Switching modes restored readable output. Replacing a
live V4L2 file in mpv 0.41/FFmpeg 9 crashed, so recovery deliberately opens a
fresh process.

The custom native build, Vulkan shader, geometry, OpenCV motion, and synthetic
native mpv checks pass. The latter includes a timed 1080p60, 200%-scale,
denoise run and establishes GPU-pipeline behavior only.

Approved 10-second hardware runs passed with zero drops and no renderer or Lua
errors: 1080p at 150% rendered 29.923 fps (2880x1620); full 1080p processing
rendered 29.875 fps (3840x2160); and full 720p processing rendered 59.953 fps
(2560x1440). The full test used 37-degree stabilised processing, neutral tonal
controls except 0.4 sharpness, and hqdn3d `1.5:1:2:1`. Right-click, pause,
`R`, `F2`, PID/state persistence, and the closed-window behavior all passed.
The user's visual feedback was positive.

Direct V4L2 inspection explains the 1080p result: its advertised 60 fps stream
alternates about 530 KB JPEGs and four-byte stubs sharing paired PTS, so only
the 32–36 ms valid JPEGs provide usable progressive frames. Standalone FFmpeg independently
decodes progressive frames at about 30 per second. The 720p stream provides usable 60 fps. The approved
unplug/replug test also passed: removal exited the old launcher cleanly, and
the reappeared device opened a fresh default 1080p activation at 29.835 fps
over five seconds with zero drops and no runtime errors.

Keep synthetic results and hardware observations separate in commits, issues,
and documentation. No numerical glass-to-glass latency measurement exists.
Do not derive latency from `cpu_submit_ms`: it is CPU analysis/submission time,
not GPU completion or capture-to-display latency.

## Installed copies

Installed desktop files are independent of the checkout. Rebuild and install
an update through [Setup](SETUP.md), stopping the existing preview first. Keep
`AGENTS.md` and local `.codex/` settings out of version control.

The 2026-09-17 user installation was explicitly approved and verified. Its
custom-player executable and Lua/launcher files match the tested build. Installed
right-click/pause, R and both F2 mode transitions passed; a 2160x3840 portrait
render target sustained 29.98 fps without drops. The service was left active in
default 1080 mode. System mpv and the existing user units were not replaced.

The user completed their own testing and accepted the new solution on
2026-09-17, then authorized publication to the repository’s `main` branch.
