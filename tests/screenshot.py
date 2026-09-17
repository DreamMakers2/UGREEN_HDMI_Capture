#!/usr/bin/env python3
"""Verify that video screenshots reuse the cached native processed image.

The test creates a short lossless video whose every frame is the same marker
chart. It uses mpv IPC to capture a neutral screenshot, then requests a 90°
rotation and +90% saturation. Pixel checks prove that the video screenshot is
drawn from the processed cache, including its fitted rotated orientation.
"""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

from native import (
    MPV,
    Ipc,
    clean_stop,
    output_errors,
    processing,
    set_processing,
    wait_for_ipc,
    wait_status,
    wait_vo_configured,
)


ROOT = Path(__file__).resolve().parents[1]
SOURCE_SIZE = (320, 180)
MARKERS = (
    ((40, 40), "red", 0),
    ((280, 40), "green", 1),
    ((40, 140), "blue", 2),
    ((280, 140), "yellow", 0),
)


def write_source(path: Path) -> None:
    """Write an asymmetric, static RGB chart with generous marker centres."""
    width, height = SOURCE_SIZE
    pixels = bytearray((24, 24, 24)) * (width * height)
    colors = ((190, 80, 40), (45, 150, 65), (45, 80, 190), (190, 150, 40))
    centres = tuple(point for point, _name, _channel in MARKERS)
    for (center_x, center_y), color in zip(centres, colors):
        for y in range(center_y - 18, center_y + 18):
            for x in range(center_x - 18, center_x + 18):
                offset = (y * width + x) * 3
                pixels[offset : offset + 3] = bytes(color)
    path.write_bytes(f"P6\n{width} {height}\n255\n".encode() + pixels)


def make_static_video(image: Path, destination: Path) -> None:
    """Create enough repeated, lossless frames to force native cache refreshes."""
    subprocess.run(
        [
            "ffmpeg",
            "-hide_banner",
            "-loglevel",
            "error",
            "-loop",
            "1",
            "-framerate",
            "30",
            "-i",
            os.fspath(image),
            "-t",
            "2",
            "-c:v",
            "ffv1",
            "-pix_fmt",
            "yuv444p",
            os.fspath(destination),
        ],
        check=True,
    )


def screenshot_video(ipc: Ipc, destination: Path) -> None:
    response = ipc.command("screenshot-to-file", os.fspath(destination), "video")
    if response.get("error") != "success":
        raise AssertionError(f"video screenshot failed: {response}")
    deadline = time.monotonic() + 5.0
    while time.monotonic() < deadline:
        if destination.is_file() and destination.stat().st_size > 0:
            return
        time.sleep(0.05)
    raise AssertionError(f"video screenshot was not written: {destination}")


def decode_rgba(path: Path) -> tuple[int, int, bytes]:
    """Decode through ffmpeg so this test has no Pillow/ImageMagick dependency."""
    probe = subprocess.run(
        [
            "ffprobe",
            "-v",
            "error",
            "-select_streams",
            "v:0",
            "-show_entries",
            "stream=width,height",
            "-of",
            "csv=p=0",
            os.fspath(path),
        ],
        check=True,
        capture_output=True,
        text=True,
    ).stdout.strip()
    width, height = (int(value) for value in probe.split(","))
    pixels = subprocess.run(
        [
            "ffmpeg",
            "-hide_banner",
            "-loglevel",
            "error",
            "-i",
            os.fspath(path),
            "-frames:v",
            "1",
            "-f",
            "rawvideo",
            "-pix_fmt",
            "rgba",
            "-",
        ],
        check=True,
        capture_output=True,
    ).stdout
    if len(pixels) != width * height * 4:
        raise AssertionError(f"unexpected RGBA byte count for {path}: {len(pixels)}")
    return width, height, pixels


def pixel(pixels: bytes, width: int, x: int, y: int) -> tuple[int, int, int]:
    offset = (y * width + x) * 4
    return tuple(pixels[offset : offset + 3])  # type: ignore[return-value]


def rotated_position(source_x: int, source_y: int, width: int, height: int) -> tuple[int, int]:
    """Map a source marker to the 90° native frame fitted into video screenshot."""
    cached_width, cached_height = 270, 480  # 320x180 rotated and scaled 150%.
    scale = min(width / cached_width, height / cached_height)
    left = (width - cached_width * scale) / 2
    x = round(left + (1 - source_y / SOURCE_SIZE[1]) * cached_width * scale)
    y = round((source_x / SOURCE_SIZE[0]) * cached_height * scale)
    return x, y


