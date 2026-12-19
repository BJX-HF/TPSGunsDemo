"""One explicitly launched PixelShift viewport. No desktop, cursor or audio input."""
import argparse
import ctypes as ct
from ctypes import wintypes as win
from fractions import Fraction
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

FPS = 60
SCENES = ('FalconArc', 'GeminiBank', 'TideSeek', 'FalconPierce', 'GeminiArc', 'TideBoss')
HIDDEN = getattr(subprocess, 'CREATE_NO_WINDOW', 0)
TIME_RE = re.compile(rb'\bn:\s*(\d+) pts:\s*(\d+) ')


def marker(folder, name, content):
    with (folder / name).open('x', encoding='utf-8') as f:
        f.write(content + '\n')


class GameWindow:
    """The launcher holds the child process handle. Never search by title or name."""
    def __init__(self, pid):
        self.pid = pid
        self.kernel = ct.WinDLL('kernel32', use_last_error=True)
        self.user = ct.WinDLL('user32', use_last_error=True)
        self.kernel.OpenProcess.restype = win.HANDLE
        self.kernel.OpenProcess.argtypes = [win.DWORD, win.BOOL, win.DWORD]
        self.kernel.WaitForSingleObject.argtypes = [win.HANDLE, win.DWORD]
        self.kernel.CloseHandle.argtypes = [win.HANDLE]
        self.kernel.QueryFullProcessImageNameW.argtypes = [win.HANDLE, win.DWORD, win.LPWSTR, ct.POINTER(win.DWORD)]
        self.user.GetWindowThreadProcessId.argtypes = [win.HWND, ct.POINTER(win.DWORD)]
        self.user.IsWindowVisible.argtypes = [win.HWND]
        self.process = self.kernel.OpenProcess(0x100000 | 0x1000, False, pid)  # wait + query image
        if not self.process:
            raise ct.WinError(ct.get_last_error())
        name = ct.create_unicode_buffer(32768)
        length = win.DWORD(len(name))
        if not self.kernel.QueryFullProcessImageNameW(self.process, 0, name, ct.byref(length)) or (
                Path(name.value) != Path('E:/UE_5.9/Engine/Binaries/Win64/UnrealEditor.exe')):
            self.close()
            raise ValueError('Expected this launch of the UE 5.9 editor')

    def running(self):
        return self.kernel.WaitForSingleObject(self.process, 0) == 258

    def owns(self, hwnd):
        owner = win.DWORD()
        return (0 < hwnd < 2**63 and self.running() and
                self.user.GetWindowThreadProcessId(hwnd, ct.byref(owner)) and owner.value == self.pid)

    def wait_for_viewport(self, folder):
        until = time.monotonic() + 180
        while time.monotonic() < until and self.running() and not (folder / 'Live.stop').exists():
            path = folder / 'Live.window'
            if path.is_file():
                try:
                    data = path.read_text(encoding='ascii').strip()
                except PermissionError:
                    data = ''
                match = re.fullmatch(r'([1-9]\d*) ([1-9]\d*)', data)
                if match:
                    pid, hwnd = map(int, match.groups())
                    if pid != self.pid or not self.owns(hwnd):
                        raise ValueError('The published viewport does not belong to this game')
                    if self.user.IsWindowVisible(hwnd):
                        return hwnd
            time.sleep(.05)
        raise RuntimeError('No active game viewport was published')

    def close(self):
        self.kernel.CloseHandle(self.process)


