# Contributing

Keep changes small. Preserve fresh-process recovery and distinguish requested
60 fps from observed usable capture rates (1080p ~30, 720p ~60 on the tested
adapter). Keep synthetic checks separate from hardware evidence. Discuss substantial changes in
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
implementation behavior. They do not measure capture-to-display latency.

For hardware changes, use the opt-in live-device checks only with explicit
approval. Both commands temporarily stop the user path/service and restore the
units that were active before the run; they save no captured images:

```sh
python tests/hardware.py --run
python tests/hardware.py --run --reconnect
```

The first command records the requested modes, processing state, rendered rate,
and drops. The second additionally asks for a physical unplug/replug and checks
fresh default activation. These results establish device behavior, but do not
measure numerical glass-to-glass latency. Exclude logs and screenshots
containing account, host, session, or source-screen details.

Application contributions use the repository [LICENSE](../LICENSE), including
Commons Clause 1.0. Native extension code and marked native tests use
[GPL-2.0-or-later](../native/COPYING). Preserve attribution and update relevant
documentation with behavior changes.
