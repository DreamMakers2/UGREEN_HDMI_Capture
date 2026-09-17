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
mpv and FFmpeg capture. Switching modes restored readable output. The prior
physical checks passed at 1080p30 and 720p30, including `R`, `F2`, pause, close,
and fresh-process recovery. Replacing a live V4L2 file in mpv 0.41/FFmpeg 9
crashed, so recovery deliberately opens a fresh process.

The current native build, Vulkan shader, geometry, OpenCV motion, and synthetic
native mpv checks pass. They show that the custom pipeline builds and processes
a generated 1080p60 source. They do not demonstrate adapter frame delivery,
image quality from HDMI hardware, sustained physical performance, or end-to-end
latency. The live capture service remains outside test scope until an approved
physical-validation window is available.

Keep synthetic results and hardware observations separate in commits, issues,
and documentation. Do not derive latency from `cpu_submit_ms`: it is CPU
analysis/submission time, not GPU completion or capture-to-display latency.

## Installed copies

Installed desktop files are independent of the checkout. Rebuild and install
an update through [Setup](SETUP.md) after source changes and its validation
gate. Keep `AGENTS.md` and local `.codex/` settings out of version control.
