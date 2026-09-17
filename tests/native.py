#!/usr/bin/env python3
"""Exercise the opt-in native Vulkan path against a synthetic 1080p60 source.

This never opens the capture device.  By default all IPC, logs and screenshots
live in a temporary directory under .build and are deleted on exit.  Pass
--keep-artifacts to retain them under .build/evidence for visual inspection.
"""

from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from typing import Any


ROOT = Path(__file__).resolve().parents[1]
MPV = ROOT / ".build" / "native-build" / "mpv"
SOURCE = "av://lavfi:testsrc2=size=1920x1080:rate=60"


def processing(angle: int = 0, crop: str = "intelligent", scale: float = 1.5,
               reset: int = 0) -> dict[str, Any]:
    """Return the complete native map, including every tonal control."""
    return {
        "angle": angle,
        "crop": crop,
        "scale": scale,
        "stabilize": True,
        "strength": 0.8,
        "smoothing": 0.25,
        "margin": 0.1,
        "reset": reset,
        "shadows": {"exposure": 0.0, "saturation": 1.0, "sharpness": 0.0},
        "midtones": {"exposure": 0.0, "saturation": 1.0, "sharpness": 0.0},
        "highlights": {"exposure": 0.0, "saturation": 1.0, "sharpness": 0.0},
    }


class Ipc:
    def __init__(self, path: Path) -> None:
        self.socket = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.socket.settimeout(5.0)
        self.socket.connect(os.fspath(path))
        self.file = self.socket.makefile("rwb", buffering=0)
        self.request_id = 0

    def command(self, *command: Any) -> dict[str, Any]:
        self.request_id += 1
        request_id = self.request_id
        payload = {"command": list(command), "request_id": request_id}
        self.file.write(json.dumps(payload, separators=(",", ":")).encode() + b"\n")
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline:
            line = self.file.readline()
            if not line:
                raise RuntimeError("mpv IPC closed before responding")
            response = json.loads(line)
            if response.get("request_id") == request_id:
                return response
        raise TimeoutError(f"IPC command timed out: {command!r}")

    def get(self, name: str) -> Any:
        response = self.command("get_property", name)
        if response.get("error") != "success":
            raise RuntimeError(f"could not get {name}: {response.get('error')}")
        return response["data"]

    def close(self) -> None:
        self.file.close()
        self.socket.close()


def wait_for_ipc(path: Path, process: subprocess.Popen[bytes]) -> Ipc:
    deadline = time.monotonic() + 12.0
    last_error: OSError | None = None
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"mpv exited during startup ({process.returncode})")
        if path.exists():
            try:
                return Ipc(path)
            except OSError as error:
                last_error = error
        time.sleep(0.05)
    raise TimeoutError(f"IPC server was not ready: {last_error}")


def wait_status(ipc: Ipc, predicate, description: str) -> dict[str, Any]:
    deadline = time.monotonic() + 12.0
    status: dict[str, Any] | None = None
    while time.monotonic() < deadline:
        candidate = ipc.get("ugreen-status")
        if isinstance(candidate, dict):
            status = candidate
            if predicate(status):
                return status
        time.sleep(0.1)
    raise AssertionError(f"timed out waiting for {description}; last status={status}")


def wait_vo_configured(ipc: Ipc) -> None:
    deadline = time.monotonic() + 12.0
    last_response: dict[str, Any] | None = None
    while time.monotonic() < deadline:
        response = ipc.command("get_property", "vo-configured")
        last_response = response
        if response.get("error") == "success" and response.get("data") is True:
            return
        time.sleep(0.1)
    raise AssertionError(f"video output did not configure: {last_response}")


def set_processing(ipc: Ipc, value: dict[str, Any]) -> None:
    response = ipc.command("set_property", "ugreen-processing", value)
    if response.get("error") != "success":
        raise AssertionError(f"native map rejected: {response}")
    actual = ipc.get("ugreen-processing")
    if actual != value:
        raise AssertionError(f"native map did not round-trip\nexpected={value}\nactual={actual}")


def expected_dimensions(angle: int, scale: float) -> tuple[int, int]:
    width, height = (1920, 1080) if angle % 180 == 0 else (1080, 1920)
    return round(width * scale), round(height * scale)


