"""Read only the game's Windows audio session peak meter. No audio is captured."""
import csv
from datetime import datetime, timezone
from hashlib import sha256
import math
from pathlib import Path
import re
import sys
import time

BASE = (('Staple', .50), ('Launch', .55), ('Puff', .55), ('Hit', .40), ('Core', .44),
        ('Arc', .44), ('Blast', .50), ('Hurt', .54), ('Gather', .24), ('Drip', .105),
        ('Pierce', .30), ('Bounce', .36), ('Pop', .42))
EXTRA = (('Slash', .24), ('Cinder', .14), ('Thunder', .33), ('Bot', .20))


def listen_plan(text, pilot=None):
    """Validate the trace before assigning any session peaks to cue names."""
    marks = list(re.finditer(r'^\[([\d.:-]+)\].*?PixelShift LISTEN step=(\d+)\b(.*)$', text, re.M))
    counts = [re.findall(r'\bisolated=(\d+)\b', m[3]) for m in marks]
    # Older packages emitted no count. A partial or mixed trace must never
    # fall back to that shorter layout.
    extended = any(counts)
    plan = BASE + EXTRA if extended else BASE
    mixes = [re.findall(r'\bmix=(\d+)\b', m[3]) for m in marks]
    if any(mixes):
        if not extended or not all(mix == ['2'] for mix in mixes):
            raise ValueError('Unknown or mixed audio gains')
        falcon = {'Staple': .37, 'Hit': .42, 'Pop': .34}
        plan = tuple((key, falcon.get(key, gain)) for key, gain in plan)
    names = ['silence', *(key for key, _ in plan), 'muted', 'restored', 'live']
    if ([int(m[2]) for m in marks] != list(range(len(names) + 1))
            or extended and any(c != [str(len(plan))] for c in counts)
            or 'PixelShift END AUDIO ' not in text):
        raise ValueError('Missing or inconsistent LISTEN sequence')
    if pilot is not None:
        cues = re.search(r'\bFName\s+Cues\s*\[\]\s*=\s*\{([^}]+)\}', pilot)
        gains = re.search(r'\bfloat\s+Gains\s*\[\]\s*=\s*\{([^}]+)\}', pilot)
        if (not cues or not gains or re.findall(r'TEXT\("(\w+)"\)', cues[1]) != [key for key, _ in plan]
                or [float(v.strip().rstrip('f')) for v in gains[1].split(',') if v.strip()]
                != [value for _, value in plan]):
            raise ValueError('Audio trace differs from archived ShiftPilot.cpp')
    for step, (name, gain) in enumerate(plan, 1):
        if not re.search(r'\bmuted=0 music=0\b', marks[step][3]):
            raise ValueError(f'LISTEN step {step} is not isolated')
        section = text[marks[step].end():marks[step + 1].start()]
        events = re.findall(r'PixelShift AUDIT cue=(\w+) gain=([\d.]+) pitch=([\d.]+)', section)
        # FName may preserve a different case, e.g. bLast for Blast.
        if (section.count('PixelShift AUDIT ') != 1 or len(events) != 1
                or events[0][0].casefold() != name.casefold()
                or float(events[0][1]) != gain or float(events[0][2]) != 1.):
            raise ValueError(f'LISTEN step {step} expected {name} at gain {gain}, found {events}')
    times = [datetime.strptime(m[1], '%Y.%m.%d-%H.%M.%S:%f').replace(tzinfo=timezone.utc).timestamp()
             for m in marks]
    if any(b <= a for a, b in zip(times, times[1:])):
        raise ValueError('LISTEN timestamps out of order')
    return names, times, extended


def measure(pid, work):
    # Offline review imports only listen_plan. It does not need the Windows APIs.
    sys.path.insert(0, str(work/'AudioTools'))
    from pycaw.pycaw import AudioUtilities, IAudioMeterInformation
    import psutil

    deadline = time.monotonic()+110
    proc = psutil.Process(pid)
    if proc.name().lower() != 'lyragame.exe':
        raise ValueError('Expected a LyraGame session')
    s = None
    while proc.is_running() and time.monotonic() < deadline:
        s = next((a for a in AudioUtilities.GetAllSessions() if a.ProcessId == pid), None)
        if s is not None:
            break
        time.sleep(.15)
    if s is None:
        raise RuntimeError('No game session')
    meter = s._ctl.QueryInterface(IAudioMeterInformation)
    print(f'Game session mute={s.SimpleAudioVolume.GetMute()}, gain={s.SimpleAudioVolume.GetMasterVolume()}')
    samples = []
    while proc.is_running() and time.monotonic() < deadline:
        samples.append((time.time(), meter.GetPeakValue()))
        time.sleep(.008)
    if proc.is_running():
        raise TimeoutError('Audio trace did not finish')
    return samples


def main():
    work = Path(__file__).resolve().parents[2] / 'Saved/PixelShift'
    log = work/f'Audio{int(sys.argv[2])}.log'
    samples = measure(int(sys.argv[1]), work)
    raw = log.read_bytes()
    digest = sha256(raw).hexdigest()
    names, times, _ = listen_plan(raw.decode('utf-8-sig', errors='replace'))
    out = []
    for step, (name, at, end) in enumerate(zip(names, times, times[1:])):
        buf = [v for t, v in samples if at + (.65 if name == 'silence' else .04 if name == 'muted' else 0)
               < t < end-.025]
        peak = max(buf, default=0.)
        db = 20*math.log10(max(peak, 1.e-8))
        print(f'{name:10s} n={len(buf)} peak={peak:.6f} dBFS={db:.2f}')
        if len(buf) <= 5 or not (0 <= peak < .001 if name in ('silence', 'muted') else .002 < peak < 1.):
            raise ValueError(f'Invalid samples or session peak for {name}')
        out.append([step, name, len(buf), round(peak, 6), round(db, 2), digest])
    with log.with_suffix('.csv').open('x', encoding='utf-8', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(('step', 'cue', 'samples', 'peak', 'dBFS', 'log_sha256'))
        writer.writerows(out)


if __name__ == '__main__':
    main()
