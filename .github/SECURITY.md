# Security

This desktop tool reads a local V4L2 device and launches mpv as the logged-in
user. It does not expose a network service. mpv creates a local control socket
in `XDG_RUNTIME_DIR` (or `/run/user/<uid>`); commands through this socket control
the player. Use a private, user-owned runtime directory and install scripts
only from sources you trust.

The adapter supplies media to the system mpv/FFmpeg stack. Keep those packages
and the Linux UVC driver maintained through your distribution. This repository
does not bundle those components or provide firmware.

Report vulnerabilities privately through
[GitHub private vulnerability reporting](https://github.com/DreamMakers2/UGREEN_HDMI_Capture/security/advisories/new).
Include the affected commit, reproduction steps, and impact. Remove credentials,
private source images, personal paths, and session data from reports. Ordinary
bugs belong in public issues. Maintenance targets the current `main` branch.
