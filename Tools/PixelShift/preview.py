"""Edit verified UE film takes into a short preview with an event-synchronized mix.

Usage after CaptureGemini.ps1: python -B Tools/PixelShift/preview.py --start 268
Takes in order: Shelf ArtGemini ArtFalcon ArtTide ArtBox Perk8 Perk9 Perk10.
The input frames are the game's original sequential PNGs. No interpolation,
speed change, HUD clean-up, overlays, or substituted sound effects.
"""
from argparse import ArgumentParser
from functools import lru_cache
import json
import math
from pathlib import Path
import re
import subprocess
import tempfile
import wave
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'Saved/PixelShift'
DOCS = ROOT / 'Docs/PixelShift/05-qa'
SOUND = ROOT / 'SourceArt/PixelShift/Sound'
FPS, RATE = 60, 44100
SAMPLES = RATE // FPS
NAMES = 'Shelf ArtGemini ArtFalcon ArtTide ArtBox Perk8 Perk9 Perk10'.split()
# Absolute frames for the showcase. For active deliveries the game records
# IN/OUT points as the uninterrupted route crosses the selected time windows.
CUTS = [
    ('Shelf', None, 12, 139),
    ('ArtGemini', None, 0, None),
    ('ArtFalcon', None, 0, None),
    ('ArtTide', None, 0, None),
    ('ArtBox', None, 0, None),
    ('Perk8', 'Choice', 0, None),
    ('Perk8', 'Personal', 0, None),
    ('Perk9', 'Opening', 0, None),
    ('Perk10', 'Platform', 0, None),
    ('Perk10', 'Machine', 0, None),
    ('Perk10', 'Final', 0, None),
    ('Perk10', 'Win', 0, None),
    ('Perk10', 'Endless', 0, None)
]


@lru_cache(maxsize=64)
def load_cue(name):
    with wave.open(str(SOUND / (name + '.wav')), 'rb') as f:
        assert f.getframerate() == RATE and f.getsampwidth() == 2
        n = f.getnchannels()
        result = np.frombuffer(f.readframes(f.getnframes()), '<i2').astype(np.float64).reshape((-1, n)) / 32768
    assert n in (1, 2) and len(result)
    return result