def assert_processed_pixels(neutral: Path, rotated: Path) -> None:
    neutral_width, neutral_height, neutral_pixels = decode_rgba(neutral)
    rotated_width, rotated_height, rotated_pixels = decode_rgba(rotated)
    assert (neutral_width, neutral_height) == SOURCE_SIZE
    assert (rotated_width, rotated_height) == SOURCE_SIZE

    # A video-mode screenshot uses the source canvas. The rotated cached image
    # is letterboxed inside it, so this edge must be black rather than source.
    edge = pixel(rotated_pixels, rotated_width, 20, rotated_height // 2)
    assert max(edge) <= 4, f"rotated screenshot did not fit cached frame: {edge}"

    for (source_x, source_y), name, dominant_channel in MARKERS:
        baseline = pixel(neutral_pixels, neutral_width, source_x, source_y)
        target_x, target_y = rotated_position(
            source_x, source_y, rotated_width, rotated_height
        )
        processed = pixel(rotated_pixels, rotated_width, target_x, target_y)
        if processed[dominant_channel] < max(processed) - 3:
            raise AssertionError(
                f"{name} marker has wrong 90° orientation at "
                f"{target_x},{target_y}: {processed}"
            )
        difference = max(abs(after - before) for after, before in zip(processed, baseline))
        if difference < 12:
            raise AssertionError(
                f"{name} marker did not receive +90% saturation: "
                f"neutral={baseline} processed={processed}"
            )


def run(keep_artifacts: bool) -> None:
    if not MPV.is_file():
        raise FileNotFoundError(f"native mpv missing: {MPV}; run tools/build-native.py first")
    if shutil.which("ffmpeg") is None or shutil.which("ffprobe") is None:
        raise RuntimeError("ffmpeg and ffprobe are required for screenshot pixel checks")

    evidence_root = ROOT / ".build" / "evidence"
    temporary: tempfile.TemporaryDirectory[str] | None = None
    if keep_artifacts:
        evidence_root.mkdir(parents=True, exist_ok=True)
        directory = Path(tempfile.mkdtemp(prefix="screenshot-", dir=evidence_root))
    else:
        temporary = tempfile.TemporaryDirectory(prefix="screenshot-", dir=ROOT / ".build")
        directory = Path(temporary.name)
    image = directory / "markers.ppm"
    video = directory / "markers.mkv"
    socket_path = directory / "mpv.sock"
    log_path = directory / "mpv.log"
    process: subprocess.Popen[bytes] | None = None
    ipc: Ipc | None = None
    try:
        write_source(image)
        make_static_video(image, video)
        command = [
            os.fspath(MPV),
            "--no-config",
            "--no-audio",
            "--terminal=no",
            "--input-default-bindings=no",
            "--input-builtin-bindings=no",
            "--force-window=yes",
            "--loop-file=inf",
            "--vo=gpu-next",
            "--gpu-api=vulkan",
            "--hwdec=no",
            "--video-rotate=no",
            "--ugreen=yes",
            "--osc=no",
            "--interpolation=no",
            "--msg-level=all=warn",
            f"--input-ipc-server={socket_path}",
            os.fspath(video),
        ]
        with log_path.open("wb") as log:
            process = subprocess.Popen(
                command,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=log,
            )
        ipc = wait_for_ipc(socket_path, process)
        wait_vo_configured(ipc)

        neutral = processing(angle=0, crop="none", scale=1.5, reset=1)
        neutral["stabilize"] = False
        set_processing(ipc, neutral)
        initial = wait_status(
            ipc,
            lambda status: status.get("render_width") == 480
            and status.get("render_height") == 270
            and status.get("rendered_frames", 0) >= 5,
            "neutral cached dimensions",
        )
        neutral_screenshot = directory / "neutral.png"
        screenshot_video(ipc, neutral_screenshot)

        rotated = processing(angle=90, crop="none", scale=1.5, reset=2)
        rotated["stabilize"] = False
        for zone in ("shadows", "midtones", "highlights"):
            rotated[zone]["saturation"] = 1.9
        set_processing(ipc, rotated)
        wait_status(
            ipc,
            lambda status: status.get("render_width") == 270
            and status.get("render_height") == 480
            and status.get("rendered_frames", 0) > initial.get("rendered_frames", 0),
            "rotated cached dimensions",
        )
        rotated_screenshot = directory / "rotated-saturated.png"
        screenshot_video(ipc, rotated_screenshot)
        assert_processed_pixels(neutral_screenshot, rotated_screenshot)
        print("native screenshot cache pixel check: PASS")
    finally:
        if process is not None:
            clean_stop(process, ipc)
        if socket_path.exists():
            socket_path.unlink()
        errors = output_errors(log_path)
        if errors:
            print("native mpv log errors:")
            for error in errors:
                print(f"  {error}")
        if temporary is not None:
            temporary.cleanup()
        elif keep_artifacts:
            print(f"artifacts retained: {directory}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--keep-artifacts",
        action="store_true",
        help="retain static video, screenshots, and mpv log under .build/evidence",
    )
    args = parser.parse_args()
    run(args.keep_artifacts)


if __name__ == "__main__":
    main()
