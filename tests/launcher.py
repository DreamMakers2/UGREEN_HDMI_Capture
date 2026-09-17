"""Exercise hotplug/close and recovery exit codes without touching hardware."""
import os
from pathlib import Path
import subprocess
import tempfile
import time

source = Path(__file__).resolve().parents[1] / 'src' / 'ugreen-hdmi-capture'

with tempfile.TemporaryDirectory(prefix='ugreen-test-') as directory:
    root = Path(directory)
    device, calls = root / 'device', root / 'calls'
    fake = root / 'mpv'
    fake.write_text('''#!/usr/bin/python
import os, pathlib, sys
record = pathlib.Path(os.environ['TEST_CALLS'])
n = len(record.read_text().splitlines()) if record.exists() else 0
with record.open('a') as f:
    f.write(' '.join(sys.argv[1:]) + '\\n')
sys.exit([11, 10, 0][n])
''')
    fake.chmod(0o755)
    script = root / 'launcher'
    script.write_text(source.read_text().replace(
        '/dev/v4l/by-id/usb-MACROSILICON_USB_Video-video-index0', str(device)
    ).replace('/usr/bin/mpv', str(fake)))
    env = dict(os.environ, TEST_CALLS=str(calls), UGREEN_MPV=str(fake), XDG_RUNTIME_DIR=str(root))

    # Absent USB device should do nothing.
    subprocess.run(['bash', str(script)], env=env, check=True, timeout=3)
    assert not calls.exists()
    device.touch()
    process = subprocess.Popen(['bash', str(script)], env=env)
    try:
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            lines = calls.read_text().splitlines() if calls.exists() else []
            if len(lines) == 3:
                break
            time.sleep(0.1)
        assert len(lines) == 3, lines
        for line, size in zip(lines, ['1920x1080', '1280x720', '1920x1080']):
            assert f'video_size={size},framerate=60' in line
        for line in lines:
            for option in ('--input-default-bindings=no', '--input-builtin-bindings=no', '--vo=gpu-next', '--gpu-api=vulkan', '--ugreen=yes', '--hwdec=no'):
                assert option in line, option
        time.sleep(1)
        assert process.poll() is None, 'normal close must wait for unplug'
        assert len(calls.read_text().splitlines()) == 3, 'window must stay closed'
        device.unlink()
        assert process.wait(timeout=3) == 0, 'unplug must finish activation'
        assert not list(root.glob('ugreen-capture.*')), 'activation state must be cleaned up'
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(timeout=3)
    # A new plug causes the next activation to start at the default resolution.
    device.touch()
    calls.unlink()
    fake.write_text('#!/usr/bin/bash\nexit 2\n')
    result = subprocess.run(['bash', str(script)], env=env, timeout=3)
    assert result.returncode == 2, 'unexpected failures must reach systemd'

print('PASS: absent device, mode restarts, close, unplug, and failure propagation')
