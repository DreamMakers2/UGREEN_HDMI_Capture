# Contributing

Keep changes small and preserve the documented 1080p30 default, manual F2
fallback, and fresh-process recovery. Discuss changes through GitHub issues or
pull requests at https://github.com/DreamMakers2/UGREEN_HDMI_Capture.

Run these checks from the repository root with Bash, Lua/luac, Python 3, and
systemd installed:

```sh
bash -n src/ugreen-hdmi-capture
luac -p src/recovery.lua
lua tests/recovery.lua
python tests/launcher.py
systemd-analyze --user verify systemd/ugreen-hdmi-capture.service systemd/ugreen-hdmi-capture.path
git diff --check
```

The launcher test uses a fake player at `/usr/bin/python` and temporary files.
It exercises mode transitions, absent USB input, window close, unplug, and
failure propagation. The Lua test simulates startup, timestamp progress,
stalls, pause, stop, EOF/errors, and key bindings. These tests do not open the
capture device or restart the installed service.

For changes to capture behavior, include observed source output and results for
R, F2, pause, close, and recovery in the pull request. Distinguish simulated
results from physical-device observations. Exclude logs containing account,
host, source-screen, or session details.

Contributions are provided under the repository's [LICENSE](../LICENSE), including
Commons Clause 1.0. Preserve attribution and describe behavior changes in the
relevant documentation.