def envelope(x, seconds, tail=None):
    n = min(round(RATE * seconds), len(x) // 2)
    m = min(round(RATE * (seconds if tail is None else tail)), len(x) // 2)
    if n:
        x[:n] *= np.linspace(0, 1, n)[:, None]
    if m:
        x[-m:] *= np.linspace(1, 0, m)[:, None]


def inspect(set_id, folder, mode):
    log = (WORK / f'Film{set_id}.log').read_text(encoding='utf-8-sig')
    assert 'Log file closed' in log and 'PixelShift END ' in log
    assert not re.search(r'Fatal error:|: Error:|Ensure condition failed:', log)
    count = int(re.search(r'PixelShift FILM frames=(\d+)', log)[1])
    frames = sorted((folder / f'Pilot_{set_id:02d}').glob('film_*.png'))
    assert len(frames) == count and all(x.name == f'film_{i:04d}.png' for i, x in enumerate(frames))
    assert (WORK / f'Film{set_id}-{mode}.mp4').is_file(), mode
    sections = {None: (0, count)}
    marks = re.findall(r'PixelShift SECTION frame=(\d+) part=(\w+)', log)
    for (start, name), (end, tail) in zip(marks, marks[1:]):
        if name != 'None':
            assert 0 <= int(start) < int(end) <= count
            sections[name] = (int(start), int(end))
    cues = [(int(frame), name, float(gain), float(pitch)) for frame, name, gain, pitch in
            re.findall(r'PixelShift SOUND frame=(\d+) cue=(\w+) gain=([\d.]+) pitch=([\d.]+)', log)]
    assert len(cues) == log.count('PixelShift SOUND ') and all(0 <= c[0] < count for c in cues)
    return frames, sections, cues


def render(folder, first):
    files, edit, all_names = [], [], set()
    takes = {}
    for mode, section, offset, length in CUTS:
        index = first + NAMES.index(mode)
        if mode not in takes:
            takes[mode] = inspect(index, folder, mode)
        frames, spans, cues = takes[mode]
        base, stop = spans[section]
        start = base + offset
        end = start + length if length is not None else stop
        assert base <= start < end <= stop
        names = [name for f, name, _, _ in cues if start <= f < end]
        edit.append(dict(run=index, section=section or mode, start=start, end=end, timeline=len(files),
                         events=len(names), sounds=sorted(set(names))))
        files.extend(frames[start:end])
        all_names.update(names)
    assert {'Launch', 'Hit', 'Puff', 'Staple', 'Crush', 'Drip', 'Gather', 'Victory'} <= all_names, all_names
    # Keep sound tails across contiguous gameplay and result screens. Fade only
    # at genuine edits, never merely because the HUD enters a different state.
    mix = np.zeros((len(files)*SAMPLES, 2))
    for i, item in enumerate(edit):
        here = item['timeline']*SAMPLES
        stop = here + (item['end']-item['start'])*SAMPLES
        playing = takes[NAMES[item['run']-first]][2]
        last = i
        while last+1 < len(edit) and edit[last]['section'] in ('Final','Win') and (
            edit[last+1]['run'] == item['run'] and edit[last]['end'] == edit[last+1]['start']
        ):
            last += 1
        bound = (edit[last]['timeline']+edit[last]['end']-edit[last]['start'])*SAMPLES
        for f, name, gain, pitch in playing:
            if not item['start'] <= f < item['end']:
                continue
            assert .25 <= pitch <= 4 and 0 <= gain <= 2
            a = load_cue(name)
            at = here + (f-item['start'])*SAMPLES
            x = np.arange(min(bound-at, math.ceil(len(a)/pitch))) * pitch
            for c in range(2):
                sample = np.interp(x, np.arange(len(a)), a[:, c % a.shape[1]], right=0)
                mix[at:at+len(x), c] += sample * (gain/math.sqrt(2))
        joined = i and edit[i-1]['section'] in ('Final','Win') and edit[i-1]['run'] == item['run'] and edit[i-1]['end'] == item['start']
        envelope(mix[here:stop], 0 if joined else .005, 0 if i < last else .035)
    timeline = {item['section']: item['timeline']*SAMPLES for item in edit}
    for track, start, end, gain in [('Shift', 0, timeline['Machine'], .30),
                                    ('Overtime', timeline['Machine'], timeline['Win'], .28),
                                    ('Shift', timeline['Endless'], len(mix), .30)]:
        track_pcm = load_cue(track)
        bed = np.tile(track_pcm, (math.ceil((end-start)/len(track_pcm)), 1))[:end-start].copy()
        envelope(bed, .23, .38)
        mix[start:end] += bed * gain
    envelope(mix, .05, .19)
    assert len(mix) == SAMPLES*len(files)
    peak = float(np.max(np.abs(mix)))
    gain = min(1.65, .79/peak)
    mix *= gain
    print(f'{len(files)} frames, {len(files)/FPS:.3f} s, {sum(x["events"] for x in edit)} timed cues, '
          f'{len(all_names)} unique, peak {20*math.log10(peak*gain):.2f} dBFS')
    for item in edit:
        print(item)
    return files, mix, edit


def encode(files, mix, destination, tmp):
    sound = tmp / 'mix.wav'
    with wave.open(str(sound), 'wb') as f:
        f.setnchannels(2)
        f.setframerate(RATE)
        f.setsampwidth(2)
        f.writeframes(np.rint(mix * 32767).astype('<i2').tobytes())
    final = tmp / 'preview.mp4'
    command = [
        'ffmpeg', '-hide_banner', '-loglevel', 'error', '-nostdin', '-n',
        '-f', 'image2pipe', '-framerate', str(FPS), '-c:v', 'png', '-i', 'pipe:0', '-i', str(sound),
        '-map', '0:v:0', '-map', '1:a:0', '-c:v', 'libx264', '-threads', '5',
        '-preset', 'medium', '-crf', '16', '-pix_fmt', 'yuv420p', '-g', '60',
        '-c:a', 'aac', '-b:a', '224k', '-movflags', '+faststart',
        '-metadata', 'title=夜班退货 · 夜港实机剪辑',
        '-metadata', 'comment=Gameplay capture at 60 Hz. Original PCM audio mixed from game event times.',
        str(final)
    ]
    with subprocess.Popen(command, stdin=subprocess.PIPE) as proc:
        for frame in files:
            proc.stdin.write(frame.read_bytes())
        proc.stdin.close()
        if proc.wait():
            raise ValueError('ffmpeg encode failed')
    streams = json.loads(subprocess.check_output([
        'ffprobe', '-loglevel', 'error', '-show_streams', '-of', 'json', str(final)
    ]))['streams']
    video, sound = streams
    assert (video['codec_name'], video['width'], video['height'], video['avg_frame_rate']) == ('h264',1600,900,'60/1')
    assert int(video['nb_frames']) == len(files)
    assert sound['codec_name'] == 'aac' and sound['channels'] == 2 and int(sound['sample_rate']) == RATE
    assert abs(float(sound['duration']) - len(files) / FPS) <= .025
    subprocess.run(['ffmpeg', '-nostdin', '-loglevel', 'error', '-xerror', '-i', str(final), '-f', 'null', '-'], check=True)
    decoded = np.frombuffer(subprocess.check_output([
        'ffmpeg','-loglevel','error','-i',str(final),'-map','0:a:0','-f','f32le','-']), dtype='<f4').reshape((-1, 2))
    peak = float(np.max(np.abs(decoded)))
    similarity = float(np.corrcoef(decoded[:len(mix),0],mix[:,0])[0,1])
    assert .03 < peak < 1 and similarity > .95, (peak, similarity)
    print(f'AAC decode peak {20*math.log10(peak):.2f} dBFS, left channel agreement {similarity:.4f}')
    final.replace(destination)


def main():
    parser = ArgumentParser()
    parser.add_argument('--start', type=int, required=True)
    parser.add_argument('--windows', type=Path, default=WORK/'Development/Windows')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    files, mix, edit = render(args.windows/'TPSGunsDemo/Saved/PixelShift', args.start)
    if args.check:
        return
    with tempfile.TemporaryDirectory(dir=WORK) as t:
        encode(files, mix, DOCS/'img/preview.mp4', Path(t))
    (WORK/f'Preview{args.start}.json').write_text(json.dumps(edit, indent=2), encoding='utf-8')
    page = DOCS.parent / 'index.html'
    data = json.dumps(edit, separators=(',', ':'))
    text, count = re.subn(r'(<script id="edits" type="application/json">).*?(</script>)',
                          lambda m: m[1]+data+m[2], page.read_text('utf-8'), flags=re.S)
    if count != 1:
        raise ValueError('Missing preview timeline on the landing page.')
    page.write_text(text, 'utf-8', newline='\n')


if __name__ == '__main__':
    main()
