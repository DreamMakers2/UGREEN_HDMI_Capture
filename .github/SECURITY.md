# Security

This desktop tool reads a local V4L2 device and launches mpv as the logged-in
user. It does not expose a network service. mpv creates a local control socket
in `XDG_RUNTIME_DIR` (or `/run/user/<uid>`); commands through this socket control
the player. Use a private, user-owned runtime directory and install scripts
only from sources you trust.

The adapter supplies media to the project’s pinned, patched mpv player and the
system FFmpeg/libplacebo/OpenCV libraries. Keep system libraries and the Linux
UVC/Vulkan drivers maintained through your distribution. A system mpv update
does not update the custom player: maintainers must review the pinned release
and downstream patch, rebuild, validate and reinstall it. The build helper
verifies the upstream archive checksum. This repository provides no firmware.

Report vulnerabilities privately through
[GitHub private vulnerability reporting](https://github.com/DreamMakers2/UGREEN_HDMI_Capture/security/advisories/new).
Include the affected commit, reproduction steps, and impact. Remove credentials,
private source images, personal paths, and session data from reports. Ordinary
bugs belong in public issues. Maintenance targets the current `main` branch.
