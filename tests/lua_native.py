#!/usr/bin/env python3
"""Native-window Lua acceptance with synthetic video only; artifacts under .build/evidence."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
from native import ROOT, MPV, wait_for_ipc, wait_vo_configured, clean_stop


def run():
    directory = Path(tempfile.mkdtemp(prefix='lua-', dir=ROOT / '.build/evidence'))
    for w,h in [(800,600),(360,640),(640,360)]:
        path = directory / f'{w}x{h}.sock'
        env=dict(os.environ, XDG_CONFIG_HOME=str(directory/'config'), UGREEN_SESSION_STATE=str(directory/'state.json'))
        log_path=directory/f'{w}x{h}.log'
        with log_path.open('w') as log:
            process=subprocess.Popen([str(MPV),'--no-config','--vo=gpu-next','--gpu-api=vulkan','--ugreen=yes',
                '--hwdec=no','--video-rotate=no','--osc=no','--no-audio','--load-scripts=no',
                '--input-default-bindings=no','--input-builtin-bindings=no','--input-builtin-dragging=no',
                '--terminal=no','--msg-level=all=warn',f'--geometry={w}x{h}',
                '--title=UGREEN synthetic UI test','--script='+str(ROOT/'src/recovery.lua'),
                '--input-ipc-server='+str(path),'av://lavfi:testsrc2=size=640x360:rate=60'],env=env,stdout=log,stderr=log)
            ipc=None
            try:
                ipc=wait_for_ipc(path,process);wait_vo_configured(ipc);time.sleep(.5)
                def cmd(*args):
                    result=ipc.command(*args)
                    assert result.get('error')=='success',result
                    return result.get('data')
                if w != 800:
                    restored=cmd('get_property','ugreen-processing')
                    assert restored['angle']==37 and abs(restored['scale']-1.733)<1e-5,restored
                for _ in range(25):
                    cmd('keypress','MBTN_RIGHT');cmd('keypress','MBTN_RIGHT_DBL')
                time.sleep(.3)
                assert cmd('get_property','pause') is False
                cmd('screenshot-to-file',str(directory/f'{w}x{h}-panel.png'),'window')
                cmd('keypress','SPACE');time.sleep(.15)
                assert cmd('get_property','pause') is True
                cmd('keypress','SPACE');time.sleep(.15)
                assert cmd('get_property','pause') is False
                # Test preset load invokes the application path, not the native property directly.
                cfg=cmd('get_property','ugreen-processing')
                preset={'processing':cfg,'denoise':{'enabled':True,'luma_spatial':2,'chroma_spatial':1,
                    'luma_temporal':0,'chroma_temporal':0}}
                preset['processing']['angle']=37;preset['processing']['scale']=1.733
                presets=directory/'config/ugreen-hdmi-capture/presets.json';presets.parent.mkdir(parents=True,exist_ok=True)
                presets.write_text(json.dumps({'version':1,'presets':{'check':preset}}))
                before=cmd('get_property','time-pos')
                cmd('script-message','ugreen-load-preset','check');time.sleep(.5)
                native=cmd('get_property','ugreen-processing')
                assert native['angle']==37 and abs(native['scale']-1.733)<1e-5,native
                vf=cmd('get_property','vf');assert len([f for f in vf if f.get('label')=='ugreen-denoise'])==1,vf
                for strength in [3,1,2]:
                    preset['denoise']['luma_spatial']=strength
                    presets.write_text(json.dumps({'version':1,'presets':{'check':preset}}))
                    cmd('script-message','ugreen-load-preset','check');time.sleep(.2)
                    assert len([f for f in cmd('get_property','vf') if f.get('label')=='ugreen-denoise'])==1
                preset['denoise']['enabled']=False
                presets.write_text(json.dumps({'version':1,'presets':{'check':preset}}))
                cmd('script-message','ugreen-load-preset','check');time.sleep(.2)
                assert not any(f.get('label')=='ugreen-denoise' for f in cmd('get_property','vf'))
                assert process.poll() is None and cmd('get_property','time-pos')>before
                assert json.loads((directory/'state.json').read_text())['processing']['angle']==37
                for _ in range(10):cmd('keypress','PGDWN')
                time.sleep(.2)
                cmd('screenshot-to-file',str(directory/f'{w}x{h}-presets.png'),'window')
                if w == 800:
                    dims=cmd('get_property','osd-dimensions')
                    dpi=cmd('get_property','display-hidpi-scale') or 1
                    scale=max(1,min(max(dpi,dims['h']/1080),dims['w']/340,dims['h']/300))
                    lw,lh=dims['w']/scale,dims['h']/scale
                    margin=max(10,int(min(lw,lh)*.02));pw=min(760,lw-2*margin)
                    rh=22 if lh<460 else 25
                    count=max(1,min(22,int((lh-2*margin-80)/rh)))
                    last_count=22-((22-1)//count)*count
                    ph=80+last_count*rh
                    x=((lw+pw)/2-50)*scale
                    y=((lh-ph)/2+50+(last_count-.5)*rh)*scale
                    cmd('mouse',int(x),int(y));time.sleep(.1);cmd('keypress','MBTN_LEFT');time.sleep(.2)
                    for key in 'r0_test':cmd('keypress',key)
                    cmd('keypress','ENTER');time.sleep(.2)
                    assert 'r0_test' in json.loads(presets.read_text())['presets']
                    assert process.poll() is None and not cmd('get_property','pause')
                    cmd('keypress','f');time.sleep(.5)
                    assert cmd('get_property','fullscreen')
                    for _ in range(10):cmd('keypress','PGUP')
                    time.sleep(.2)
                    cmd('screenshot-to-file',str(directory/'fullscreen-panel.png'),'window')
                    dims=cmd('get_property','osd-dimensions')
                    dpi=cmd('get_property','display-hidpi-scale') or 1
                    scale=max(1,min(max(dpi,dims['h']/1080),dims['w']/340,dims['h']/300))
                    logical_w,logical_h=dims['w']/scale,dims['h']/scale
                    # Hit +90 in the first row at the display's actual UI scale.
                    margin=max(10,int(min(logical_w,logical_h)*.02))
                    pw=min(760,logical_w-2*margin)
                    rh=22 if logical_h<460 else 25
                    count=max(1,min(22,int((logical_h-2*margin-80)/rh)))
                    x=((logical_w+pw)/2-50)*scale
                    y=((logical_h-(80+count*rh))/2+50+rh/2)*scale
                    cmd('mouse',int(x),int(y));time.sleep(.1)
                    cmd('keypress','MBTN_LEFT');time.sleep(.2)
                    assert cmd('get_property','ugreen-processing')['angle']==127
                    cmd('script-message','ugreen-load-preset','r0_test');time.sleep(.2)

                    cmd('keypress','ESC');time.sleep(.1)
                    assert cmd('get_property','fullscreen')
                    cmd('keypress','ESC');time.sleep(.3)
                    assert not cmd('get_property','fullscreen')
                    cmd('keypress','MBTN_RIGHT')
                cmd('keypress','ESC');time.sleep(.1)
            finally:
                clean_stop(process,ipc)
                if path.exists():path.unlink()
        errors=[line for line in log_path.read_text().splitlines() if '[recovery]' in line and any(word in line.lower() for word in ['error','failed','stack'])]
        # The first runtime command probe can fail on FFmpeg builds without hqdn3d commands;
        # the tested labeled-filter fallback must still succeed.
        errors=[line for line in errors if 'denoise command failed' not in line]
        assert not errors,errors
        print(f'PASS: {w}x{h} Lua mouse/pause, preset+denoise, state and PID continuity')
    print('Visual evidence:',directory)

if __name__=='__main__':
    (ROOT/'.build/evidence').mkdir(exist_ok=True)
    run()