def screenshot(ipc: Ipc, destination: Path) -> None:
    response = ipc.command("screenshot-to-file", os.fspath(destination), "window")
    if response.get("error") != "success":
        raise AssertionError(f"screenshot failed: {response}")
    deadline = time.monotonic() + 5.0
    while time.monotonic() < deadline:
        if destination.exists() and destination.stat().st_size > 0:
            return
        time.sleep(0.05)
    raise AssertionError(f"screenshot was not written: {destination}")


def counters(ipc: Ipc) -> dict[str, float | None]:
    names = ("decoder-frame-drop-count", "frame-drop-count",
             "vo-delayed-frame-count", "mistimed-frame-count")
    result: dict[str, float | None] = {}
    for name in names:
        response = ipc.command("get_property", name)
        value = response.get("data") if response.get("error") == "success" else None
        result[name] = value if isinstance(value, (int, float)) else None
    return result


def output_errors(log_path: Path) -> list[str]:
    if not log_path.exists():
        return []
    return [line for line in log_path.read_text(errors="replace").splitlines()
            if "error" in line.lower() or "failed" in line.lower()][-20:]


def clean_stop(process: subprocess.Popen[bytes], ipc: Ipc | None) -> None:
    if ipc:
        try:
            ipc.command("quit")
        except (OSError, RuntimeError, TimeoutError):
            pass
        ipc.close()
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=5)


