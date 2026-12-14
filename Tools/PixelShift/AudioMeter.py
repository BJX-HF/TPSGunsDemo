"""Read only the game's Windows audio session peak meter. No audio is captured."""
import csv
import math
import re
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

work = Path(__file__).resolve().parents[2] / 'Saved/PixelShift'
sys.path.insert(0, str(work/'AudioTools'))
from pycaw.pycaw import AudioUtilities, IAudioMeterInformation
import psutil

pid = int(sys.argv[1])
log = work/f'Audio{int(sys.argv[2])}.log'
deadline = time.monotonic()+110
proc = psutil.Process(pid)
assert proc.name().lower() == 'lyragame.exe'
s = None
while proc.is_running() and time.monotonic()<deadline:
    s = next((a for a in AudioUtilities.GetAllSessions() if a.ProcessId == pid),None)
    if s is not None:
        break
    time.sleep(.15)
if s is None:
    raise RuntimeError('No game session')
meter = s._ctl.QueryInterface(IAudioMeterInformation)
print(f'Game session mute={s.SimpleAudioVolume.GetMute()}, gain={s.SimpleAudioVolume.GetMasterVolume()}')
samples = []
while proc.is_running() and time.monotonic()<deadline:
    samples.append((time.time(),meter.GetPeakValue()))
    time.sleep(.008)
text = log.read_text('utf-8-sig',errors='replace')
def ts(t):
    return datetime.strptime(t, '%Y.%m.%d-%H.%M.%S:%f').replace(tzinfo=timezone.utc).timestamp()
marks = [(int(n),ts(t)) for t,n in re.findall(r'\[([\d.:-]+)\].*PixelShift LISTEN step=(\d+)',text)]
assert len(marks)==15, marks
names = ['silence','Staple','Launch','Puff','Hit','Core','Arc','Blast','Hurt','Gather','Ebb','muted','restored','live']
out = []
for (step,at),(_,end) in zip(marks,marks[1:]):
    name = names[step]
    buf = [v for t,v in samples if at + (.65 if step==0 else .04 if step==11 else 0) < t < end-.025]
    peak = max(buf,default=0.)
    db = 20*math.log10(max(peak,1.e-8))
    print(f'{name:10s} n={len(buf)} peak={peak:.6f} dBFS={db:.2f}')
    out.append([step,name,len(buf),round(peak,6),round(db,2)])
with log.with_suffix('.csv').open('w',encoding='utf-8',newline='') as f:
    writer = csv.writer(f)
    writer.writerow(('step','cue','samples','peak','dBFS'))
    writer.writerows(out)
assert 'PixelShift END AUDIO ' in text
assert all(n>5 and (p<.001 if i in (0,11) else .002<p<1.) for i,_,n,p,_ in out),out
