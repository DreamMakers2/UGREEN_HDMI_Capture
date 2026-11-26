# Setup and troubleshooting

## Prepare the desktop

Use a Linux graphical session with a systemd user manager and a UVC capture
adapter. The recorded development environment is CachyOS/x86_64 with mpv 0.41,
FFmpeg 9, and systemd 261. The custom player needs Lua scripting, V4L2/MJPEG
input support, Vulkan support, and the normal mpv build dependencies.

On CachyOS/Arch, the project-specific build dependencies include Meson, Ninja,
Vulkan headers, and OpenCV. The native patch accepts either the `opencv4` or
`opencv5` pkg-config module; the current Arch `opencv` package supplies the
latter.

```sh
sudo pacman -S --needed bash mpv systemd coreutils meson ninja vulkan-headers opencv
```

Also install a C/C++ compiler, Python 3, Lua/luac, Git, and the development
packages required by the pinned mpv/libplacebo build. Package names vary by
distribution. `tools/build-native.py` does not install dependencies and does
not modify the system mpv.

The installed launcher uses `/usr/bin/bash` and a custom mpv at
`~/.local/share/ugreen-hdmi-capture/bin/mpv`. Set `UGREEN_MPV` only for an
isolated launcher test. The kernel's `uvcvideo` driver provides V4L2; this
project does not install device firmware.

## Get the source and identify the adapter

```sh
git clone https://github.com/DreamMakers2/UGREEN_HDMI_Capture.git
cd UGREEN_HDMI_Capture
ls -l /dev/v4l/by-id/usb-MACROSILICON_USB_Video-video-index0
```

Connect HDMI to the adapter, then connect the adapter to the desktop. The
logged-in graphical user needs read/write access to that V4L2 device. If the
adapter uses another by-id name, update the device path consistently in the
launcher and both user units before installation.

The launcher requests MJPEG at 1920x1080 or 1280x720, 60 fps. Approved hardware
testing found 30 usable fps at 1080p and 60 usable fps at 720p. At 1080p the
adapter advertises 60 fps but alternates full JPEGs with four-byte stubs at the
same paired PTS; valid JPEGs arrive every 32–36 ms. The custom GPU pipeline has
also passed a synthetic 1080p60 run, which does not change the adapter result.

## Build and install

Build from the repository root:

```sh
python tools/build-native.py
```

The resulting player is `.build/native-build/mpv`. The commands below install
it for your desktop user. Stop an existing preview before replacing the player
or Lua files; the system mpv package remains unchanged.

```sh
# For an existing installation, stop both units before updating files.
systemctl --user stop ugreen-hdmi-capture.path
systemctl --user stop ugreen-hdmi-capture.service
install -Dm755 .build/native-build/mpv "$HOME/.local/share/ugreen-hdmi-capture/bin/mpv"
for module in src/lua/*.lua; do
    install -Dm644 "$module" "$HOME/.local/share/ugreen-hdmi-capture/lua/$(basename "$module")"
done
install -Dm755 src/ugreen-hdmi-capture "$HOME/.local/bin/ugreen-hdmi-capture"
install -Dm644 src/recovery.lua "$HOME/.local/share/ugreen-hdmi-capture/recovery.lua"
install -Dm644 systemd/ugreen-hdmi-capture.service "$HOME/.config/systemd/user/ugreen-hdmi-capture.service"
install -Dm644 systemd/ugreen-hdmi-capture.path "$HOME/.config/systemd/user/ugreen-hdmi-capture.path"
systemctl --user daemon-reload
systemctl --user enable ugreen-hdmi-capture.path
systemctl --user start ugreen-hdmi-capture.service
systemctl --user start ugreen-hdmi-capture.path
```

On a first installation, the stop command can report that the units do not
exist yet; continue with file installation.

The service expands `%h` to the desktop user's home directory. With a custom
`XDG_CONFIG_HOME`, install the units below its `systemd/user` directory. With a
custom `XDG_DATA_HOME`, install `bin/mpv`, `recovery.lua`, and the Lua modules
below its `ugreen-hdmi-capture` directory, then set the same value in the user
service environment:

```ini
[Service]
Environment=XDG_DATA_HOME=%h/custom-data
```

Reload and restart the service after changing its environment. An export in an
installation shell does not configure the user service.

## Operate

Each USB activation starts in the 1080p request mode. Use `R` for a fresh
process in the current mode and `F2` to switch between the 1080p and 720p
requests. Right-click opens the processing panel without pausing. See the
[README](../README.md) for the remaining controls and preset behavior.

Closing the window keeps it closed until USB removal. To reopen it without
unplugging the adapter, restart the user service:

```sh
systemctl --user restart ugreen-hdmi-capture.service
```

For a manual run, stop the path unit first so it cannot relaunch the service:

```sh
systemctl --user stop ugreen-hdmi-capture.path
systemctl --user stop ugreen-hdmi-capture.service
"$HOME/.local/bin/ugreen-hdmi-capture"
```

After the manual preview exits, start the path unit again with
`systemctl --user start ugreen-hdmi-capture.path`.

## Troubleshooting

- No preview: verify the exact device path and the user's V4L2 access.
- `custom mpv missing`: build and install the player described above, or set
  `UGREEN_MPV` for an isolated test.
- `error while loading shared libraries` after a system update: move the
  generated `.build/native-build` directory aside, then rebuild and reinstall
  the custom player using the steps above. Verify the preview starts before
  removing the old build directory.
- Service errors: inspect `systemctl --user status ugreen-hdmi-capture.service`
  and `journalctl --user -u ugreen-hdmi-capture.service`.
- Missing processing controls: verify the installed Lua modules and the
  service's `XDG_DATA_HOME` setting.
- Advancing but corrupted video: press `R` or `F2`. The watchdog sees stalled
  timestamps; it cannot judge image corruption.
- Another camera application holds the adapter: close that application before
  opening the preview.

The local IPC socket is in `XDG_RUNTIME_DIR`; see
[Security](../.github/SECURITY.md) for its access implications. Capture logs
and screenshots can contain private source-screen data.

## Update or remove

To update, repeat the build and installation steps from the new checkout,
including stopping both units before overwriting files. Installed copies do not
follow later source edits automatically.

To remove a default installation:

```sh
systemctl --user disable --now ugreen-hdmi-capture.path
systemctl --user stop ugreen-hdmi-capture.service
rm "$HOME/.config/systemd/user/ugreen-hdmi-capture.path" "$HOME/.config/systemd/user/ugreen-hdmi-capture.service"
rm "$HOME/.local/bin/ugreen-hdmi-capture"
rm -r "$HOME/.local/share/ugreen-hdmi-capture"
systemctl --user daemon-reload
```

For customized directories, remove the corresponding locations and any service
override used to set `XDG_DATA_HOME`. Presets remain under `XDG_CONFIG_HOME`
until removed separately.
