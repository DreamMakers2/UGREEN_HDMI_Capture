# Contributing

Keep changes small. Preserve fresh-process recovery, the 60 fps request versus
the separately validated 30 fps historical baseline, and the distinction
between synthetic checks and hardware evidence. Discuss substantial changes in
an issue or pull request at
https://github.com/DreamMakers2/UGREEN_HDMI_Capture.

Run the applicable checks from the repository root. The baseline checks do not
open the capture device or restart an installed service:

```sh
bash -n src/ugreen-hdmi-capture
luac -p src/recovery.lua src/lua/*.lua
lua tests/recovery.lua
lua tests/controls.lua
python tests/launcher.py
python tests/lua_native.py
python tests/screenshot.py
systemd-analyze --user verify systemd/ugreen-hdmi-capture.service systemd/ugreen-hdmi-capture.path
git diff --check
```

The native Lua-window test covers named-preset entry, fullscreen and Escape
restoration, session persistence, display-aware HiDPI panel scaling, and click
hit testing across window shapes. For native renderer changes, build and run the
geometry, Vulkan shader, OpenCV motion, and synthetic-mpv commands in
[the native README](../native/README.md). The synthetic mpv test uses a generated
1080p60 source, never the capture device. Keep any retained evidence under the
ignored `.build/evidence/` path.

The launcher test uses a fake player and temporary files. The Lua tests cover
recovery and controls without a running mpv. Native and Lua-window tests verify
implementation behavior, but none is a claim about HDMI hardware, physical
frame rate, or capture-to-display latency.

For a capture-behavior change, include observed source output for `R`, `F2`,
pause, close, recovery, and the requested mode in the pull request. Do that
only in an approved physical-validation window; do not interrupt a live capture
service to collect it. Exclude logs and screenshots containing account, host,
session, or source-screen details.

Application contributions use the repository [LICENSE](../LICENSE), including
Commons Clause 1.0. Native extension code and marked native tests use
[GPL-2.0-or-later](../native/COPYING). Preserve attribution and update relevant
documentation with behavior changes.
