# UGREEN HDMI Capture

A small Linux desktop preview tool for a UGREEN/MacroSilicon USB HDMI capture adapter.

![Platform: Linux](https://img.shields.io/badge/platform-Linux-blue)
![Player: mpv](https://img.shields.io/badge/player-mpv-purple)
![License: Apache 2.0 + Commons Clause](https://img.shields.io/badge/license-Apache_2.0_%2B_Commons_Clause-lightgrey)

Plug in the `534d:2109` capture adapter to open a video-only mpv window at
MJPEG 1920×1080, 30 fps. The systemd user path unit watches the adapter's V4L2
device. This is a preview utility, with no recording or audio capture.

| Control | Action |
| --- | --- |
| R | Reconnect in the current capture mode using a fresh player process |
| F2 | Toggle 1080p30 and 720p30 compatibility mode |
| Close window | Keep it closed until the next USB connection |

The mode lasts for the current activation. A new USB connection or service
restart starts at 1080p30. Playback controls are hidden; keyboard shortcuts and
the short startup hint remain available.

## Setup

Follow [Setup](docs/SETUP.md) for dependencies, installation, startup, and removal.

To reopen the preview without unplugging the adapter:

```sh
systemctl --user restart ugreen-hdmi-capture.service
```

## Recovery and limits

The watchdog restarts the player after ten seconds without playback timestamp
progress. It covers startup failure, end-of-stream, and stalled input while
respecting deliberate pause and stop. A static BIOS image remains valid when
timestamps advance.

Corrupted frames with advancing timestamps require **R** or **F2**. The tool
does not detect picture corruption or retain a global mode preference.

Capture resolution describes the adapter's USB output, not the HDMI source
timing. HDCP, unsupported HDMI timings, cable faults, and source failures are
outside the recovery mechanism.

## Structure

| File | Purpose |
| --- | --- |
| `src/ugreen-hdmi-capture` | Bash launcher, USB lifecycle, and fresh-process mode changes |
| `src/recovery.lua` | mpv keys and timestamp watchdog |
| `systemd/` | User service and device path trigger |
| `tests/` | Isolated launcher and Lua recovery checks |

## Documentation

- [Setup and troubleshooting](docs/SETUP.md)
- [Contribution and validation](.github/CONTRIBUTING.md)
- [Security](.github/SECURITY.md)
- [Maintenance notes](docs/MAINTENANCE.md)
- [mpv manual](https://mpv.io/manual/master/)

## License

[Apache License 2.0 with Commons Clause 1.0](LICENSE). Use, modification, and
redistribution are permitted under those terms. Commons Clause restricts selling
the software, including products or services whose value derives entirely or
substantially from it. This is a source-available license with a commercial
restriction; see [NOTICE](NOTICE) for attribution.
