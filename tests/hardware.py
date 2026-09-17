#!/usr/bin/env python3
"""Explicitly approved live-device test; restores previously active user units.

Run only with --run after approval to interrupt the installed preview. Captured
images are never saved. Metrics do not establish glass-to-glass latency or
unique source-frame cadence.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
from native import ROOT, MPV, Ipc, wait_vo_configured, counters

UNITS = ('ugreen-hdmi-capture.path', 'ugreen-hdmi-capture.service')


def service(*args):
    return subprocess.run(['systemctl', '--user', *args], check=True)


def connect(path, process, previous=None):
    deadline = time.monotonic() + 25
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f'launcher exited {process.returncode}')
        ipc = None
        try:
            ipc = Ipc(path)
            if ipc.get('pid') != previous:
                wait_vo_configured(ipc)
                return ipc
        except (OSError, RuntimeError, AssertionError):
            pass
        if ipc:
            ipc.close()
        time.sleep(.2)
    raise TimeoutError('fresh capture process did not become ready')


def command(ipc, *args):
    response = ipc.command(*args)
    assert response.get('error') == 'success', response
    return response.get('data')


def measure(ipc, label, duration):
    time.sleep(2)
    start = time.monotonic()
    a, ca = ipc.get('ugreen-status'), counters(ipc)
    time.sleep(duration)
    b, cb = ipc.get('ugreen-status'), counters(ipc)
    elapsed = time.monotonic() - start
    properties = {}
    for key in ('container-fps','estimated-vf-fps'):
        properties[key] = ipc.command('get_property',key).get('data')
    result = dict(label=label, elapsed=round(elapsed, 3),
                  rendered_fps=round((b['rendered_frames']-a['rendered_frames'])/elapsed, 3),
                  pts_delta=round(b['pts']-a['pts'], 3),
                  target=[b['render_width'], b['render_height']],
                  drops={k:cb[k]-ca[k] for k in ca if ca[k] is not None and cb[k] is not None},
                  tracking={k:b.get(k) for k in ('tracking_valid','tracks','inlier_ratio','reprojection_error')},
                  cpu_submit_ms=b.get('cpu_submit_ms'), properties=properties)
    print(json.dumps(result), flush=True)
    minimum_fps = 59 if label.startswith('720') else 29
    assert result['rendered_fps'] >= minimum_fps, result
    assert abs(result['pts_delta'] - elapsed) < .3, result
    assert all(v <= 2 for v in result['drops'].values()), result
    expected = [2560,1440] if label.startswith('720') else ([3840,2160] if '200%' in label else [2880,1620])
    assert result['target'] == expected, result
    return result


def run(duration, reconnect=False):
    active = {u:subprocess.run(['systemctl','--user','is-active','--quiet',u]).returncode == 0 for u in UNITS}
    results = []
    process = ipc = None
    with tempfile.TemporaryDirectory(prefix='hardware-', dir=ROOT/'.build') as temp:
        work = Path(temp)
        data = work/'data'; data.mkdir()
        (data/'ugreen-hdmi-capture').symlink_to(ROOT/'src', target_is_directory=True)
        runtime = work/'runtime'; runtime.mkdir(mode=0o700)
        config = work/'config'; config.mkdir()
        env = dict(os.environ, UGREEN_MPV=str(MPV), XDG_DATA_HOME=str(data),
                   XDG_RUNTIME_DIR=str(runtime), XDG_CONFIG_HOME=str(config))
        # Preserve compositor access while isolating the application's IPC socket.
        wayland = os.environ.get('WAYLAND_DISPLAY')
        if wayland and not wayland.startswith('/'):
            env['WAYLAND_DISPLAY'] = str(Path(os.environ['XDG_RUNTIME_DIR'])/wayland)
        path = runtime/'ugreen-hdmi-capture.sock'
        try:
            service('stop', UNITS[0]); service('stop', UNITS[1])
            with (work/'capture.log').open('w') as log:
                process = subprocess.Popen([str(ROOT/'src/ugreen-hdmi-capture')], env=env, stdout=log, stderr=log)
                ipc = connect(path, process)
                if reconnect:
                    device=Path('/dev/v4l/by-id/usb-MACROSILICON_USB_Video-video-index0')
                    print('READY: unplug and reconnect the USB capture adapter now',flush=True)
                    deadline=time.monotonic()+120
                    while device.exists() and time.monotonic()<deadline:time.sleep(.1)
                    assert not device.exists(), 'No unplug observed before timeout'
                    process.wait(timeout=10);assert process.returncode==0
                    ipc.close();ipc=None
                    print('PASS: unplug stopped the old capture process',flush=True)
                    while not device.exists() and time.monotonic()<deadline:time.sleep(.1)
                    assert device.exists(), 'No reconnect observed before timeout'
                    # Emulate the unchanged path unit starting the uninstalled launcher.
                    process=subprocess.Popen([str(ROOT/'src/ugreen-hdmi-capture')],env=env,stdout=log,stderr=log)
                    ipc=connect(path,process)
                    assert ipc.get('demuxer-lavf-o')['video_size']=='1920x1080'
                    state=ipc.get('ugreen-processing');assert state['angle']==0 and state['scale']==1.5
                    results.append(measure(ipc,'1080 reconnect 150%',duration))
                    print('PASS: physical reconnect opened a fresh default activation',flush=True)
                else:
                    results.append(measure(ipc, '1080 baseline 150%', duration))
                    for _ in range(25):
                        command(ipc,'keypress','MBTN_RIGHT'); command(ipc,'keypress','MBTN_RIGHT_DBL')
                    time.sleep(.3)
                    assert not ipc.get('pause')
                    command(ipc,'keypress','ESC')
                    command(ipc,'keypress','SPACE');time.sleep(.2);assert ipc.get('pause')
                    command(ipc,'keypress','SPACE');time.sleep(.2);assert not ipc.get('pause')
                    settings = ipc.get('ugreen-processing')
                    settings.update(angle=37, scale=2.0, stabilize=True)
                    for zone in ('shadows','midtones','highlights'): settings[zone]['sharpness']=.4
                    preset = dict(processing=settings, denoise=dict(enabled=True,luma_spatial=1.5,chroma_spatial=1,luma_temporal=2,chroma_temporal=1))
                    preset_dir=config/'ugreen-hdmi-capture';preset_dir.mkdir(exist_ok=True)
                    (preset_dir/'presets.json').write_text(json.dumps(dict(version=1,presets=dict(hardware=preset))))
                    command(ipc,'script-message','ugreen-load-preset','hardware');time.sleep(.5)
                    assert ipc.get('ugreen-processing')['scale']==2
                    results.append(measure(ipc, '1080 full processing 200%', duration))
                    for key, size in [('r','1920x1080'),('F2','1280x720')]:
                        old = ipc.get('pid');command(ipc,'keypress',key);ipc.close();ipc=None
                        ipc=connect(path,process,old)
                        assert ipc.get('demuxer-lavf-o')['video_size']==size
                        state=ipc.get('ugreen-processing');assert state['angle']==37 and state['scale']==2
                        print(f'PASS: {key} fresh process and settings persistence ({size})',flush=True)
                    results.append(measure(ipc, '720 full processing 200%', duration))
                command(ipc,'quit');ipc.close();ipc=None
                time.sleep(1);assert process.poll() is None
                print('PASS: normal close leaves launcher waiting for unplug',flush=True)
            errors = [line for line in (work/'capture.log').read_text(errors='replace').splitlines()
                      if any(term in line.lower() for term in ('failed rendering','error loading','stack traceback','processing update failed'))]
            assert not errors, errors[-5:]
            print('PASS: no renderer or Lua runtime errors',flush=True)
        finally:
            if ipc:
                try:ipc.close()
                except OSError:pass
            if process and process.poll() is None:
                process.terminate()
                try:process.wait(timeout=10)
                except subprocess.TimeoutExpired:process.kill();process.wait()
            if active[UNITS[1]]:service('start', UNITS[1])
            if active[UNITS[0]]:service('start', UNITS[0])
            print('Original active user units restored',flush=True)
        (ROOT/('.build/reconnect-results.json' if reconnect else '.build/hardware-results.json')).write_text(json.dumps(results,indent=2)+'\n')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run',action='store_true',help='acknowledge prior approval for live interruption')
    parser.add_argument('--duration',type=float,default=10)
    parser.add_argument('--reconnect',action='store_true',help='interactive physical reconnect check instead of performance suite')
    args=parser.parse_args()
    if not args.run:parser.error('--run requires explicit live-interruption approval')
    run(args.duration,args.reconnect)