def encoder(hwnd, width, height, *, synthetic=False):
    # Stamp frames with the same Unix epoch as the game before converting to CFR.
    # GPU BGRA -> NVENC on this workstation uses limited-range BT.601 coefficients.
    args = ['ffmpeg.exe', '-hide_banner', '-nostats', '-loglevel', 'info', '-n',
            '-stats_period', '0.125', '-progress', 'pipe:1']
    if synthetic:
        args += ['-re', '-f', 'lavfi', '-i', f'testsrc2=size={width}x{height}:rate={FPS},format=bgra']
        source = '[0:v]'
    else:
        if not isinstance(hwnd, int) or not 0 < hwnd < 2**63:
            raise ValueError('A specific game window is required')
        source = (f'gfxcapture=hwnd={hwnd}:capture_cursor=0:capture_border=0:max_framerate={FPS}:'
                  f'width={width}:height={height}:resize_mode=scale_aspect:output_fmt=bgra,')
    graph = (source + 'setparams=range=tv:colorspace=smpte170m:color_trc=bt709:color_primaries=bt709,'
             'settb=expr=1/1000000,setpts=time(0)*1000000,showinfo=checksum=0,setpts=PTS-STARTPTS,'
             f'fps={FPS}:start_time=0[v]')
    return args + ['-filter_complex', graph, '-map', '[v]', '-an', '-c:v', 'h264_nvenc',
                   '-colorspace', 'smpte170m', '-color_range', 'tv', '-color_trc', 'bt709',
                   '-color_primaries', 'bt709', '-preset', 'p4', '-rc', 'vbr', '-cq', '17',
                   '-b:v', '0', '-g', '120', '-bf', '0', '-rc-lookahead', '0', '-flush_packets', '1',
                   '-cluster_time_limit', '500', '-f', 'matroska', 'Live.mkv']


def run_encoder(opts, command, connected):
    folder = opts.dir
    log = folder / 'Encoder.log'
    video = folder / 'Live.mkv'
    origin = None
    ready = False
    start = time.monotonic()
    with log.open('xb') as sink, log.open('rb') as reader:
        proc = subprocess.Popen(command, cwd=folder, stdin=subprocess.PIPE, stdout=sink, stderr=subprocess.STDOUT,
                                creationflags=HIDDEN)
        try:
            while proc.poll() is None:
                if (folder / 'Live.stop').exists() or not connected():
                    break
                if not ready:
                    if time.monotonic() - start > 35:
                        raise RuntimeError('Encoder did not produce frames. See Encoder.log')
                    if origin is None:
                        reader.seek(0)
                        stamp = TIME_RE.search(reader.read(65536))
                        if stamp and int(stamp[1]) == 0:
                            origin = int(stamp[2])
                    if origin and video.exists() and video.stat().st_size > 2048:
                        # Do not release the player into combat until packets are on disk.
                        marker(folder, 'Live.ready', str(origin))
                        ready = True
                time.sleep(.025)
        finally:
            if proc.poll() is None:
                try:
                    proc.communicate(b'q\n', timeout=3)
                except subprocess.TimeoutExpired:
                    # A destroyed WGC target may stop supplying frames before FFmpeg
                    # reads q. Only this private child can be stopped here, never UE.
                    proc.terminate()
                    proc.wait(timeout=5)
            proc.stdin.close()
    if not ready:
        raise RuntimeError('Capture did not start. See Encoder.log')
    # An OS close can destroy the HWND just before the stage writes EndPlay.
    until = time.monotonic() + 3
    while not (folder / 'Live.stop').exists() and time.monotonic() < until:
        time.sleep(.03)
    if not (folder / 'Live.stop').exists():
        raise RuntimeError('Capture stopped before the game. Retained source and event log.')
    return origin


def inspect_video(opts):
    raw = subprocess.check_output(['ffprobe.exe', '-v', 'error', '-count_packets', '-show_streams',
                                   '-of', 'json', str(opts.dir / 'Live.mkv')], creationflags=HIDDEN)
    streams = json.loads(raw)['streams']
    if len(streams) != 1:
        raise ValueError('Expected only the game video')
    s = streams[0]
    if (s['codec_name'] != 'h264' or Fraction(s['r_frame_rate']) != FPS or
            (s['width'], s['height']) != (opts.width, opts.height) or float(s.get('start_time', 0)) != 0 or
            s['pix_fmt'] != 'yuv420p' or s.get('color_space') != 'smpte170m' or s.get('color_range') != 'tv'):
        raise ValueError('Unexpected video timing, dimensions or colour format')
    return int(s['nb_read_packets'])