def run(keep_artifacts: bool, duration: float, timed: bool = False, denoise: bool = False) -> None:
    if not MPV.is_file():
        raise FileNotFoundError(f"native mpv is missing: {MPV}; run tools/build-native.py first")
    if duration < 5.0 or duration > 40.0:
        raise ValueError("--duration must be between 5 and 40 seconds")

    evidence_root = ROOT / ".build" / "evidence"
    temporary: tempfile.TemporaryDirectory[str] | None = None
    if keep_artifacts:
        evidence_root.mkdir(parents=True, exist_ok=True)
        directory = Path(tempfile.mkdtemp(prefix="native-", dir=evidence_root))
    else:
        temporary = tempfile.TemporaryDirectory(prefix="native-runtime-", dir=ROOT / ".build")
        directory = Path(temporary.name)
    ipc_path = directory / "mpv.sock"
    log_path = directory / "mpv.log"
    process: subprocess.Popen[bytes] | None = None
    ipc: Ipc | None = None

    try:
        command = [
            os.fspath(MPV), "--no-config", "--no-audio", "--terminal=no",
            "--input-default-bindings=no", "--input-builtin-bindings=no",
            "--force-window=yes", "--keep-open=yes", f"--untimed={'no' if timed else 'yes'}",
            "--vo=gpu-next", "--gpu-api=vulkan", "--hwdec=no", "--video-rotate=no",
            "--ugreen=yes", "--osc=no", "--interpolation=no",
            "--msg-level=all=warn",
            f"--input-ipc-server={ipc_path}",
                *(["--vf=@ugreen-denoise:lavfi=[hqdn3d=1.5:1:2:1]"] if denoise else []), SOURCE,
        ]
        with log_path.open("wb") as log:
            process = subprocess.Popen(command, stdin=subprocess.DEVNULL,
                                       stdout=subprocess.DEVNULL, stderr=log)
        ipc = wait_for_ipc(ipc_path, process)
        wait_vo_configured(ipc)
        initial = processing()
        set_processing(ipc, initial)
        baseline = wait_status(
            ipc, lambda value: value.get("rendered_frames", 0) > 5 and
            value.get("render_width") == 2880 and value.get("render_height") == 1620,
            "initial 1920x1080 scale=1.5 render")

        pid = process.pid
        reset = 1
        for scale in (1.5, 1.75, 2.0):
            value = processing(angle=0, crop="none", scale=scale, reset=reset)
            reset += 1
            set_processing(ipc, value)
            dimensions = expected_dimensions(0, scale)
            status = wait_status(
                ipc,
                lambda current, dimensions=dimensions: current.get("render_width") == dimensions[0]
                and current.get("render_height") == dimensions[1],
                f"scale {scale} dimensions {dimensions}")
            assert status.get("presentation_width", 0) > 0
            assert status.get("presentation_height", 0) > 0
            assert process.poll() is None and process.pid == pid

        # Exercise all crop modes at an arbitrary scale in both orientations.
        for angle in (0, 90):
            for crop in ("none", "fit", "fill", "intelligent"):
                value = processing(angle=angle, crop=crop, scale=1.733, reset=reset)
                reset += 1
                set_processing(ipc, value)
                dimensions = expected_dimensions(angle, 1.733)
                status = wait_status(
                    ipc,
                    lambda current, dimensions=dimensions: current.get("render_width") == dimensions[0]
                    and current.get("render_height") == dimensions[1],
                    f"angle {angle}, crop {crop}, dimensions {dimensions}")
                assert status.get("backend") == "gpu-next/libplacebo"
                assert status.get("rendered_frames", 0) >= baseline.get("rendered_frames", 0)
                assert process.poll() is None and process.pid == pid
            screenshot(ipc, directory / f"angle-{angle}.png")

        before_invalid = ipc.get("ugreen-processing")
        invalid = dict(before_invalid)
        invalid["angle"] = 360
        response = ipc.command("set_property", "ugreen-processing", invalid)
        assert response.get("error") != "success", response
        assert ipc.get("ugreen-processing") == before_invalid
        assert process.poll() is None and process.pid == pid

        # A single bounded full-speed interval provides frame/PTS/counter
        # evidence. cpu_submit_ms is reported but deliberately not presented
        # as a GPU completion-time measurement.
        stress = processing(angle=37, scale=2.0)
        stress["shadows"]["exposure"] = -.2
        stress["highlights"]["saturation"] = .8
        for zone in ("shadows", "midtones", "highlights"):
            stress[zone]["sharpness"] = .4
        set_processing(ipc, stress)
        wait_status(ipc, lambda v: v.get("render_width")==3840 and v.get("render_height")==2160, "200% stress target")
        time.sleep(2.0)
        before_status = ipc.get("ugreen-status")
        before_counters = counters(ipc)
        time.sleep(duration)
        after_status = ipc.get("ugreen-status")
        after_counters = counters(ipc)
        frame_delta = after_status.get("rendered_frames", 0) - before_status.get("rendered_frames", 0)
        pts_delta = after_status.get("pts", 0.0) - before_status.get("pts", 0.0)
        assert frame_delta > 0, (before_status, after_status)
        if timed:
            assert frame_delta / duration >= 59.0, (frame_delta, duration)
            assert abs(pts_delta-duration) <= .25, (pts_delta,duration)
            for name in ("frame-drop-count", "decoder-frame-drop-count"):
                a,b = before_counters.get(name),after_counters.get(name)
                if a is not None and b is not None:
                    assert b-a <= 2, (name,a,b)
        assert math.isfinite(float(after_status.get("pts", float("nan"))))
        print("native synthetic evidence:")
        print(f"  pid={pid} frames={frame_delta} pts_delta={pts_delta:.3f}s duration={duration:.3f}s")
        print("  render=%sx%s presentation=%sx%s cpu_submit_ms=%s" % (
            after_status.get("render_width"), after_status.get("render_height"),
            after_status.get("presentation_width"), after_status.get("presentation_height"),
            after_status.get("cpu_submit_ms")))
        print(f"  counters_before={before_counters}")
        print(f"  counters_after={after_counters}")
        print("  cpu_submit_ms is CPU analysis/submission time, not GPU completion time")
    finally:
        if process:
            clean_stop(process, ipc)
        # mpv leaves the Unix-domain socket pathname behind after a clean quit.
        # Remove this test-owned endpoint so retained evidence contains only
        # useful files and default temporary directories can be deleted.
        if ipc_path.exists():
            ipc_path.unlink()
        errors = output_errors(log_path)
        if errors:
            print("native mpv log errors:")
            for line in errors:
                print(f"  {line}")
        if temporary:
            temporary.cleanup()

    if keep_artifacts:
        print(f"artifacts retained: {directory}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--keep-artifacts", action="store_true",
                        help="retain logs and synthetic screenshots under .build/evidence")
    parser.add_argument("--duration", type=float, default=20.0,
                        help="full-speed evidence interval in seconds (default: 20)")
    parser.add_argument("--timed", action="store_true", help="require sustained60fps and bounded PTS drift")
    parser.add_argument("--denoise", action="store_true", help="include conventional hqdn3d in throughput test")
    args = parser.parse_args()
    run(args.keep_artifacts, args.duration, args.timed, args.denoise)


if __name__ == "__main__":
    main()
