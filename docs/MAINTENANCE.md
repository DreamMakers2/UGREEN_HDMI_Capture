# Maintenance

Keep this hobby tool small: Bash and Lua source in `src/`, user units in
`systemd/`, and isolated tests in `tests/`. Run the checks in
[Contributing](../.github/CONTRIBUTING.md) after relevant changes.

## Behavior to preserve

- Each activation starts at MJPEG 1080p30, video only, with playback controls hidden.
- R reopens the current mode; F2 toggles 1080p30/720p30 for that activation.
- Recovery starts a fresh mpv process. Lua exit codes 10 and 11 select the mode.
- The watchdog handles ten seconds without timestamp progress and respects pause
  and stop. Advancing but corrupted frames require R/F2.
- Normal window close keeps the preview closed until USB removal or an explicit
  service restart.

## Recorded hardware evidence

During the original repair, both mpv and direct FFmpeg capture reproduced
corrupted BIOS frames. Mode changes restored readable output. Live 1080p30 and
720p30, R/F2, pause, close, and process recovery passed. A physical reconnect
still required F2; the user accepted this fallback with 1080p30 as the default.
In-process V4L2 replacement crashed mpv 0.41/FFmpeg 9, which is why recovery
uses fresh processes.

## Repository and installation

The public repository is
[DreamMakers2/UGREEN_HDMI_Capture](https://github.com/DreamMakers2/UGREEN_HDMI_Capture).
The published history starts with a single `initial public release` commit.
The `public-release-2026-09-16` tag identifies that release. Local `AGENTS.md`
and `.codex/` settings stay outside version control.

Installed desktop copies are independent of the checkout. File moves and source
edits do not update those copies; use [Setup](SETUP.md) to install an update.
The layout cleanup changed source paths and documentation; the runtime script
contents and installed destinations remain identical.