def finish(opts, origin, *, synthetic=False):
    folder = opts.dir
    frames = inspect_video(opts)
    lines = (folder / 'Live.events').read_text(encoding='utf-8-sig').splitlines()
    if not lines or not lines[0].endswith(' START') or ' STOP reason=' not in lines[-1]:
        raise ValueError('Incomplete game log')
    reason = lines[-1].split('reason=')[-1]
    if reason == 'error':
        raise ValueError('The game reported a recording error')
    events = []
    prev = 0
    for line in lines:
        stamp, body = line.split(' ', 1)
        utc = int(stamp)
        if utc < prev or utc < origin:
            raise ValueError('Invalid timestamp or clock mismatch')
        prev = utc
        frame = ((utc - origin) * FPS + 500000) // 1000000
        if body == 'START':
            first = frame
        elif body.startswith('STOP '):
            end = min(frame, frames)
        else:
            kind, payload = body.split(' ', 1)
            if kind not in ('SOUND', 'MUSIC'):
                raise ValueError('Unknown event type')
            events.append((frame, kind, payload))
    if first >= end or end + FPS < frame:
        raise ValueError('Missing video for the captured game clock')
    trace = [f'PixelShift {kind} frame={n} {body}' for n, kind, body in events if first <= n < end]
    if not any(' MUSIC ' in item for item in trace):
        raise ValueError('No music timeline')
    report = dict(scene=opts.scene, seed=opts.seed, fps=FPS, width=opts.width, height=opts.height,
                  video='Live.mkv', startFrame=first, endFrame=end, frames=frames, reason=reason,
                  epochUs=origin, soundEvents=sum(' SOUND ' in item for item in trace), synthetic=synthetic)
    marker(folder, 'Live.log', '\n'.join(trace))
    marker(folder, 'Live.json', json.dumps(report, indent=2))
    print(f'Saved {end-first} frames, {report["soundEvents"]} game sounds. {folder}', flush=True)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dir', type=Path, required=True)
    parser.add_argument('--pid', type=int, required=True)
    parser.add_argument('--scene', choices=SCENES, required=True)
    for name in ('width', 'height', 'seed', 'fps'):
        parser.add_argument('--' + name, type=int, required=True)
    opts = parser.parse_args()
    opts.dir = opts.dir.resolve(strict=True)
    if not all((opts.dir / sub).is_dir() for sub in ('UserDir', 'Frames')):
        raise ValueError('Launch through Showcase.ps1 with a fresh output folder')
    if any((opts.dir / f'Live.{ext}').exists() for ext in ('mkv', 'json', 'events', 'ready', 'log', 'failed', 'stop')):
        raise FileExistsError('Take already exists')
    try:
        if opts.fps != FPS or any(d < 2 or d % 2 or d > 8192 for d in (opts.width, opts.height)):
            raise ValueError('Live video requires even dimensions and 60 fps')
        if not all(shutil.which(tool) for tool in ('ffmpeg.exe', 'ffprobe.exe')):
            raise FileNotFoundError('FFmpeg or FFprobe missing')
        game = GameWindow(opts.pid)
        try:
            hwnd = game.wait_for_viewport(opts.dir)
            print('Preparing game-only capture. Press F8 or pause to finish.', flush=True)
            cmd = encoder(hwnd, opts.width, opts.height)
            if not game.owns(hwnd):
                raise RuntimeError('Game window closed before capture')
            origin = run_encoder(opts, cmd, lambda: game.owns(hwnd))
        finally:
            game.close()
        finish(opts, origin)
    except BaseException as exc:
        if not (opts.dir / 'Live.failed').exists():
            marker(opts.dir, 'Live.failed', str(exc))
        print(f'Live capture failed: {exc}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
