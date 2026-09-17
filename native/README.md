# Native preview extension

Everything in this directory is **GPL-2.0-or-later**, including the native
tests. It is separate from the root Apache 2.0/Commons Clause application; see
[COPYING](COPYING). Preserve upstream notices when distributing the modified
mpv binary and provide corresponding source where the GPL requires it.

`upstream.json` pins mpv 0.41.0 and its source digest. The small patch in
`patches/` adds an opt-in renderer and two native properties. The build helper
copies geometry, motion, renderer, and shader sources into the prepared mpv
source tree; launcher and Lua capture orchestration remain outside that fork.

mpv is launched with `--ugreen=yes --vo=gpu-next --gpu-api=vulkan --hwdec=no`
and `--video-rotate=no`. `ugreen-processing` accepts the complete Lua settings
map. `ugreen-status` exposes render and presentation dimensions, tracking
validity and metrics, correction fraction, zoom, rendered-frame count, and
`cpu_submit_ms`. The latter measures CPU analysis/submission only; it is not
GPU completion time or physical latency.

## Build dependencies

The build requires the normal dependencies of the pinned mpv release, plus:

- Python 3, Meson, Ninja, and C/C++ compilers
- Vulkan development headers and loader
- libplacebo 7.351.0 or later development files
- OpenCV 4.5 or later development files, exposed as either `opencv4` or
  `opencv5` through pkg-config

On Arch-family systems, install `meson`, `ninja`, `vulkan-headers`, and
`opencv` in addition to the mpv build dependencies. The helper neither installs
packages nor changes the system mpv.

Build from the repository root:

```sh
python tools/build-native.py
```

The output is `.build/native-build/mpv`. It is intentionally ignored by Git.
The native, synthetic, and approved physical checks have passed. Installing the
custom player or restarting an installed capture service remains subject to
final user authorization; see [the working state](../docs/WORKING_STATE.md).

## Native checks

Run these from the repository root after a successful build. They write only
ignored files under `.build/`.

```sh
mkdir -p .build
cc -std=c11 -Wall -Wextra -Werror tests/geometry.c native/geometry.c -lm -o .build/test-geometry
.build/test-geometry

cc -std=c11 -Wall -Wextra -Werror $(pkg-config --cflags libplacebo vulkan) \
  -I.build/mpv-0.41.0/video/out/ugreen tests/shader.c native/geometry.c \
  -o .build/test-shader $(pkg-config --libs libplacebo vulkan) -lm
.build/test-shader

opencv_pkg=opencv4
pkg-config --exists "$opencv_pkg" || opencv_pkg=opencv5
c++ -std=c++17 -O2 -Wall -Wextra -Wpedantic $(pkg-config --cflags "$opencv_pkg") \
  tests/motion.cpp native/motion.cpp -o .build/motion-test \
  $(pkg-config --libs "$opencv_pkg")
.build/motion-test

python tests/native.py --timed --denoise
```

The geometry check covers rotations, bounds, crop, and zoom-rate limits. The
shader check executes Vulkan and verifies neutral pixels, exact quarter turns,
each of the nine tonal controls, and composed crop/geometry pixels. The motion
check covers translation/roll composition, rejection conditions, pan behavior,
variable frame timing, and a synthetic 60 fps sequence. The final command runs
an opt-in custom mpv against a generated `testsrc2` 1080p60 source, checks native
settings and render dimensions, and requires sustained synthetic timing at
200% scale with denoise.

All of these checks have passed for the current implementation. They are
synthetic GPU-pipeline evidence, not physical capture or latency evidence. Use
`--keep-artifacts` with the final command only when retained synthetic
screenshots and logs are needed for review.

## Geometry and reference components

Stock mpv supports arbitrary `video-rotate=0–359` for software-decoded video.
The custom geometry pass is needed to compose stabilisation, crop and orientation
with an independent render target, rather than to enable one-degree rotation.

`none` rotates in the orientation-selected canvas without automatic zoom. `fit`
shows the full rotated bounding box. `fill` fills that box into the canvas, which
can still leave rotated black corners. `intelligent` inscribes the canvas inside
the valid image, preserving its aspect and reducing motion correction when
overscan is exhausted. Portrait ranges are [45,135) and [225,315); all other
angles use landscape dimensions. Render scale multiplies those dimensions;
presentation independently fits the completed texture into the output.

The implementation uses these established interfaces:

- [mpv 0.41.0 manual](https://mpv.io/manual/v0.41.0/) for input, Lua and rotation.
- [libplacebo renderer](https://libplacebo.org/renderer/) for GPU rendering.
- [OpenCV pyramidal LK](https://docs.opencv.org/4.x/dc/d6b/group__video__track.html)
  and [partial affine estimation](https://docs.opencv.org/4.x/d9/d0c/group__calib3d.html).
- [FFmpeg hqdn3d](https://ffmpeg.org/ffmpeg-filters.html#hqdn3d) for conventional
  denoise; runtime commands are capability-probed because releases differ.
