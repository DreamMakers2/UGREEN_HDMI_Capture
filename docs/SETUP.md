# Setup and troubleshooting

## 1. Prepare the desktop

Use a Linux graphical session with a systemd user manager and a UVC capture
adapter. The recorded environment is CachyOS on x86_64, with mpv 0.41, FFmpeg 9,
and systemd 261. mpv requires Lua scripting and V4L2/MJPEG input support.
The adapter must provide MJPEG 1080p30 and 720p30 output.
On CachyOS/Arch, install the runtime tools through the package manager:

```sh
sudo pacman -S --needed bash mpv systemd coreutils
```

For repository checks, also install `lua` and `python`. To clone using the command
below, install `git`. The launcher uses `/usr/bin/bash` and `/usr/bin/mpv`.
The kernel's `uvcvideo` driver provides V4L2; no project firmware is involved.

## 2. Get the source and identify the adapter

```sh
git clone https://github.com/DreamMakers2/UGREEN_HDMI_Capture.git
cd UGREEN_HDMI_Capture
ls -l /dev/v4l/by-id/usb-MACROSILICON_USB_Video-video-index0
```

Connect HDMI from the source to the capture adapter, then connect its USB plug
to the desktop. The logged-in graphical user requires read/write access to the
V4L2 device. Use your distribution's device-access policy to grant that access.

The launcher in `src/` and both systemd units use the same device path. If your
adapter has a different V4L2 by-id name, replace that path in all three files before
installation. This tool configures MJPEG at 1920×1080 or 1280×720, 30 fps.

## 3. Install

Run from the repository root as the desktop user:

```sh
install -Dm755 src/ugreen-hdmi-capture "$HOME/.local/bin/ugreen-hdmi-capture"
install -Dm644 src/recovery.lua "$HOME/.local/share/ugreen-hdmi-capture/recovery.lua"
install -Dm644 systemd/ugreen-hdmi-capture.service "$HOME/.config/systemd/user/ugreen-hdmi-capture.service"
install -Dm644 systemd/ugreen-hdmi-capture.path "$HOME/.config/systemd/user/ugreen-hdmi-capture.path"
systemctl --user daemon-reload
systemctl --user enable --now ugreen-hdmi-capture.path
systemctl --user restart ugreen-hdmi-capture.service
```

The service expands `%h` to the desktop user's home directory. The commands use
the standard `~/.config` and `~/.local/share` locations. With a custom
`XDG_CONFIG_HOME`, install the units in its `systemd/user` directory. With a
custom `XDG_DATA_HOME`, install `recovery.lua` in its `ugreen-hdmi-capture`
subdirectory and set the same value in the user service's environment through
`systemctl --user edit ugreen-hdmi-capture.service`:

```ini
[Service]
Environment=XDG_DATA_HOME=%h/custom-data
```

Replace `%h/custom-data` with your chosen data directory. Reload and restart the
service after changing its environment. An export in the installation shell
does not configure the user service environment.

## 4. Operate

The connected adapter opens a 1080p30 preview. Press R to reconnect and F2 to
toggle 720p30/1080p30. Closing the window keeps it closed until USB removal.
To open it again directly:

```sh
systemctl --user restart ugreen-hdmi-capture.service
```

To run the installed launcher manually, stop the path unit first and then the
service, so the path cannot reactivate it:

```sh
systemctl --user stop ugreen-hdmi-capture.path
systemctl --user stop ugreen-hdmi-capture.service
"$HOME/.local/bin/ugreen-hdmi-capture"
```

After closing the manual preview, unplug the adapter to let the wrapper exit.
Restore automatic launch with `systemctl --user start ugreen-hdmi-capture.path`.

## Troubleshooting

- No preview: check the exact device path above and the user's access to it.
- Service errors: inspect `systemctl --user status ugreen-hdmi-capture.service`
  and `journalctl --user -u ugreen-hdmi-capture.service`.
- Missing R/F2 controls: check the installed Lua file and the service's data
  directory environment. The startup hint displays both shortcuts.
- Advancing but corrupted video: press R or F2. The timestamp watchdog detects
  stalled playback; it does not inspect image content.
- Another camera program holding the adapter: close that program before opening
  the preview.

The local IPC socket lives in `XDG_RUNTIME_DIR`. See [Security](../.github/SECURITY.md)
for its access implications. Logs and captured source screens can contain
personal data; exclude them from public reports.

## Update or remove

To update, repeat the installation commands using the new checkout. Restarting
returns capture to 1080p30. Moving the checkout does not affect installed copies.

To remove the default installation:

```sh
systemctl --user disable --now ugreen-hdmi-capture.path
systemctl --user stop ugreen-hdmi-capture.service
rm "$HOME/.config/systemd/user/ugreen-hdmi-capture.path" "$HOME/.config/systemd/user/ugreen-hdmi-capture.service"
rm "$HOME/.local/bin/ugreen-hdmi-capture" "$HOME/.local/share/ugreen-hdmi-capture/recovery.lua"
systemctl --user daemon-reload
```

For customized directories, use the same locations chosen during installation.
Remove any service override created for that customization as well.
