"""Audit Pixel Shift's archived Windows stages and publish one offline QA page.

Paths are relative to Saved/PixelShift unless absolute. Examples:
  python -B Tools/PixelShift/release_report.py STAGE --only auto samples
  python -B Tools/PixelShift/release_report.py STAGE --first N --only assets routes
  python -B Tools/PixelShift/release_report.py DirectJ --first 1500 --only assets auto samples play direct audio routes
  python -B Tools/PixelShift/release_report.py STAGE --first N --only play direct
  python -B Tools/PixelShift/release_report.py STAGE --first N --shipping PLAYER --audit-only

Archive the build logs, SourceRun, Staged.sha256, Staged/Windows and automation
exports under STAGE. PLAYER holds its own Shipping build log, package log,
snapshot, manifest and staged files. The numbered gameplay logs and CSVs stay
in Saved/PixelShift. Only a complete audit may write build.html. If present,
STAGE/PlayerReview.csv supplies the independent review (event,mode,observation,
optional weakest=1 and retest columns). Use one row for each event 出手, 普通命中,
重击, 击败, 连锁 with mode 实玩 or 看图. A script run never fills these fields.
"""
from argparse import ArgumentParser
from collections import Counter
import csv
from hashlib import sha256
from html import escape
import json
import math
import os
from pathlib import Path, PureWindowsPath
import re
import struct

ROOT = Path(__file__).resolve().parents[2]
QA = ROOT / 'Docs/PixelShift/05-qa'
WORK = ROOT / 'Saved/PixelShift'
SOURCE = ROOT / 'Source/LyraGame/PixelShift'
VERSION = '5.9.0-60738873'
BIN = Path('TPSGunsDemo/Binaries/Win64')
WEAPONS = ('赤隼', '双曜', '潮汐')
CARDS = {5: '分叉弹', 6: '大号弹', 7: '追踪弹', 8: '贯穿弹', 9: '弹跳金币', 10: '持久风暴',
         17: '旋转护刃', 18: '火焰脚印', 19: '弱点落雷', 20: '支援机'}
ROUTES = {17: 'orbit', 18: 'trail', 19: 'thunder', 20: 'drone'}
ROUTE_SEEDS = {17: 710014, 18: 710018, 19: 710001, 20: 710005}
REPEATABLE = {3, 11, 12, 14, 15, 16}
PROJECTILES = (5, 6, 7)
ORDINARY_EFFECTS = (*PROJECTILES, 11, 12, *ROUTES)
FIREPOWER, DEFENSE = (1, 0, 14, 15), (2, 3, 4, 13, 16)
OPENINGS = (6, 5, 7)
SPECIALS = (8, 9, 10)
OPENING_EFFECT = {5: 'split', 6: 'heavy', 7: 'turns'}
EFFECTS = tuple(OPENING_EFFECT.values())
OPENING_COLUMNS = {'split': 'split_flights', 'heavy': 'heavy_flights', 'turns': 'seeking_turns'}
ENEMIES = ('跑单仔', '扫码蜂', '投递鲸', '推车蟹', '退货总机', '红蜂')
CONFIGS = {'Development': 'LyraGame.exe', 'Shipping': 'LyraGame-Win64-Shipping.exe'}
# Explicit provenance, never select another archive just because logs are absent.
REUSED_COOK = {'DirectJ': 'DirectI', 'DirectK': 'DirectI', 'DirectL': 'DirectI'}
ART_ONLY_FILES = {Path(name) for name in ('ShiftSignals.cpp', 'ShiftStageArt.cpp', 'ShiftPilot.cpp', 'ShiftPilot.h')}
PRESENTATION = {'DirectK': ('DirectJ', ART_ONLY_FILES),
                'DirectL': ('DirectK', ART_ONLY_FILES | {Path(name) for name in
                            ('PixelRun.h', 'ShiftHUD.cpp', 'ShiftFeedbackTests.cpp')})}


def check(ok, why):
    if not ok:
        raise ValueError(why)


def read(path):
    data = path.read_bytes()
    encoding = 'utf-16' if data.startswith((b'\xff\xfe', b'\xfe\xff')) else 'utf-8-sig'
    return data.decode(encoding).replace('\r\n', '\n')


def digest(path):
    result = sha256()
    with path.open('rb') as stream:
        while block := stream.read(1024 * 1024):
            result.update(block)
    return result.hexdigest()


def snapshot(path):
    return {p.relative_to(path): digest(p) for p in path.rglob('*') if p.is_file()}


def has_routes(stage):
    # Consult the captured build, never today's source tree or an archive label.
    return 'PixelShift ROUTES ' in read(stage / 'SourceRun/ShiftPilot.cpp')


def verify_sources(stage):
    expected = snapshot(stage / 'SourceRun')
    current = snapshot(SOURCE)
    changed = sorted(str(p) for p in expected.keys() | current.keys() if expected.get(p) != current.get(p))
    check(expected and not changed, f'{stage.name}/SourceRun differs from current source: {", ".join(changed)}')
    label = stage.name.removesuffix('Ship')
    if label in PRESENTATION:
        previous, allowed = PRESENTATION[label]
        baseline = snapshot(stage.parent / previous / 'SourceRun')
        check(baseline.keys() == expected.keys(), f'{stage.name}: source file list differs from {previous}')
        extra = {p for p in baseline if baseline[p] != expected[p]} - allowed
        check(not extra, f'{stage.name}: changes outside art or Pilot files: {sorted(map(str, extra))}')
    return expected


def manifest_entries(stage):
    hashes = {}
    for line in read(stage / 'Staged.sha256').splitlines():
        match = re.fullmatch(r'([a-fA-F0-9]{64})  (.+)', line)
        check(match, f'Invalid SHA-256 record: {line}')
        rel = PureWindowsPath(match[2])
        check(not rel.anchor and '..' not in rel.parts and rel not in hashes,
              f'Invalid or duplicate manifest entry: {rel}')
        hashes[rel] = match[1].lower()
    return hashes


def verify_manifest(stage, config):
    win = stage / 'Staged/Windows'
    hashes = manifest_entries(stage)
    # A launch adds runtime configuration, logs and screenshots to the two
    # Saved directories. They are not UAT payload or part of the player ZIP.
    saved = (win / 'Engine/Saved', win / 'TPSGunsDemo/Saved')
    files = set()
    for folder, children, names in os.walk(win):
        parent = Path(folder)
        children[:] = [child for child in children if parent / child not in saved]
        files.update(PureWindowsPath(parent.relative_to(win) / name) for name in names)
    delta = files ^ hashes.keys()
    check(not delta, f'{stage.name} staged file list differs: {sorted(delta)[:5]}')
    executable = PureWindowsPath(BIN / CONFIGS[config])
    required = {executable, PureWindowsPath('LyraGame.exe'), PureWindowsPath('NOTICES.txt'),
                PureWindowsPath('Manifest_UFSFiles_Win64.txt'), PureWindowsPath('Manifest_NonUFSFiles_Win64.txt'),
                PureWindowsPath('TPSGunsDemo/Content/Paks/global.utoc')}
    # Cross-check UAT's own file lists so a truncated stage cannot pass just
    # because its SHA manifest was regenerated after a file disappeared.
    required.update(PureWindowsPath(line.split('\t')[0]) for line in
                    read(win / 'Manifest_NonUFSFiles_Win64.txt').splitlines() if line)
    chunks = [PureWindowsPath(line.split('\t')[0]) for line in read(win / 'Manifest_UFSFiles_Win64.txt').splitlines()
              if line.lower().startswith('tpsgunsdemo/content/paks/') and line.split('\t')[0].endswith('.pak')]
    check(chunks, f'{stage.name}: missing UAT package entries')
    required.update(chunk.with_suffix(ext) for chunk in chunks for ext in ('.pak', '.ucas', '.utoc'))
    check(required <= files and all(PureWindowsPath(BIN / name) not in files
                                    for key, name in CONFIGS.items() if key != config),
          f'{stage.name}: missing stage files or wrong target for {config}')
    for rel, expected in hashes.items():
        check(digest(win.joinpath(*rel.parts)) == expected, f'{stage.name} SHA-256 mismatch: {rel}')
    check(digest(ROOT / 'Binaries/Win64' / executable.name) == hashes[executable],
          f'{stage.name}: outdated {executable.name}')
    return len(hashes), hashes[executable]


def verify_package(stage, config):
    shipping = config == 'Shipping'
    log = read(stage / ('PackageShipping.log' if shipping and (stage / 'PackageShipping.log').exists()
                        else 'Package.log'))
    commands = re.findall(r'Parsing command line: BuildCookRun (.+)', log)
    check(len(commands) == 1, f'{stage.name}: expected one BuildCookRun command')
    flags = set(commands[0].split())
    required = {'-target=LyraGame', '-platform=Win64', f'-clientconfig={config}',
                '-map=/Game/Maps/L_PixelShift', '-pak', '-iostore', '-stage'}
    check(required <= flags and 'STAGE COMMAND COMPLETED' in log
          and 'AutomationTool exiting with ExitCode=0 (Success)' in log, f'{stage.name}: UAT {config} stage')
    fresh = '-cook' in flags
    check(fresh != ('-skipcook' in flags) and (fresh or not shipping),
          f'{stage.name}: expected one cook mode and a full cook for Shipping')
    # A -skipcook stage has no cooker's engineversion line. Bind its target
    # receipt to the same current executable hashed by verify_manifest.
    version_ok = f'engineversion="{VERSION}+' in log
    if not version_ok and not fresh and 'engineversion="' not in log:
        receipt = json.loads(read((ROOT / 'Binaries/Win64' / CONFIGS[config]).with_suffix('.target')))
        v = receipt['Version']
        version_ok = (receipt['Configuration'] == config and receipt['TargetName'] == 'LyraGame'
                      and receipt['Platform'] == 'Win64'
                      and receipt['Launch'] == '$(ProjectDir)/Binaries/Win64/' + CONFIGS[config]
                      and f'{v["MajorVersion"]}.{v["MinorVersion"]}.{v["PatchVersion"]}-{v["Changelist"]}' == VERSION)
    check(version_ok and 'E:/UE_5.9/Engine/' in log.replace('\\', '/'),
          f'{stage.name}: expected UE {VERSION} from E:/UE_5.9')
    def option(key):
        values = re.findall(r'(?:^|\s)-' + key + r'=("[^"]+"|\S+)', commands[0])
        check(len(values) == 1, f'{stage.name}: missing or duplicate -{key}')
        return PureWindowsPath(values[0].strip('"'))
    check(option('project') == PureWindowsPath(ROOT / 'TPSGunsDemo.uproject') and
          option('stagingdirectory') == PureWindowsPath(stage / 'Staged'), f'{stage.name}: wrong project or stage')
    cooked = option('cookoutputdir')
    registry = cooked / 'TPSGunsDemo/Metadata/DevelopmentAssetRegistry.bin'
    inputs = re.findall(r'LogIoStore: Display: Using input asset registry: (.+)', log)
    packages = re.findall(r'LogIoStore: Display: Input:\s+(\d+) Packages\b', log)
    check(list(map(PureWindowsPath, inputs)) == [registry] and len(packages) == 1 and int(packages[0]) > 0,
          f'{stage.name}: IoStore input does not match cook output')
    warnings = None
    if fresh:
        generated = re.findall(r'Generated development asset registry (.+?) num assets ', log)
        totals = re.findall(r'Packages Cooked: (\d+), Packages Incrementally Skipped: (\d+), '
                            r'Packages Skipped by Platform: (\d+), Total Packages: (\d+)', log)
        success = re.findall(r'Success - 0 error\(s\), (\d+) warning\(s\)', log)
        check('COOK COMMAND STARTED' in log and 'COOK COMMAND COMPLETED' in log
              and list(map(PureWindowsPath, generated)) == [registry] and len(totals) == len(success) == 1
              and not {'-iterate', '-iterativecooking', '-cookonthefly'} & {s.lower() for s in flags},
              f'{stage.name}: expected a completed, non-incremental cook')
        count, skipped, excluded, total = map(int, totals[0])
        check(skipped == 0 and count + excluded == total and count == int(packages[0]),
              f'{stage.name}: partial cook or IoStore package count differs')
        warnings = int(success[0])
    else:
        check('COOK COMMAND STARTED' not in log and 'COOK COMMAND COMPLETED' not in log,
              f'{stage.name}: contradictory -skipcook log')
    gamepad = set(re.findall(r'UEndpointSubmix \[(Gamepad(?:Audio|Vibration)Submix)\].+?Changing to \[Default Endpoint\]', log))
    return dict(fresh=fresh, cooked=cooked, packages=int(packages[0]), warnings=warnings, gamepad=len(gamepad))


def verify_build(stage, config):
    shipping = config == 'Shipping'
    sources = verify_sources(stage)
    if not shipping:
        editor = read(stage / 'Editor.log')
        check('LyraEditor Win64 Development' in editor and 'Result: Succeeded' in editor,
              f'{stage.name} editor compilation failed')
    game = read(stage / ('Shipping.log' if shipping and (stage / 'Shipping.log').exists() else 'Game.log'))
    check(f'LyraGame Win64 {config}' in game and 'Result: Succeeded' in game,
          f'{stage.name} {config} compilation failed')
    package = verify_package(stage, config)
    count, binary = verify_manifest(stage, config)
    return dict(label=stage.name, config=config, binary=binary, files=count, sources=sources, package=package)


def iostore_assets(index):
    """Read the UE 5.9 unencrypted directory index, never the cooked bulk data."""
    raw = index.read_bytes()
    check(raw.startswith(b'-==--==--==--==-\x08') and len(raw) >= 144, f'{index}: unexpected IoStore version')
    chunks = struct.unpack_from('<I', raw, 24)[0]
    size = struct.unpack_from('<I', raw, 48)[0]
    if not size:
        return
    # In TOC v8 a 24-byte FIoStoreTocEntryMeta per chunk follows the index.
    end = len(raw) - chunks*24
    offset = end-size
    check(offset >= 144, f'{index}: invalid index length')

    def take(length):
        nonlocal offset
        check(0 <= length <= end-offset, f'{index}: short directory index')
        offset += length
        return raw[offset-length:offset]

    def integer():
        return struct.unpack('<i', take(4))[0]

    def string():
        n = integer()
        return (take(n).decode('latin-1') if n >= 0 else take(-2*n).decode('utf-16-le')).rstrip('\0')

    mount = string()
    folders = list(struct.iter_unpack('<iiii', take(16*integer())))
    files = list(struct.iter_unpack('<iii', take(12*integer())))
    strings = [string() for _ in range(integer())]
    check(offset == end and folders, f'{index}: invalid directory index')
    seen_dirs, seen_files = set(), set()
    stack = [(0, mount)]
    prefix = '../../../TPSGunsDemo/Content/PixelShift/'
    while stack:
        folder, path = stack.pop()
        check(folder in range(len(folders)) and folder not in seen_dirs, f'{index}: invalid folder link')
        seen_dirs.add(folder)
        name, child, sibling, entry = folders[folder]
        if sibling != -1:
            stack.append((sibling, path))
        if folder:
            check(name in range(len(strings)), f'{index}: invalid folder name')
            path += strings[name] + '/'
        if child != -1:
            stack.append((child, path))
        while entry != -1:
            check(entry in range(len(files)) and entry not in seen_files, f'{index}: invalid file link')
            seen_files.add(entry)
            name, entry, chunk = files[entry]
            check(name in range(len(strings)), f'{index}: invalid file name')
            full = path + strings[name]
            if full.startswith(prefix) and full.endswith('.uasset'):
                check(chunk in range(chunks), f'{index}: invalid package chunk index')
                yield full.removeprefix(prefix).removesuffix('.uasset')


def verify_containers(stage, packages):
    win = stage / 'Staged/Windows'
    paks = win / 'TPSGunsDemo/Content/Paks'
    base = PureWindowsPath(paks.relative_to(win))
    listed = {rel.name: value for rel, value in manifest_entries(stage).items() if rel.parent == base}
    actual = {p.name: digest(p) for p in paks.iterdir() if p.is_file()}
    check(listed and listed == actual, f'{stage.name}: containers differ from SHA-256 manifest')
    indices = {p.stem for p in paks.glob('*.utoc')}
    check(indices == {p.stem for p in paks.glob('*.ucas')} and 'global' in indices
          and indices - {'global'} == {p.stem for p in paks.glob('*.pak')},
          f'{stage.name}: missing or unmatched IoStore containers')
    staged = {key for index in paks.glob('*.utoc') for key in iostore_assets(index)}
    delta = staged ^ packages
    check(not delta, f'{stage.name}: {len(delta)} IoStore paths differ, including {sorted(delta)[:8]}')
    # UAT regenerates .pak files at staging. Only the IoStore data and
    # directory pairs must also match the original cook byte for byte.
    return {k: v for k, v in actual.items() if k.endswith(('.ucas', '.utoc'))}


def verify_assets(stage, shipping=None, require_stage=True):
    art, content = ROOT / 'SourceArt/PixelShift', ROOT / 'Content/PixelShift'
    groups = {}
    for folder, count in (('Cast', 61), ('Port', 20), ('Signals', 13)):
        meshes = json.loads(read(art / f'{folder}.json'))['meshes']
        groups[folder] = {'SM_' + mesh['name'] for mesh in meshes}
        check(len(meshes) == len(groups[folder]) == count, f'{folder}: expected {count} distinct meshes')
    groups['Sound'] = {'A_' + path.stem for path in (art / 'Sound').glob('*.wav')}
    groups['Surfaces'] = {'M_Shift' + name for name in ('Deck', 'Ink', 'Port', 'Prop', 'Sky', 'Water')}
    check(len(groups['Sound']) == 39 and {'A_Slash', 'A_Cinder', 'A_Thunder', 'A_Bot'} <= groups['Sound']
          and {'SM_OrbitBlade', 'SM_Ember', 'SM_SkySpark', 'SM_WingBot'} <= groups['Signals'],
          'missing new meshes or sounds')
    packages = {'DA_07'}
    for folder, names in groups.items():
        kind = {'Sound': b'SoundWave', 'Surfaces': b'Material'}.get(folder, b'StaticMesh')
        for name in names:
            key = f'{folder}/{name}'
            path = content / f'{key}.uasset'
            raw = path.read_bytes()
            check(raw.startswith(bytes.fromhex('c1832a9e')) and kind in raw and
                  f'/Game/PixelShift/{key}'.encode() in raw, f'{path}: invalid package or class')
            packages.add(key)
    found = {p.relative_to(content).with_suffix('').as_posix() for p in content.rglob('*.uasset')}
    check(found == packages, f'PixelShift package list differs: {sorted(found ^ packages)}')
    registry = (content / 'DA_07.uasset').read_bytes()
    refs = {s.decode() for s in re.findall(rb'/Game/PixelShift/([A-Za-z0-9_/]+)', registry)}
    check(registry.startswith(bytes.fromhex('c1832a9e')) and refs == packages,
          f'DA_07 references differ: {sorted(refs ^ packages)}')
    # Only the actual UAT command can select a donor. A fresh K cook needs
    # its own import evidence even when a valid DirectI is available.
    development = None
    if require_stage or shipping or (stage / 'Package.log').exists() or (stage / 'Staged').exists():
        development = verify_package(stage, 'Development')
    origin = stage
    if development and not development['fresh']:
        check(stage.name in REUSED_COOK, f'{stage.name}: unknown source for reused cook')
        origin = stage.parent / REUSED_COOK[stage.name]
    elif stage.name == 'DirectJ':
        raise ValueError('DirectJ: expected the archived DirectI cook reuse')
    full_import = origin.name == 'DirectK' and (origin / 'Import.log').is_file()
    for folder in (('',) if full_import else ('Signals', 'Sound')):
        log = read(origin / f'Import{folder}.log')
        commands = re.findall(r'LogInit: Command Line: (.+)', log)
        limited = re.findall(r'(?:^|\s)-Only=(\S+)', commands[0], re.I) if commands else []
        saved = re.findall(r'LogSavePackage: Moving output files for package: /Game/PixelShift/(\S+)', log)
        expected = packages if full_import else {'DA_07'} | {f'{folder}/{name}' for name in groups[folder]}
        check(f'LogInit: Engine Version: {VERSION}+' in log and len(commands) == 1
              and '-run=PixelShiftImport' in commands[0].split() and limited == ([] if full_import else [folder])
              and 'PixelShiftImportCommandlet_0 finished execution (result 0)' in log
              and 'Success - 0 error(s), 0 warning(s)' in log and 'Log file closed' in log
              and set(saved) == expected, f'{origin.name}/Import{folder}: incomplete or different package list')
    check('PASS 13 signals ' in read(origin / 'SignalsAudit.log') and
          'Verified 36 effects, 3 loops ' in read(origin / 'SoundCheck.log'), 'missing art or sound audit')
    checked = []
    pairs, cook, player = 0, None, None
    if development:
        cook = development if origin == stage else verify_package(origin, 'Development')
        check(cook['fresh'], f'{origin.name}: import evidence requires the original full cook')
        original = verify_containers(origin, packages)
        checked.append(origin.name)
        if stage != origin:
            check(development['cooked'] == cook['cooked'] and development['packages'] == cook['packages'],
                  f'{stage.name}: cook differs from {origin.name}')
            check(verify_containers(stage, packages) == original,
                  f'{stage.name}: IoStore data or indices differ from {origin.name}')
            pairs = len(original)//2
            checked.append(stage.name)
        if shipping:
            if stage.name in PRESENTATION:
                check(shipping.name == stage.name+'Ship', f'{stage.name}: expected matching player evidence')
            player = verify_package(shipping, 'Shipping')
            check(player['fresh'] and player['cooked'] != cook['cooked'],
                  f'{shipping.name}: expected a separate, complete Shipping cook')
            verify_containers(shipping, packages)
            checked.append(shipping.name)
    return dict(meshes=sum(len(groups[k]) for k in ('Cast', 'Port', 'Signals')),
                sounds=len(groups['Sound']), materials=len(groups['Surfaces']), stages=checked,
                imports=origin.name, pairs=pairs, cook=cook, player=player)


def automation(path):
    report = json.loads(read(path))
    check(all(report[k] == 0 for k in ('failed', 'notRun', 'inProcess', 'succeededWithWarnings')),
          f'{path}: failed, skipped, running or warning results')
    names = {t['fullTestPath'] for t in report['tests']
             if t['state'] == 'Success' and not t['warnings'] and not t['errors']}
    check(len(names) == len(report['tests']) == report['succeeded'], f'{path}: missing or duplicate tests')
    return report, names


def first_boss_offer(stage):
    # Match the archived rule to its independent regression test. Earlier builds
    # have the same card IDs but use the regular pool on all boss clears.
    rules = read(stage / 'SourceRun/ShiftRules.cpp')
    feature = bool(re.search(r'Room\s*==\s*4\s*&&\s*!bAgain', rules))
    tested = 'PixelShift.Perks.FirstBossDraft' in read(stage / 'SourceRun/ShiftTests.cpp')
    check(feature == tested and (stage.name not in REUSED_COOK or feature),
          f'{stage.name}: first-boss offer rule and regression test disagree')
    return feature


def draft_page(seed, after, owned, seen, boss_offer):
    """Reconstruct one non-rerolled Pilot or trial page. 'after' is one-based."""
    state = seed + (after-1)*1337 + 123

    def slot(count):
        nonlocal state
        # UE 5.9 FRandomStream uses the upper 23 bits and a float32 product.
        state = (state * 196314165 + 907633515) & 0xffffffff
        return int(struct.unpack('<f', struct.pack('<f', (state >> 9)*count / (1 << 23)))[0])

    cards = []

    def pick(pool):
        available = [c for c in pool if (c not in owned or c in REPEATABLE) and c not in cards]
        if not available:
            return False
        best = [c for c in available if c not in seen] or [c for c in available if c not in owned] or available
        cards.append(best[slot(len(best))])
        return True

    if boss_offer and after == 5 and len(set(owned).intersection(PROJECTILES)) == 1:
        pick(PROJECTILES)
    if not cards:
        pick(ORDINARY_EFFECTS[:5] if after == 1 else ORDINARY_EFFECTS)
    pick(FIREPOWER)
    pick(DEFENSE)
    while len(cards) < 3:
        check(pick(ORDINARY_EFFECTS) or pick(FIREPOWER) or pick(DEFENSE), 'no eligible draft cards')
    for i in (2, 1, 0):
        j = slot(i+1)
        cards[i], cards[j] = cards[j], cards[i]
    seen.update(cards)
    return cards


def verify_route_deals(rows, boss_offer):
    """PerkRoutes prioritizes its target, then follows the control's ordinary policy."""
    for row in rows:
        target, acquired = row['target_perk'], 0
        owned, seen = {row['opening']}, set(PROJECTILES)
        site = f'PerkRoutes {row["seed"]}/{row["weapon"]}/{row["strategy"]}'
        for after in range(1, row['zone']):
            cards = draft_page(row['seed'], after, owned, seen, boss_offer)
            if target in cards:
                choice, acquired = target, after
            else:
                pool = FIREPOWER if after == 1 else ORDINARY_EFFECTS if after % 3 == 2 else DEFENSE
                choice = next((c for c in cards if c in pool), cards[0])
            if after == 1:
                check(row['first_card'] == choice, f'{site}: first choice differs from natural offer')
            owned.add(choice)
        check(acquired == row['first_offered_room'] == row['acquired_room'], f'{site}: incorrect target offer')
        check(all(not row[name+'_hits'] or card in owned for card, name in ROUTES.items()),
              f'{site}: damage from unowned perk')


def verify_auto(stage):
    report, names = automation(stage / 'Tests.json')
    pixel = sorted(n.removeprefix('PixelShift.') for n in names if n.startswith('PixelShift.'))
    lyra = sum(n.startswith('Lyra.Recoil.') for n in names)
    suites = Counter(n.split('.')[0] for n in pixel)
    check(len(pixel) + lyra == len(names) and len(pixel) >= 67 and lyra >= 94 and suites['Direct'] >= 19,
          f'{stage.name}: PixelShift={len(pixel)}, Lyra.Recoil={lyra}, Direct={suites["Direct"]}')
    # The archived declarations determine the per-build count, including new
    # Direct tests. A successful but unrelated test cannot replace a missing one.
    declaration = re.compile(r'IMPLEMENT_(?:CUSTOM_)?SIMPLE_AUTOMATION_TEST\s*\(\s*\w+,\s*'
                             r'(?:TEXT\(\s*)?"PixelShift\.([\w.]+)"')
    expected = {test for src in (stage / 'SourceRun').rglob('*.cpp') for test in declaration.findall(read(src))}
    required = {'Gear.RunWeaponLock', 'Gear.ReloadOnly', 'Gear.ImmediateReload', 'Direct.GeminiBounce',
                'Direct.FalconPierce', 'Direct.TideStorm', 'Direct.VortexBrake', 'Express.RedBeeFirst',
                'Pressure.EarlyRoomLedger', 'Automation.ImpactMotion', 'Rules.CampaignAndEndless',
                'Rules.EndlessScaling', 'Balance.Strategies'}
    if has_routes(stage):
        required.update(('Perks.NaturalOffers', 'Balance.PerkRoutes', 'Balance.VortexEdge',
                         'Rules.FirstWaveDraft', 'Rules.SeededOffers', 'Rules.RepeatedCardRanks', 'Special.FreshOffers'))
        if first_boss_offer(stage):
            required.add('Perks.FirstBossDraft')
        required.update('Perks.' + name.title() for name in ROUTES.values())
    check(required <= set(pixel), f'{stage.name}: missing tests {sorted(required - set(pixel))}')
    missing, unexpected = expected - set(pixel), set(pixel) - expected
    check(not missing and not unexpected,
          f'{stage.name}: missing tests {sorted(missing)}, absent from source {sorted(unexpected)}')
    return dict(pixel=pixel, lyra=lyra, direct=suites['Direct'], duration=report['totalDuration'],
                date=report['reportCreatedOn'], edge=edge_counts(report), acquired=route_counts(report))


def edge_counts(report):
    for test in report['tests']:
        if test['fullTestPath'] == 'PixelShift.Balance.VortexEdge':
            messages = [entry['event']['message'] for entry in test['entries']]
            counts = re.findall(r'VortexEdge earlier initial shots (\d+)/(\d+), earlier initial hits (\d+)/(\d+)',
                                '\n'.join(messages))
            check(len(counts) == 1, 'Tests.json: missing or repeated VortexEdge summary')
            shots, n, hits, m = map(int, counts[0])
            check(n == m and 0 < shots <= n and 0 <= hits <= n, 'Tests.json: invalid VortexEdge counts')
            return n, shots, hits
    return None


def route_counts(report):
    for test in report['tests']:
        if test['fullTestPath'] == 'PixelShift.Balance.PerkRoutes':
            messages = '\n'.join(entry['event']['message'] for entry in test['entries'])
            counts = re.findall(r'PerkRoutes acquired orbit=(\d+) trail=(\d+) thunder=(\d+) drone=(\d+) '
                                r'across 144 runs per route', messages)
            check(len(counts) == 1, 'Tests.json: missing or repeated PerkRoutes summary')
            acquired = dict(zip(ROUTES.values(), map(int, counts[0])))
            check(all(0 < n <= 144 for n in acquired.values()), 'Tests.json: invalid PerkRoutes counts')
            return acquired
    return {}


SAMPLE_TITLES = {'Trials': '短样本', 'Validation': '独立局号验证', 'SpecialTrials': '第一关后专属对照',
                 'Lineup': '第二关后专属对照', 'Dispatch': '第三关可选挑战'}


def verify_samples(stage):
    # Use exactly the same campaign keys and per-room ledger as pressure.html.
    # This also compares repeated controls across tables and handles wins where
    # remaining HP rounds to 0.0 in the CSV.
    if __package__:
        from .pressure_lab import read_archive
    else:
        from pressure_lab import read_archive
    for step in ('Validation', 'Special', 'Lineup', 'Dispatch'):
        _, names = automation(stage / f'{step}.json')
        check(names == {'PixelShift.Balance.Strategies'}, f'{stage.name}/{step}: expected one strategy test')
    archive = read_archive(stage.name, stage.parent)
    check(archive.direct and archive.room_detail, f'{stage.name}: missing current timing, bounce or room counters')
    matched = 0
    if stage.name in PRESENTATION:
        previous, _ = PRESENTATION[stage.name]
        tables = {*SAMPLE_TITLES, 'VortexEdge', 'PerkRoutes'}
        check(len(archive.sources) == len(tables) and {name for name, _, _ in archive.sources} == tables,
              f'{stage.name}: expected all seven simulation exports')
        for name, rows, exported_hash in archive.sources:
            check(exported_hash == digest(stage.parent / previous / f'{name}.csv'),
                  f'{stage.name}: {name}.csv differs from {previous} (expected identical simulation output)')
            matched += rows
    # Keep the optional paired range comparison separate from the five main
    # tables. The main trials already contain a subset of its control runs.
    tests = automation(stage / 'Tests.json')[0]
    edge = edge_counts(tests)
    check(bool(edge) == bool(archive.edge), f'{stage.name}: VortexEdge.csv and Tests.json disagree')
    if edge:
        def earlier(field):
            return sum(b[field] >= 0 and (a[field] < 0 or b[field] < a[field]) for a, b in archive.edge)
        check(edge == (len(archive.edge), earlier('first_fire_time'), earlier('first_hit_time')),
              f'{stage.name}: VortexEdge times disagree with automation')
    acquired = route_counts(tests)
    check(bool(acquired) == bool(archive.perk_routes) == has_routes(stage),
          f'{stage.name}: PerkRoutes.csv, Tests.json and Pilot source disagree')
    perks = []
    if acquired:
        check(edge and edge[0] == 144 and len(archive.perk_routes) == 720,
              f'{stage.name}: missing VortexEdge pairs or PerkRoutes records')
        verify_route_deals(archive.perk_routes, first_boss_offer(stage))
        for card, name in ROUTES.items():
            rows = [row for row in archive.perk_routes if row['strategy'] == name]
            triggered = sum(r['target_hits'] > 0 and r['target_damage'] > 0 for r in rows)
            check(len(rows) == 144 and sum(r['acquired'] for r in rows) == acquired[name]
                  and 0 < triggered <= acquired[name], f'{stage.name}: {name} count or damage disagrees')
            perks.append((CARDS[card], len(rows), acquired[name], triggered))
    summary = []
    check(SAMPLE_TITLES.keys() <= archive.tables.keys(), f'{stage.name}: missing campaign tables')
    for name, grouped in archive.tables.items():
        # read_archive has already checked every canonical profile and seed.
        seeds = len({key[1] for key in grouped})
        routes = len({key[0] for key in grouped})
        rows = read_rows(stage / f'{name}.csv', len(grouped))
        required = {*OPENING_COLUMNS.values(), 'vortex_first_damage',
                    'vortex_tick_damage', 'vortex_damage'}
        check(required <= rows[0].keys(), f'{name}: missing columns {sorted(required - rows[0].keys())}')
        for i, row in enumerate(rows, 2):
            site = f'{name}:{i}'
            opening = int(row['opening'])
            effects = {key: int(row[column]) for key, column in OPENING_COLUMNS.items()}
            check(min(effects.values()) >= 0 and opening in OPENING_EFFECT and effects[OPENING_EFFECT[opening]] > 0,
                  f'{site}: invalid opening effect')
            check(int(row['explosions']) >= 0, f'{site}: negative explosions')
            if name != 'Dispatch':
                check(int(row['tide']) == int(row['vortex_shots']), f'{site}: Tide shot count')
            first, ticks, water = (float(row[k]) for k in
                                   ('vortex_first_damage', 'vortex_tick_damage', 'vortex_damage'))
            check(min(first, ticks, water) >= 0 and abs(first + ticks - water) < .16
                  and (int(row['vortex_first_hits']) or not first) and (int(row['vortex_ticks']) or not ticks),
                  f'{site}: invalid vortex damage')
        runs = grouped.values()
        summary.append((name, SAMPLE_TITLES.get(name, name), seeds, routes, len(rows), sum(r.clear == 15 for r in runs),
                        sum(r.stalls for r in runs)))
    return dict(tables=summary, edge=edge, perks=perks, matched=matched)


def fields(line):
    return dict(re.findall(r'(?:^|\s)(\w+)=(\S+)', line))


class Run:
    """One PixelPilot process. Keep the original command line bound to its log and stage."""

    def __init__(self, stage, prefix, number, mode, outcomes):
        self.number = number
        self.name = f'{prefix}{number}.log'
        win = stage / 'Staged/Windows'
        self.folder = win / f'TPSGunsDemo/Saved/PixelShift/Pilot_{number:02d}'
        log = read(WORK / self.name)
        self.require('Log file closed' in log and not re.search(
            r'Fatal error:|: Error:|Ensure condition failed:|PixelShift missing audio', log), 'abnormal exit')
        self.require(f'LogInit: Engine Version: {VERSION}+' in log and
                     'LogInit: Build Configuration: Development' in log and
                     'PixelShift READY ' in log and 'B_Siris_CharacterPart_C' in log, 'wrong build or missing character')
        base = re.search(r'LogInit: Base Directory: (.+)', log)
        command = re.search(r'LogInit: Command Line: (.+)', log)
        self.require(base and command and PureWindowsPath(base[1]) == PureWindowsPath(win / BIN),
                     f'expected Development stage {stage.name}')
        self.options = dict(re.findall(r'(?:^|\s)-(\w+)(?:=(\S+))?', command[1]))
        self.require({'PixelPilot', 'RenderOffscreen'} <= self.options.keys() and
                     self.options['PixelSet'] == str(number) and self.options['PixelPass'] == mode,
                     f'expected PixelSet={number} PixelPass={mode}')
        self.seed = int(self.options['PixelSeed'])
        self.size = int(self.options['ResX']), int(self.options['ResY'])
        self.photos = 'NoPhotos' not in self.options and 'PixelFilm' not in self.options
        self.underruns = log.count('Audio Buffer Underrun')
        self.after_ready = log.partition('PixelShift READY ')[2].count('Audio Buffer Underrun')
        self.lines = re.findall(r'LogTemp: Display: PixelShift (.+)', log)
        self.require(all('assist=1' not in line for line in self.lines), 'assist enabled')
        self.outcome = self.line('END').split()[0]
        self.require(self.outcome in outcomes.split(), f'expected {outcomes}, got {self.outcome}')
        self.end = self.one('END')
        self.perf = self.one('PERF')
        self.stats = self.one('CAMPAIGN')
        self.reloads = self.one('RELOADS')
        self.effects = self.one('DIRECT')
        self.routes = self.one('ROUTES') if has_routes(stage) else {}
        self.boss_offer = mode == 'Perk' and bool(self.routes) and first_boss_offer(stage)
        self.require(bool(self.routes) == bool(self.all('ROUTES')), 'unexpected or empty route summary')
        if self.routes and mode != 'Perk':
            self.require(not self.all('ROUTE_HIT') and not self.all('DRAFT') and
                         all(float(self.routes[f'{name}_{key}']) == 0 for name in ROUTES.values()
                             for key in ('hits', 'damage')), 'route effects outside a perk run')
        self.shots = tuple(map(int, self.end['F'].split('/')))
        tool = int(self.stats['tool'])
        self.require(tool in range(3) and len(self.shots) == 3 and min(self.shots) >= 0 and
                     sum(self.shots) == self.shots[tool], 'weapon changed or invalid shot counts')
        self.require(int(self.stats['vortex']) == self.shots[2] and
                     0 <= int(self.stats['slow']) <= int(self.stats['ticks']) and
                     (self.shots[2] or self.stats['ticks'] == '0'), 'unexpected vortex or slow')
        self.pressure = self.one('PRESSURE')
        foes = self.all('FOE')
        self.require([int(x['kind']) for x in foes] == list(range(6)) and
                     all(0 <= int(x['hits']) <= int(x['attacks']) and float(x['damage']) >= 0
                         and bool(int(x['hits'])) == bool(float(x['damage'])) for x in foes) and
                     int(self.pressure['stalls']) >= 0 and int(self.pressure['explosions']) >= 0 and
                     sum(int(x['hits']) for x in foes) == int(self.end['hitsTaken']) and
                     abs(sum(float(x['damage']) for x in foes) - float(self.pressure['lost'])) <= .35001,
                     'enemy hit or damage totals')
        self.slides = self.all('SLIDE')
        if self.slides or (tool == 1 and mode == 'Perk' and prefix in ('Campaign', 'Perk')):
            self.verify_slides(stage, tool, mode)
        if self.all('REACTION') or (self.photos and self.folder.is_dir() and any(self.folder.glob('fx_contact_*.png'))):
            self.verify_reactions(mode)
        if mode == 'Perk' and self.outcome in ('WON', 'LOST'):
            # The result screen and the final summary describe the same
            # simulation only when the player did not continue into endless.
            state = self.one('STATE=6' if self.outcome == 'WON' else 'STATE=5')
            totals = dict(zone=self.end['zone'], hp=self.end['hp'], score=self.end['score'],
                          filled=self.reloads['filled'], hurt=self.end['hitsTaken'], taken=self.pressure['lost'],
                          bosses=self.stats['bosses'], endless='0')
            self.require(all(state[k] == v for k, v in totals.items()), 'result screen and totals disagree')

    def require(self, ok, why):
        check(ok, f'{self.name}: {why}')

    def line(self, key):
        matches = [s[len(key)+1:] for s in self.lines if s.startswith(key+' ')]
        self.require(len(matches) == 1, f'expected one {key}, found {len(matches)}')
        return matches[0]

    def one(self, key):
        return fields(self.line(key))

    def all(self, key):
        return [fields(line) for line in self.lines if line.startswith(key+' ')]

    def frames(self, labels):
        for label in labels.split():
            path = self.folder / f'{label}.png'
            with path.open('rb') as stream:
                header = stream.read(24)
            self.require(header[:8] == b'\x89PNG\r\n\x1a\n' and header[12:16] == b'IHDR'
                         and struct.unpack('>II', header[16:24]) == self.size, f'wrong PNG size for {label}')

    def verify_reactions(self, mode):
        # A surviving target can leave the frame or die. Only validate frames
        # actually logged by the Pilot, with no minimum duration or visual claim.
        self.require(self.photos and mode == 'Perk' and 'PixelRoute' not in self.options,
                     'unexpected contact capture')
        fps = int(self.options.get('fps', '0'))
        self.require('deterministic' in self.options and 30 <= fps <= 120, 'invalid contact capture clock')
        last, frames = {}, set()
        for row in self.all('REACTION'):
            label = row['frame']
            match = re.fullmatch(r'fx_contact_(mob|boss)_(00|01|02|03|05|08|12)', label)
            self.require(match and label not in frames, f'invalid reaction frame {label}')
            group, n = match[1], int(match[2])
            target = room, who, kind = tuple(int(row[key]) for key in ('room', 'who', 'kind'))
            age, hp = float(row['age']), float(row['hp'])
            self.require(1 <= room <= int(self.end['zone']) and who > 0 and kind in range(len(ENEMIES))
                         and (kind == 4) == (group == 'boss') and 0 <= hp < math.inf and 0 <= age < math.inf,
                         f'invalid reaction target {label}')
            previous, frame, time, health = last.get(group, (target, -1, 0, hp))
            self.require(previous == target and frame < n and time <= age and hp <= health and
                         (n == 0 if frame < 0 else abs(age - time - (n - frame) / fps) <= .001),
                         f'inconsistent reaction sequence {label}')
            last[group] = target, n, age, hp
            frames.add(label)
        self.require(frames == {p.stem for p in self.folder.glob('fx_contact_*.png')},
                     'reaction log and image set differ')
        self.frames(' '.join(sorted(frames)))

    def verify_slides(self, stage, tool, mode):
        self.require(tool == 1 and mode in ('Perk', 'Direct'), 'unexpected displacement outside Gemini')
        # Short opening takes can end before a single target survives a coin.
        # Only the later Pilot builds track surviving enemies during full runs.
        recorded = 'PixelShift SLIDE ' in read(stage / 'SourceRun/ShiftPilot.cpp')
        if not self.slides and (not recorded or mode == 'Direct'):
            return
        room = 0
        for line in self.lines:
            if line.startswith('CHECK '):
                room = int(fields(line)['zone'])
            if not line.startswith('SLIDE '):
                continue
            row = fields(line)
            kind = int(row['kind'])
            distance, expected = float(row['distance']), float(row['expected'])
            # The launch estimate covers one impulse. A wall can truncate it
            # and another coin can move the same enemy before tracking ends.
            self.require(int(row['room']) == room and 1 <= room <= int(self.end['zone'])
                         and int(row['id']) > 0 and kind in range(len(ENEMIES)) and kind != 4
                         and 0 <= float(row['hp']) < math.inf and 0 < expected < math.inf
                         and 0 <= distance < math.inf, f'invalid Gemini displacement: {line}')
        visible = any(float(row['distance']) > 10 for row in self.slides)
        if mode == 'Perk' and recorded and self.outcome in ('WON', 'ENDLESS'):
            self.require(visible, 'no surviving target displaced over 10 cm in Gemini campaign')
        if self.photos and visible:
            self.frames('66_push 67_settle')

    def locked(self, tool, opening):
        self.require(0 <= tool < 3 and opening in OPENINGS, 'unknown weapon or first pick')
        self.require(self.options['PixelPerk'] == str(SPECIALS[tool]) and self.one('BEGIN')['seed'] == str(self.seed)
                     and self.one('OPENING')['perk'] == str(opening), 'weapon, seed or first pick')
        for line in self.lines:
            if line.startswith(('STATE=', 'BEGIN ', 'CHECK ', 'OPENING ', 'ENTER ', 'ENDLESS ', 'CAMPAIGN ')):
                values = fields(line)
                self.require(values['tool'] == str(tool) and values.get('seed', str(self.seed)) == str(self.seed),
                             f'changed weapon or seed at {line}')
                if line.startswith('STATE='):
                    self.require(values['assist'] == '0', 'missing disabled assist')
        self.require(self.shots[tool] > 0 and int(self.effects[OPENING_EFFECT[opening]]) > 0,
                     'shots or opening effect')
        self.tool, self.opening = tool, opening
        if self.routes and self.options['PixelPass'] == 'Perk':
            self.verify_drafts()

    def verify_drafts(self):
        """Replay the Pilot's offer, choice, room entry and first visible contact in log order."""
        preferred = int(self.options.get('PixelRoute', -1))
        self.require(preferred in ROUTES if self.outcome == 'ROUTE' else preferred == -1,
                     'unexpected preferred card')
        room, checked, pending = 0, 0, None
        owned, contacts = Counter(), Counter()
        seen, pages = set(PROJECTILES), []
        self.boss_projectile = None
        self.visible_hits = {}
        for line in self.lines:
            event = line.split(' ', 1)[0]
            if event not in ('BEGIN', 'CHECK', 'OPENING', 'CARDS', 'DRAFT', 'ENTER', 'ENDLESS', 'ROUTE_HIT', 'END'):
                continue
            row = fields(line)
            self.require(room >= 0 and (pending is None or event == 'ENTER'), f'out of sequence: {line}')
            if event == 'BEGIN':
                self.require(room == 0, 'duplicate start')
                room = 1
            elif event == 'CHECK':
                self.require(int(row['zone']) == room == checked+1, f'unexpected room: {line}')
                checked = room
            elif event == 'OPENING':
                self.require(room == checked == 1 and not owned, 'opening out of sequence')
                owned[self.opening] = 1
            elif event == 'CARDS':
                self.require(room == checked == 2 and row['tickets'] == '1', 'unexpected page or spent ticket')
                pages.append(row['page'])
            elif event == 'DRAFT':
                cards = list(map(int, row['available'].split('/')))
                choice = int(row['selected'])
                personal = room == 2 and 'PixelCommon' not in self.options
                self.require(owned and int(row['after']) == checked == room != 15 and
                             int(row['preferred']) == preferred and int(row['special']) == int(personal)
                             and len(cards) == len(set(cards)) == 3 and all(
                                 c in range(17 if room == 1 else 21) and c not in SPECIALS
                                 and (c not in owned or c in REPEATABLE) for c in cards),
                             f'invalid draft: {line}')
                # Tab on the personal page is deliberately ignored. These
                # Pilot runs never spend a ticket on an ordinary card page.
                if room == 2:
                    expected = ['personal', 'common'] + (['personal'] if personal else [])
                    self.require(pages == expected, 'specialization page did not preserve the redraw')
                expected = draft_page(self.seed, room, owned, seen, self.boss_offer)
                self.require(cards == expected, f'expected natural offer {expected} after room {room}, got {cards}')
                if room == 5 and self.boss_offer and len(set(owned).intersection(PROJECTILES)) == 1:
                    projectile, = [c for c in cards if c in PROJECTILES]
                    self.require(projectile not in owned and any(c in FIREPOWER for c in cards)
                                 and any(c in DEFENSE for c in cards), 'first boss offer categories')
                    self.boss_projectile = projectile, choice == projectile
                self.require(choice == SPECIALS[self.tool] if personal else choice in cards,
                             f'choice unavailable: {line}')
                if preferred in ROUTES and room <= 2:
                    self.require(choice == (cards[2] if room == 1 else preferred), 'wrong route choice')
                pending = choice
            elif event == 'ENTER':
                room += 1
                self.require(pending == int(row['perk']) and int(row['zone']) == room and row['rush'] == '0'
                             and int(row['rank']) == owned[pending]+1 and int(row['endless']) == max(0, room-15),
                             f'entry differs from draft: {line}')
                owned[pending] += 1
                pending = None
            elif event == 'ENDLESS':
                self.require(room == checked == 15 and int(row['perks']) == len(owned), 'endless inventory')
                room = 16
            elif event == 'ROUTE_HIT':
                card = int(row['card'])
                # A hit may land on the first simulation tick after ENTER,
                # before the Pilot emits the next CHECK. Use the entered room.
                self.require(card in ROUTES and card in owned and card not in self.visible_hits
                             and int(row['room']) == room and 0 <= float(row['age']) < math.inf
                             and int(row['effect']) > 0 and int(row['who']) > 0 and 0 < float(row['amount']) < math.inf
                             and row['onscreen'] in ('0', '1'), f'unattributed route contact: {line}')
                contacts[card] += 1
                if row['onscreen'] == '1':
                    self.visible_hits[card] = row
            else:
                self.require(int(row['zone']) == room and checked in (room, room-1)
                             and len(owned) == int(self.stats['owned']) <= 19, 'final inventory or room count')
                room = -1
        total = 0
        for card, name in ROUTES.items():
            hits, damage = int(self.routes[name+'_hits']), float(self.routes[name+'_damage'])
            self.require(0 <= contacts[card] <= hits and 0 <= damage < math.inf
                         and bool(contacts[card]) == bool(hits) == bool(damage),
                         f'inconsistent {name} contacts, hits or damage')
            total += damage
        # ROUTE_HIT contains nominal damage. ROUTES credits remaining HP only.
        self.require(total <= float(self.end['total'])+.521, 'perk damage exceeds rounded total')

    @property
    def resolution(self):
        return f'{self.size[0]} × {self.size[1]}'


def verify_reload(run):
    hip = run.one('HIP')
    def action(key):
        return run.one('ACTION '+key)
    hold, pause, resume = map(action, ('14_air_fill', '15_pause', '16_resume'))
    run.require(hip['base'] == hip['held'] and float(hip['base']) > 0, 'hip FOV changed')
    refill = action('11_refill')
    run.require(all(a['tool'] == '1' for a in run.all('ACTION')) and
                refill['remain'] == action('12_locked')['remain'] == '1' and
                float(refill['span']) == 1.08, 'weapon lock or manual reload')
    # Compare the complete hero position, not just the last repeated Y/Z fields (camera).
    positions = [run.line(f'ACTION {key}').split('hero=')[1].split(' cam=')[0]
                 for key in ('14_air_fill', '15_pause')]
    run.require(hold['paused'] == pause['paused'] == '1' and positions[0] == positions[1]
                and hold['pct'] == pause['pct'] and resume['paused'] == '0'
                and 0 < float(hold['pct']) < float(resume['pct']), 'airborne pause or resume')
    empty, auto, ready = map(action, ('18_empty', '19_auto', '20_ready'))
    run.require(empty['remain'] == auto['remain'] == '0' and float(empty['span']) in (0, 1.08)
                and float(auto['span']) == 1.08 and ready['remain'] == ready['filled'] == '2'
                and ready['cancel'] == '0' and run.reloads == {'filled': '2', 'cancelled': '0'}, 'auto reload')
    return (f'双曜锁定，R 只换弹。按右键前后视野均为 {float(hip["base"]):g}°。'
            f'空中暂停时换弹保持在 {float(hold["pct"]):.2%}，恢复后达到 {float(resume["pct"]):.2%}。')


def verify_coin(run):
    flight = [run.one('COIN '+name) for name in ('61_lift', '62_bloom', '63_spin', '64_far')]
    reload = run.one('COIN reload')
    run.require(1 < float(flight[0]['size']) < 4 and float(flight[1]['size']) == 4 and
                abs(float(flight[1]['R']) - float(flight[2]['R'])) >= 45 and
                run.shots == (0, 1, 0) and run.end['H'] == '0/1/0' and
                reload['remain'] == '1' and float(reload['span']) == 1.08 and
                run.reloads == {'filled': '1', 'cancelled': '0'}, 'coin flight, hit or reload')
    if run.all('COIN defeated'):
        defeat = run.one('COIN defeated')
        damage = float(defeat['damage'])
        # The end line rounds aggregate damage to an integer. This pass fires
        # exactly once, so the defeated target accounts for all of it.
        run.require(not run.all('COIN contact') and not run.all('COIN settle') and int(defeat['id']) > 0
                    and int(run.end['score']) > 0 and damage > 0 and abs(damage-float(run.end['total'])) <= .505,
                    'coin defeat or damage total')
        run.frames('65_defeat')
        impact = f'一发击败目标，实扣 {damage:g} 点生命'
    else:
        contact, settle = run.one('COIN contact'), run.one('COIN settle')
        run.require(float(contact['hp']) > 0 and 95 <= float(settle['slide']) <= 115,
                    'surviving coin target or displacement')
        run.frames('65_contact 66_push 67_settle')
        impact = f'命中后目标存活，被击退 {settle["slide"]} 厘米'
    return f'金币旋转、放大。{impact}。剩一枚金币时按 R，完成一次换弹。'


def verify_vortex(run):
    jet, held = run.one('VORTEX'), run.one('VORTEX_HOLD')
    run.require(all(jet[k] == held[k] for k in ('id', 'center', 'Y', 'Z')) and
                0 < float(jet['travel']) <= 1100.1 and float(jet['radius']) > 0 and float(held['refill']) > 0 and
                run.reloads['filled'] == '1' and run.reloads['cancelled'] == '0',
                'stationary water or Tide reload')
    return (f'水龙卷飞行 {float(jet["travel"])/100:.2f} 米。换弹期间，风眼编号与停驻位置均未改变。'
            f'命中 {run.stats["ticks"]} 次。')


SHORT = (
    (0, 'Look', 'LOOK', '超宽屏', '04_pause 06_locked_two 07_locked_three'),
    (1, 'Reload', 'RELOAD', '腰射与暂停', '11_refill 12_locked 14_air_fill 15_pause 16_resume 18_empty 19_auto 20_ready'),
    (2, 'Fail', 'RETRY', '失败重开', '91_loss'),
    (3, 'Shelf', 'SHELF', '大厅试用', '16_restore 32_tide_used 34_tide_confirm 46_play'),
    (7, 'Coin', 'COIN', '双曜', '61_lift 62_bloom 63_spin 64_far 68_reload 69_ready'),
    (8, 'Vortex', 'VORTEX', '潮汐', '01_flight 03_stationary 04_reload 05_spin 07_full'),
)


def verify_play(stage, first):
    runs = []
    for offset, mode, outcome, title, frames in SHORT:
        run = Run(stage, 'PackPlay', first+offset, mode, outcome)
        run.frames(frames)
        if mode == 'Look':
            run.require(run.size == (2560, 1080) and run.stats['tool'] == '0', 'wide view or weapon lock')
            note = f'暂停、恢复后尝试换武器，结算仍为赤隼。受击 {run.end["hitsTaken"]} 次。'
        elif mode == 'Reload':
            note = verify_reload(run)
        elif mode == 'Fail':
            begins = run.all('BEGIN')
            run.require(len(begins) == 2 and begins[0] == begins[1] and begins[0]['seed'] == str(run.seed)
                        and float(run.one('STATE=5')['hp']) == 0 and float(run.end['hp']) > 0, 'same-seed retry')
            note = '生命耗尽后重开，局号和武器未变。'
        elif mode == 'Shelf':
            for key, tool, remain in [('16_restore', 1, 1), ('32_tide_used', 2, 3),
                                      ('34_tide_confirm', 2, 6), ('46_play', 1, 2)]:
                point = run.one('SHELF '+key)
                run.require((int(point['tool']), int(point['remain'])) == (tool, remain), key)
            run.require(float(point['reload']) == 0, 'lobby reload carried into campaign')
            note = '试用时潮汐从 3 发补至 6 发。选双曜开局时两枚金币齐全，换弹计时归零。'
        elif mode == 'Coin':
            note = verify_coin(run)
        else:
            note = verify_vortex(run)
        run.title, run.note = title, note
        runs.append(run)
    return runs


def verify_direct(stage, first):
    runs = []
    choices = [(tool, opening) for tool in range(len(WEAPONS)) for opening in OPENING_EFFECT]
    for i, (tool, opening) in enumerate(choices):
        run = Run(stage, 'Direct', first+i, 'Direct', 'DIRECT')
        run.locked(tool, opening)
        run.require(run.options['PixelOpening'] == str(opening) and run.end['zone'] == '1' and
                    not run.all('ENTER') and all(int(run.effects[key]) == 0
                                                for key in EFFECTS if key != OPENING_EFFECT[opening]),
                    'mixed direct effects')
        run.frames('20_wave 30_opening 38_applied 39_launch 40_shot 41_arc 46_land 47_burst 48_sustain')
        runs.append(run)
    check(len({r.seed for r in runs}) == 1, 'Direct: mixed seed')
    return runs


def read_rows(path, expected):
    with path.open(encoding='utf-8-sig', newline='') as stream:
        reader = csv.DictReader(stream, strict=True)
        rows = list(reader)
    check(len(rows) == expected and len(reader.fieldnames) == len(set(reader.fieldnames)) and
          all(None not in row and None not in row.values() for row in rows), f'Malformed or incomplete {path}')
    return rows


def verify_special(stage, first):
    runs = []
    for i, row in enumerate(read_rows(WORK / f'PerkResults{first}.csv', 2*len(SPECIALS))):
        tool = i % len(SPECIALS)
        personal = i < len(SPECIALS)
        run = Run(stage, 'Perk', first+i, 'Perk', 'WON LOST')
        run.locked(tool, OPENINGS[tool])
        run.require(('PixelCommon' not in run.options) == personal and
                    [p['page'] for p in run.all('CARDS') if p['tickets'] == '1'][:2] == ['personal', 'common'],
                    'specialization menu, return or ticket')
        spec, effects, stats = run.one('SPECIAL'), run.effects, run.stats
        entered = run.all('ENTER')
        cards = [int(p['perk']) for p in entered]
        specials = [card for card in cards if card in SPECIALS]
        run.require(len(cards) >= 2 and len(cards) == int(run.end['zone'])-1 and stats['endless'] == '0'
                    and all(p['rush'] == '0' and int(p['zone']) == j for j, p in enumerate(entered, 2)),
                    'expected a continuous campaign without challenges')
        if run.outcome == 'WON':
            run.require(len(cards) == 14 and stats['bosses'] == '3' and run.one('STATE=6')['zone'] == '15',
                        'incomplete campaign victory')
        else:
            run.require(float(run.one('STATE=5')['hp']) == 0, 'missing defeat')
        counts = int(effects['pierce']), int(effects['bounce']), int(stats['storms'])
        damage = float(effects['pierceDamage']), float(effects['bounceDamage']), float(stats['extended'])
        run.count, run.bonus = counts[tool], damage[tool]
        run.require(0 <= run.count <= run.shots[tool] and 0 <= run.bonus < math.inf
                    and (run.count or not run.bonus) and damage[2] <= float(stats['water'])
                    and all(counts[j] == damage[j] == 0 for j in range(3) if j != tool),
                    'invalid bonus attribution')
        run.first_card, run.first_seconds = cards[0], spec['first']
        if personal:
            run.require(int(spec['perk']) == cards[1] == SPECIALS[tool] and specials == [SPECIALS[tool]],
                        'wrong specialization')
        else:
            control = runs[tool]
            run.require(spec['perk'] == '-1' and not specials and run.count == run.bonus == 0 and
                        (run.seed, run.first_card, run.first_seconds, run.opening, run.size) ==
                        (control.seed, control.first_card, control.first_seconds, control.opening, control.size),
                        'unmatched control')
        expected = dict(set=run.number, seed=run.seed, device=tool, run='personal' if personal else 'common',
                        cards='/'.join(map(str, cards)), outcome=run.outcome, zone=run.end['zone'],
                        first=run.first_seconds, seconds=run.end['play'], health=run.end['hp'],
                        score=run.end['score'], hurt=run.end['hitsTaken'], opening=run.opening, effects=run.count,
                        casts=run.shots[tool], secondary=effects['extra'], secondaryDamage=effects['extraDamage'],
                        filled=run.reloads['filled'], cancelled=run.reloads['cancelled'])
        expected.update({k: effects[k] for k in (*EFFECTS, 'guided', 'pierce', 'bounce')})
        expected.update({k: stats[k] for k in 'bosses owned vortex ticks water storms extended slow arc burst blocks'.split()})
        # New effects can add counters to DIRECT / CAMPAIGN and the paired CSV
        # without changing the opening or specialization identifiers.
        for source in (effects, stats, run.routes):
            for key in (row.keys() & source.keys()) - expected.keys():
                observed = float(source[key])
                run.require(0 <= observed < math.inf and observed == float(row[key]),
                            f'PerkResults CSV {key} differs from log')
        for key, value in expected.items():
            run.require(row[key] == str(value), f'PerkResults CSV {key} differs from log')
        run.require(math.isclose(float(row['bonus']), run.bonus, abs_tol=.001), 'PerkResults CSV bonus')
        if run.photos:
            run.frames('30_opening 31_offer 35_personal 36_back')
            if personal and len(cards) > 2:
                run.frames('37_owned')
            if run.count:
                run.frames('71_bonus')
        runs.append(run)
    check(len({r.seed for r in runs}) == 1, 'PerkResults: inconsistent seed')
    return runs


def verify_routes(stage, first):
    check(has_routes(stage), f'{stage.name}: no route telemetry in Pilot snapshot')
    results = read_rows(WORK / f'RouteResults{first}.csv', len(ROUTES))
    records = {int(row['card']): row for row in results}
    check(records.keys() == ROUTES.keys(), 'RouteResults: missing or repeated cards')
    runs = []
    for i, (card, name) in enumerate(ROUTES.items()):
        run = Run(stage, 'Route', first+i, 'Perk', 'ROUTE')
        tool = SPECIALS.index(int(run.options['PixelPerk']))
        run.locked(tool, 6)
        run.require(run.photos and run.seed == ROUTE_SEEDS[card] and run.options['PixelRoute'] == str(card)
                    and run.options['PixelOpening'] == '6' and 'PixelCommon' in run.options
                    and run.options['fps'] == '60' and 'deterministic' in run.options
                    and run.one('SPECIAL')['perk'] == '-1' and run.stats['endless'] == '0'
                    and 3 <= int(run.end['zone']) <= 7, 'expected a common-card route capture')
        draft = run.one('DRAFT after=2')
        run.require(int(draft['selected']) == card and card in run.visible_hits,
                    f'no visible contact with selected card {card}')
        run.card, run.offered = card, draft['available']
        run.contact = run.visible_hits[card]
        run.hits, run.damage = run.routes[name+'_hits'], run.routes[name+'_damage']
        frames = sorted(p.stem for p in run.folder.glob(f'fx_route{card}_*.png'))
        valid = {f'fx_route{card}_{n:02d}' for n in (0, 2, 5, 8, 12, 17)}
        run.require(len(frames) >= 3 and set(frames) <= valid, f'incomplete or unexpected frames for {card}')
        run.frames(' '.join([f'offer_{card}', *frames]))
        run.frame_count = len(frames)
        expected = dict(run=run.number, card=card, seed=run.seed, weapon=tool, offered=run.offered,
                        room=run.contact['room'], at=run.contact['age'], who=run.contact['who'],
                        hits=run.hits, damage=run.damage, frames=run.frame_count)
        row = records[card]
        for key, value in expected.items():
            run.require(row[key] == str(value), f'RouteResults CSV {key} differs from log or frames')
        run.require(row['hash'].lower() == digest(WORK / run.name), 'RouteResults CSV log hash')
        runs.append(run)
    check(len({(r.tool, r.size) for r in runs}) == 1, 'RouteResults: mixed weapons or resolutions')
    return runs


def verify_campaign(stage, number):
    run = Run(stage, 'Campaign', number, 'Perk', 'WON ENDLESS')
    tool = SPECIALS.index(int(run.options['PixelPerk']))
    run.locked(tool, int(run.options.get('PixelOpening', OPENINGS[tool])))
    run.wave = int(run.options['PixelEndless'])
    run.require(0 <= run.wave <= 50 and 'PixelCommon' not in run.options, 'unexpected campaign options')
    run.victory = run.one('STATE=6')
    run.require(run.victory['zone'] == '15' and run.victory['bosses'] == '3' and
                run.victory['endless'] == '0' and float(run.victory['hp']) >= 0 and not run.all('STATE=5'),
                'missing 15-room victory')
    for field, total in (('filled', run.reloads['filled']), ('hurt', run.end['hitsTaken']),
                         ('taken', run.pressure['lost'])):
        value = float(run.victory[field])
        run.require(0 <= value <= float(total) and (run.wave or value == float(total)),
                    f'campaign {field} disagrees with final totals')
    checks, entries = run.all('CHECK'), run.all('ENTER')
    cards = [int(row['perk']) for row in entries]
    run.require(len(checks) == 15 + run.wave and
                [int(row['zone']) for row in entries] == list(range(2, 16)) + list(range(17, 16+run.wave))
                and cards[1] == SPECIALS[tool] and [c for c in cards if c in SPECIALS] == [SPECIALS[tool]]
                and all(row['rush'] == '0' for row in entries),
                'room starts, specialization or endless drafts')
    for i, row in enumerate(checks, 1):
        run.require(int(row['zone']) == i and int(row['endless']) == max(0, i-15), f'room {i}')
    run.waves = checks[15:]
    run.require(int(run.end['zone']) == len(checks) and run.stats['bosses'] == '3'
                and int(run.stats['endless']) == run.wave, 'final campaign totals')
    if run.wave:
        start, end = run.one('ENDLESS'), run.one('ENDLESS_EXIT')
        owned = len({run.opening, *cards[:14]})
        max_health = 120 + 35 * cards[:14].count(3)
        run.require(run.outcome == 'ENDLESS' and start['wave'] == '1' and start['score'] == run.victory['score']
                    and int(start['perks']) == owned and float(start['hp']) == max_health >= float(run.victory['hp'])
                    and int(start['ammo']) == (18, 2, 6)[tool], 'endless handoff')
        run.require(int(end['wave']) == run.wave and end['boss'] == '3' and end['tool'] == str(tool)
                    and end['owned'] == run.stats['owned'] and end['score'] == run.end['score']
                    and end['hp'] == run.end['hp'], 'pause and return to lobby')
        for n, wave in enumerate(run.waves):
            prior = checks[14+n]
            run.require(int(wave['mobs']) == min(10+n, 16)
                        and all(float(wave[k]) > float(prior[k]) for k in ('health', 'attack')),
                        f'endless wave {n+1} scaling')
    else:
        run.require(run.outcome == 'WON' and not run.all('ENDLESS') and run.victory['score'] == run.end['score'],
                    'expected a campaign ending')
    if run.photos:
        run.frames('30_opening 35_personal 85_late_pause 90_victory')
        if run.wave:
            run.frames('93_endless 95_endless_pause')
        if run.wave >= 2:
            run.frames('94_endless_draft')
    run.require(int(run.perf['measured']) > 0 and float(run.perf['p99FPS']) > 0, 'missing frame statistics')
    return run


def verify_campaigns(stage, numbers):
    runs = [verify_campaign(stage, n) for n in numbers]
    check({r.tool for r in runs} == {0, 1, 2}, 'Campaign: need one victory with each weapon')
    check(max(r.wave for r in runs) >= 9, 'Campaign: at least one victory must continue to endless wave 9')
    return runs


def verify_audio(stage, number):
    if __package__:
        from .AudioMeter import listen_plan
    else:
        from AudioMeter import listen_plan
    run = Run(stage, 'Audio', number, 'Audio', 'AUDIO')
    log = WORK / run.name
    cues, _, extended = listen_plan(read(log), read(stage / 'SourceRun/ShiftPilot.cpp'))
    marks = run.all('LISTEN')
    run.require('PixelAudioTrace' in run.options and [int(x['step']) for x in marks] == list(range(len(cues)+1)),
                'audio sequence')
    # LISTEN records the state before each input. Check the following step.
    muted, restored = marks[cues.index('restored')], marks[cues.index('live')]
    run.require(muted['muted'] == '1' and muted['music'] == '0' and restored['muted'] == '0'
                and restored['music'] == '1' and run.stats['vortex'] == '1', 'mute, restore or live sound')
    run.meter = read_rows(WORK / f'Audio{number}.csv', len(cues))
    if extended or 'log_sha256' in run.meter[0]:
        expected = digest(log)
        run.require(all(row.get('log_sha256') == expected for row in run.meter),
                    'session levels do not match this audio log')
    for i, (name, sample) in enumerate(zip(cues, run.meter)):
        peak, db = float(sample['peak']), float(sample['dBFS'])
        run.require(sample['cue'] == name and int(sample['step']) == i and int(sample['samples']) > 5,
                    f'missing audio samples for {name}')
        run.require(0 <= peak < .001 if name in ('silence', 'muted') else .002 < peak < 1, f'{name}: peak {peak}')
        run.require(math.isfinite(db) and -160 <= db <= 0 and
                    (peak < .001 or abs(db - 20*math.log10(peak)) < .01), f'{name}: invalid dBFS')
    return run


def verify_preview(stage, first):
    # Keep rendering, mixing and editing in preview.py. Reconstruct only the
    # cut list from the archived raw takes and compare with its published JSON.
    if __package__:
        from . import preview
    else:
        import preview
    folder = stage / 'Staged/Windows/TPSGunsDemo/Saved/PixelShift'
    takes = {}
    for i, mode in enumerate(preview.NAMES):
        perk = mode.startswith('Perk')
        expected = 'ENDLESS' if mode == 'Perk10' else 'WON LOST' if perk else 'SHELF' if mode == 'Shelf' else 'ART'
        run = Run(stage, 'Film', first+i, 'Perk' if perk else mode, expected)
        run.require('PixelFilm' in run.options and int(run.options['fps']) == preview.FPS and
                    (not perk or run.options['PixelPerk'] == mode[4:]), 'wrong film take')
        takes[mode] = preview.inspect(first+i, folder, mode)
        frames, spans, cues = takes[mode]
        run.require(len(frames) >= 60 and len(frames) == int(run.one('FILM')['frames']),
                    'missing film frames')
        if perk:
            tool = SPECIALS.index(int(mode[4:]))
            run.locked(tool, OPENINGS[tool])
            sections = {'Opening', 'Choice', 'Personal'}
            if mode == 'Perk10':
                sections.update(('Platform', 'Machine', 'Final', 'Win', 'Endless'))
                run.require(run.options['PixelEndless'] == run.stats['endless'] == '2', 'wrong endless take')
            cue = ('Staple', 'Launch', 'Gather')[tool]
            run.require(sections <= spans.keys() and any(event[1] == cue for event in cues),
                        f'incomplete {mode} sections or missing {cue}')
        elif mode.startswith('Art'):
            events = {row['event'] for row in run.all('ART '+mode)}
            run.require('cast' in events and ('open' in events if mode == 'ArtBox'
                        else 'filled' in events and events.intersection({'hit', 'core'})), f'incomplete {mode} events')
    edits = []
    frames = 0
    for mode, section, offset, length in preview.CUTS:
        _, spans, cues = takes[mode]
        base, stop = spans[section]
        start = base + offset
        end = stop if length is None else start+length
        check(base <= start < end <= stop, f'Preview: invalid {mode}/{section}')
        names = [name for frame, name, *_ in cues if start <= frame < end]
        edits.append(dict(run=first+preview.NAMES.index(mode), section=section or mode, start=start, end=end,
                          timeline=frames, events=len(names), sounds=sorted(set(names))))
        frames += end-start
    required = {'Launch', 'Hit', 'Puff', 'Staple', 'Crush', 'Drip', 'Gather', 'Victory'}
    sounds = {name for edit in edits for name in edit['sounds']}
    check(required <= sounds, f'Preview: missing sounds {sorted(required - sounds)}')
    check(edits == json.loads(read(WORK / f'Preview{first}.json')), 'Preview edit list does not match takes')
    check((QA / 'img/preview.mp4').stat().st_size > 0, 'Missing preview video')
    return dict(takes=len(takes), clips=len(edits), frames=frames, seconds=frames/preview.FPS,
                events=sum(e['events'] for e in edits))


def table(headers, rows):
    heads = ''.join(f'<th scope="col">{escape(h)}</th>' for h in headers.split())
    data = ''.join('<tr>' + ''.join(f'<td>{escape(str(c))}</td>' for c in row) + '</tr>' for row in rows)
    return f'<div class="table-wrap"><table><thead><tr>{heads}</tr></thead><tbody>{data}</tbody></table></div>'


def slide_report(runs):
    rows, comparisons = [], []
    for run in runs:
        moved = [s for s in run.slides if float(s['distance']) > 10]
        if not moved:
            continue
        rows.append((run.number, len(run.slides), len(moved), '有' if run.photos else '无'))
        largest = max(run.slides, key=lambda s: abs(float(s['distance'])-float(s['expected'])))
        for title, sample in (('首次超过 10 厘米', moved[0]), ('实测与预估相差最多', largest)):
            comparisons.append((run.number, title, sample['room'], ENEMIES[int(sample['kind'])],
                                sample['id'], sample['hp'], sample['distance'], sample['expected']))
    if not rows:
        return ''
    return ('<h3>双曜击退存活目标</h3><p>只统计跟踪到移动结束的目标。同一目标可能多次受力。'
            '有截图的组另核对推开和停下的文件，两张图可能记录不同目标。</p>'
            + table('组号 位移记录 超过10厘米 截图', rows)
            + '<p>距离从开始跟踪算到移动结束。预估只包含开始跟踪时剩余的推力，障碍物和后续命中都可能影响实测距离。'
              '日志无法单独确定差异的原因。</p>'
            + table('组号 样本 关卡 目标 编号 剩余生命 实测厘米 预估厘米', comparisons))


def player_review(stage):
    path = stage / 'PlayerReview.csv'
    if not path.is_file():
        return ('<p class="note warn">本次归档未附独立玩家对出手、普通命中、重击、击败和连锁的逐项记录。'
                '离屏脚本结果不计入实玩或看图评价。本页未做实听验收。</p>')
    names = ('出手', '普通命中', '重击', '击败', '连锁')
    aliases = {'首击': '出手', '出手与首击': '出手', '普通': '普通命中'}
    entries = {aliases.get(row['event'], row['event']): row for row in read_rows(path, len(names))}
    check(set(entries) == set(names), f'{path}: expected events {names}')
    records, weakest = [], []
    for name in names:
        row = entries[name]
        label = '出手与首击' if row['event'] in ('首击', '出手与首击') else name
        mode, note = row['mode'], row['observation'].strip()
        check(mode in ('实玩', '看图') and note, f'{path}: expected 实玩 or 看图 with observation for {name}')
        check(row.get('weakest', '') in ('', '0', '1'), f'{path}: weakest must be 0, 1 or empty for {name}')
        if row.get('weakest') == '1':
            weakest.append(label)
        records.append((label, mode, note, row.get('retest') or '未记录'))
    summary = '最弱环节为' + '、'.join(weakest) if weakest else '本轮未注明最弱环节'
    return (f'<p>{summary}。实玩与看图按原记录分别标注。看图只覆盖可见反馈，本页未做实听验收。</p>'
            + table('环节 证据 玩家观察 复测', records))


def cook_note(label, package):
    note = (f'{escape(label)} 完整烘焙了 {package["packages"]:,} 个资源包，增量跳过 0 个。'
            f'烘焙日志有 {package["warnings"]} 条警告。')
    if package['gamepad'] == 2:
        note += '手柄扬声器与振动输出均回退到默认音频端点。'
    return note


def boss_offer_report(runs):
    rows = []
    for run in runs:
        if run.boss_projectile:
            card, taken = run.boss_projectile
            rows.append((run.number, WEAPONS[run.tool], CARDS[run.opening], CARDS[card], '选取' if taken else '跳过'))
    if not rows:
        return ''
    return ('<h3>第五关首领后的选牌</h3>'
            '<p>只持有一种弹道强化时，首屏提供另一种弹道、一张火力牌和一张生存牌。玩家可以跳过弹道。'
            '下表按局号和已选强化复算独立包里的选项，再用进关日志确认选择。每组都保留了首波强化。</p>'
            + table('组号 武器 首波强化 第五关后提供的弹道 选择', rows)
            + '<p>上述离屏脚本没有在第五关后重抽。重抽规则由 UE 自动化 <code>Perks.FirstBossDraft</code> 验证。'
              '每次重抽消耗一张券，回到普通牌池并排除上一页的三张牌。若此前还没选过专属，重抽后仍可选当前武器的专属。</p>')


def reproduction(args, data):
    play, direct, special = data['play'], data['direct'], data['special']
    def archive_path(stage):
        label = stage.relative_to(WORK) if stage.is_relative_to(WORK) else stage
        return "'" + label.as_posix().replace("'", "''") + "'"

    win = args.stage / 'Staged/Windows'
    win = win.relative_to(ROOT) if win.is_relative_to(ROOT) else win
    lines = [
        f"$N = {args.first}",
        "$Win = '" + win.as_posix().replace("'", "''") + "'",
        "$Tools = '.\\Tools\\PixelShift'",
    ]
    for run, (_, mode, *_rest) in zip(play, SHORT):
        lines.append(f'& "$Tools\\CheckPlay.ps1" -WindowsRoot $Win -Step {mode} -Start $N -Seed {run.seed}')
    for mode, offset, runs in (('Direct', 10, direct), ('Special', 20, special)):
        flags = ' -NoPhotos' if not runs[0].photos else ''
        lines.append(f'& "$Tools\\Check{mode}.ps1" -WindowsRoot $Win -Start ($N+{offset}) '
                     f'-Seed {runs[0].seed} -Height {runs[0].size[1]}{flags}')
    for run in data['campaign']:
        flags = ' -Film' if 'PixelFilm' in run.options else '' if run.photos else ' -NoPhotos'
        lines.append(f'& "$Tools\\CheckCampaign.ps1" -WindowsRoot $Win -Set ($N{run.number-args.first:+d}) '
                     f'-Seed {run.seed} -Weapon {SPECIALS[run.tool]} -Opening {run.opening} -Endless {run.wave} '
                     f'-Height {run.size[1]} -Fps {int(run.options["fps"])}{flags}')
    if data.get('routes'):
        run = data['routes'][0]
        lines.append(f'& "$Tools\\CheckRoutes.ps1" -WindowsRoot $Win -Start ($N+60) '
                     f'-Weapon {SPECIALS[run.tool]} -Height {run.size[1]}')
    lines.append('& "$Tools\\CheckAudio.ps1" -WindowsRoot $Win -Number ($N+75)')
    flags = ''
    if args.shipping:
        flags += ' --shipping ' + archive_path(args.shipping)
    if args.campaign:
        flags += ' --campaign ' + ' '.join(f'($N{n-args.first:+d})' for n in args.campaign)
    if args.preview:
        flags += f' --preview {args.preview}'
    lines.append(f'python -X utf8 -B Tools/PixelShift/release_report.py {archive_path(args.stage)} --first $N{flags} --audit-only')
    return escape('\n'.join(lines))


def report(args, data):
    auto, samples = data['auto'], data['samples']['tables']
    play, direct, special = data['play'], data['direct'], data['special']
    runs, audio = data['campaign'], data['audio']
    routes = data.get('routes', [])
    measured = [*play, *direct, *special, *runs, *routes, audio]
    longest = max(runs, key=lambda r: r.wave)
    total = sum(row[4] for row in samples)
    suites = Counter(name.split('.')[0] for name in auto['pixel'])
    edge = ''
    if auto['edge']:
        pairs, shots, hits = auto['edge']
        edge = (f'<p>另核对 <code>VortexEdge.csv</code> 的 {2*pairs:,} 行。同局号、同首卡的 {pairs} 对模拟中，'
                f'允许水龙卷边缘触及时开火，有 {shots} 对更早发射，{hits} 对更早命中。'
                '部分对照与主表重复，这组实验单独计数。</p>')
    perks = ''
    if data['samples']['perks']:
        perks = ('<h3>四种强化的模拟对照</h3><p><code>PerkRoutes.csv</code> 另有 720 行。'
                 '48 个局号各用三把武器，组成 144 组。每组的基准路线已计入主表，另外四条路线在目标强化自然出现时优先选择。'
                 '按局号复算每组的首次发牌与目标强化出现的关卡。最后一列只统计该强化至少一次命中并实际扣血的局数。</p>'
                 + table('优先强化 模拟局数 获得局数 造成伤害的局数', data['samples']['perks']))
    if data['samples']['matched']:
        previous, _ = PRESENTATION[args.stage.name]
        perks += (f'<p>{args.stage.name} 与 {previous} 的七张模拟表共 {data["samples"]["matched"]:,} 行，'
                  '逐文件比对的 SHA-256 均相同。画面变化需另看实机记录。</p>')
    route_log = ''
    if routes:
        captures = [(r.number, CARDS[r.card], r.seed, r.offered, r.contact['room'], r.contact['age'],
                     r.hits, r.damage, r.frame_count) for r in routes]
        route_log = (f'<h3>四种强化的独立包验证</h3><p>使用{WEAPONS[routes[0].tool]}和大号弹，第一关后选第三张，'
                     '第二关后从三张通用强化中选中目标。可选栏按顺序列出三张牌的编号。'
                     '21 种强化中，每局只能选当前武器的专属，最多持有 19 种。</p>'
                     '<p>关卡和秒数取自首次在屏内命中的事件。命中次数和实扣取自该强化在整段测试中的累计值，'
                     '包含先前的屏外命中。逐项核对选牌图、关键帧文件、记录表和日志哈希，未评定画面质量。</p>'
                     + table('组号 强化 局号 可选 首次屏内命中关卡 关内秒数 命中次数 实扣 截图帧数', captures))
    assets = ''
    if 'assets' in data:
        counts = data['assets']
        labels = '、'.join(map(escape, counts['stages']))
        assets = (f'<p>工程中核对了 {counts["meshes"]} 个模型、{counts["sounds"]} 个声音、'
                  f'{counts["materials"]} 个材质和 <code>DA_07</code> 的资源引用。'
                  f'特效与声音导入日志来自 {escape(counts["imports"])}。在 {labels} 的 IoStore 目录索引中逐项查到对应资源路径。'
                  '路径核对不代表已逐项检查画面或试听。</p>')
        origin = cook_note(counts['imports'], counts['cook'])
        if counts['pairs']:
            origin += (f'验证版 {escape(args.stage.name)} 复用这次烘焙。两版的 {counts["pairs"]} 对 '
                       '<code>.utoc</code> 与 <code>.ucas</code> 文件哈希一致。'
                       '重新暂存的 <code>.pak</code> 分别按各自清单核验。')
        assets += f'<p>{origin}</p>'
        if counts['player']:
            assets += f'<p>玩家版另用独立的烘焙目录。{cook_note(data["shipping"]["label"], counts["player"])}</p>'
    builds = ''
    for key, title in [('shipping', '玩家版'), ('build', '验证版')]:
        if key not in data:
            builds += '<article><h3>玩家版 · Shipping</h3><p>本次未提供独立的玩家版构建清单，无法确认分发文件。</p></article>'
            continue
        build = data[key]
        config = build['config']
        builds += (f'<article><h3>{title} · {config}</h3><p>{escape(build["label"])} 目录的 '
                   f'{build["files"]} 个暂存文件均与清单一致。内层程序 <code>{CONFIGS[config]}</code> '
                   f'与工程编译结果一致。</p><p class="muted">SHA-256<br><code>{build["binary"]}</code></p></article>')

    victories = [(f'{r.number} · {WEAPONS[r.tool]}', r.seed, CARDS[r.opening], r.victory['time'],
                  r.victory['hp'], r.victory['filled'], r.victory['hurt'], r.victory['taken'],
                  f'{int(r.victory["score"]):,}', r.wave or '未继续') for r in runs]
    scaling = [(w['endless'], w['mobs'], w['health'], w['attack']) for w in longest.waves]
    opening = [(f'{r.number} · {WEAPONS[r.tool]}', CARDS[r.opening], *(r.effects[k] for k in EFFECTS))
               for r in direct]
    paired = [(f'{r.number} · {WEAPONS[r.tool]}', CARDS[r.opening],
               CARDS[SPECIALS[r.tool]] if i < len(SPECIALS) else '通用', r.count, f'{r.bonus:.1f}',
               '通关' if r.outcome == 'WON' else f'败于第 {r.end["zone"]} 关') for i, r in enumerate(special)]
    timings = [(r.number, r.resolution, '录像' if 'PixelFilm' in r.options else '有' if r.photos else '无',
                f'{int(r.perf["measured"]):,}', r.perf['meanFPS'], f'{1000/float(r.perf["p99FPS"]):.2f}',
                r.perf['worstMS'], r.perf['hitches']) for r in runs]
    meter = [(s['cue'], s['samples'], s['peak'], s['dBFS']) for s in audio.meter]
    preview = ''
    if 'preview' in data:
        edit = data['preview']
        preview = (f'<p><a href="../index.html#preview">首页实机剪辑</a>从 {edit["takes"]} 组素材取出 '
                   f'{edit["clips"]} 段，共 {edit["frames"]:,} 帧，时长 {edit["seconds"]:.2f} 秒。'
                   f'剪辑表与原始日志对应，共 {edit["events"]} 次音效事件。视频另行混音。</p>')
    return f'''<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Windows 独立包验收 · 夜班退货</title><link rel="stylesheet" href="../site.css">
<style>pre{{overflow-wrap:anywhere}}
table{{font-variant-numeric:tabular-nums}}@media(max-width:760px){{.tests{{columns:1}}}}</style></head>
<body><main><nav><a href="../index.html">PIXEL SHIFT</a><a href="index.html">实机验收</a><a href="play.html">试玩指南</a></nav>
<header><p class="eyebrow">05　/　Win64　·　UE 5.9　·　{escape(args.stage.name)}</p>
<h1>Windows 独立包验收</h1>
<p class="lead">三把武器各自打完 15 关和三场首领战。其中第 {longest.number} 组使用{WEAPONS[longest.tool]}进入无尽第 {longest.wave} 波，随后从暂停页返回大厅。</p></header>
<div class="actions"><a class="button" href="#campaign">战役结算</a><a href="#build">构建</a><a href="#auto">自动化</a><a href="#visual">实机输入</a><a href="#perf">帧时与声音</a><a href="#repeat">复现</a></div>
<p class="note">玩家从 <code>PlayPixelShift.cmd</code> 启动 Shipping。下列 {len(measured)} 组实机检验由 PixelPilot 在 Development 独立包中离屏运行。只检查记录与文件，画面质量和真人操作体验另行评估。</p>
<h2 id="review">独立玩家反馈</h2>
{data['review']}
<h2 id="campaign">主线结算与无尽</h2>
<p>三局都关闭辅助瞄准，开局后武器保持不变。主线数据取自第 15 关结算，未计入无尽战斗。换弹只计完成次数，实扣包含生命与护盾损失。</p>
{table('组号与武器 局号 首卡 战斗秒数 生命 换弹次数 受击次数 实扣 得分 无尽到达波次', victories)}
<p>第 {longest.number} 组继续时保留了局号、武器、强化与分数，生命和弹药补满。脚本打完 {longest.wave-1} 波，在第 {longest.wave} 波进行中退出。表中人数取自每波开场，生命倍率按跑单仔计算。</p>
{table('无尽波次 开场敌人数 生命倍率 攻击倍率', scaling)}
<h2 id="build">构建与清单</h2>
<p>Unreal Engine 5.9.0 Preview 2，版本 <code>{VERSION}</code>。编辑器与已列出的游戏目标均有成功的编译记录。逐文件比对 <code>Source/LyraGame/PixelShift</code> 下的 {len(data["build"]["sources"])} 份源码和构建快照。检查范围限于该模块、构建日志及原始暂存目录，不含启动后生成的存档或最终压缩包。</p>
<div class="grid">{builds}</div>
{assets}
<h2 id="auto">自动化与规则模拟</h2>
<p>UE 报告时间 <code>{escape(auto["date"])}</code>。PixelShift 通过 {len(auto["pixel"])} 项，其中 Direct 组 {auto["direct"]} 项。Lyra.Recoil 通过 {auto["lyra"]} 项。失败、跳过、带警告通过均为 0。累计用时 {auto["duration"]:.2f} 秒。</p>
<details><summary>展开 PixelShift 测试分组</summary>{table('测试分组 通过项数', sorted(suites.items()))}</details>
<p>{len(samples)} 张主表共 {total:,} 行。按局号、策略与开局选择检查配对、首次命中与击败时间、前三关受击及各类敌人造成的伤害。胜负按结算状态、关数和击败首领数核实。部分路线复用对照组，这些通关数不能用来推算玩家胜率。</p>
{table('文件 用途 局号数 策略数 行数 通关 卡位次数', samples)}
{edge}
{perks}
<p><a href="pressure.html">按敌人拆分伤害</a>　<a href="feedback.html">查看命中反馈记录</a>。两页的版本以各自的清单为准。</p>
<h2 id="visual">独立包输入验证</h2>
{table('组号 场景 分辨率 检验结果', [(r.number, r.title, r.resolution, r.note) for r in play])}
<h3>首波三选一</h3>
<p>局号 {direct[0].seed}。每种搭配只测第一关，选择强化后仅对应的计数增加。追踪列记录转向次数，同一发可多次转向。</p>
{table('组号与武器 首卡 分叉侧弹 大号弹 追踪转向', opening)}
<h3>武器专属与通用对照</h3>
<p>局号 {special[0].seed}。每对路线在首波和第一关后选相同强化。第二关后都进入专属页并返回，再分开选择。额外伤害分别统计贯穿后的第二次命中、金币弹跳命中和水龙卷延长期间造成的伤害。零次表示当局未观察到对应效果。</p>
{table('组号与武器 首卡 第二关后 触发次数 额外伤害 结果', paired)}
{boss_offer_report([*special, *runs]) if 'Perks.FirstBossDraft' in auto['pixel'] else ''}
{route_log}
{slide_report([*special, *runs])}
<p class="muted" id="contact">本轮未单独复测首领近身视角。截图检查只核对关键文件与尺寸，具体画面见<a href="index.html">实机验收目录</a>。</p>
{preview}
<h2 id="perf">帧时与声音</h2>
<p>以下为三个战役进程的战斗帧记录，包含继续无尽的时间。固定步长、离屏渲染和截图写盘都会影响结果。不能据此预测玩家版帧率。P99 帧时由日志中的百分位帧率换算，单位为毫秒。</p>
{table('组号 分辨率 截图 帧数 平均FPS P99帧时 最长帧时 超100毫秒', timings)}
<p>全部 {len(measured)} 组共记录 {sum(r.underruns for r in measured)} 次音频缓冲欠载，其中 {sum(r.after_ready for r in measured)} 次出现在角色就绪后。仅凭日志无法判断可听程度。</p>
<p>第 {audio.number} 组读取游戏自身的 Windows 会话电平，共 {len(meter)} 段。静音和空白段峰值低于 0.001，其余各段峰值均在 0.002 与 1 之间。只测量音量，未进行实听验收。</p>
<details><summary>逐段采样与峰值</summary>{table('声音或步骤 采样数 峰值 dBFS', meter)}</details>
<h2 id="repeat">复现与复核</h2>
<p>在完整工程根目录运行。引擎位于 <code>E:\\UE_5.9</code>。使用 <code>Tools/PixelShift/Build.ps1</code> 的 Editor、Test、Validation、Special、Lineup、Dispatch 步骤。Game 和 Package 分别指定 <code>-Configuration Development</code> 与 <code>-Configuration Shipping</code>，保留各自的构建日志、源码快照、暂存文件与 SHA-256 清单。</p>
<p>以下命令按记录还原测试参数。重新采集前把 <code>$N</code> 改成未使用的起始编号。仅复核已有数据时，使用原编号，执行首行及最后一行即可。原始日志和测量表位于 <code>Saved/PixelShift</code>。</p>
<pre><code>{reproduction(args, data)}</code></pre>
<footer><a href="index.html">实机验收</a><a href="#">回到页首 ↑</a><span>夜班退货　/　Win64</span></footer></main></body></html>'''


STEPS = ('auto', 'samples', 'build', 'shipping', 'assets', 'play', 'direct', 'special', 'campaign', 'routes',
         'audio', 'review', 'preview')


def main():
    parser = ArgumentParser(description='Verify Pixel Shift evidence, then update only 05-qa/build.html.')
    parser.add_argument('stage', type=Path, help='Development evidence folder under Saved/PixelShift')
    parser.add_argument('--shipping', type=Path, help='Separate Shipping evidence folder')
    parser.add_argument('--first', type=int, metavar='N', help='CheckPlay start. Direct +10, Special +20, '
                        'Campaign +30/+31/+32, Routes +60..63, Audio +75')
    parser.add_argument('--campaign', '--campaign-ids', type=int, nargs=3, metavar=('ID1', 'ID2', 'ID3'),
                        help='Override three CheckCampaign set numbers. Reach endless wave 9 in at least one.')
    parser.add_argument('--preview', type=int, metavar='ID', help='Also verify preview.py --start ID and its film takes')
    parser.add_argument('--audit-only', action='store_true', help='Verify without writing any page')
    scope = parser.add_mutually_exclusive_group()
    scope.add_argument('--only', nargs='+', choices=STEPS, help='Verify selected steps only, without publishing')
    scope.add_argument('--until', choices=STEPS, help='Verify through this step, without publishing')
    parser.add_argument('--output', type=Path, default=QA / 'build.html', help='Alternate report path for a full audit')
    args = parser.parse_args()
    args.stage = (WORK / args.stage).resolve()
    if args.shipping:
        args.shipping = (WORK / args.shipping).resolve()
    steps = args.only or (STEPS[:STEPS.index(args.until)+1] if args.until else STEPS)
    if (args.only and 'shipping' in steps or args.until == 'shipping') and not args.shipping:
        parser.error('Specify --shipping DIR for the player build')
    if (args.only and 'preview' in steps or args.until == 'preview') and not args.preview:
        parser.error('Specify --preview ID for the first take')
    if (set(steps) & {'play', 'direct', 'special', 'routes', 'audio'} or 'campaign' in steps and not args.campaign
            ) and args.first is None:
        parser.error('Specify --first N for numbered gameplay evidence')
    if args.first is not None and not 1 <= args.first <= 9999:
        parser.error('Invalid --first N')
    first = args.first or 0
    numbers = args.campaign or [first+i for i in (30, 31, 32)]
    if 'campaign' in steps and (len(set(numbers)) != 3 or not all(1 <= n <= 9999 for n in numbers)):
        parser.error('Use three distinct campaign IDs in 1..9999')
    if 'audio' in steps and first+75 > 9999:
        parser.error('Audio ID must be below 10000')
    if 'routes' in steps and first+60 > 9995:
        parser.error('CheckRoutes start must be below 9996')
    if args.preview is not None and not 1 <= args.preview <= 9999:
        parser.error('Invalid --preview ID')
    checks = {
        'auto': lambda: verify_auto(args.stage),
        'samples': lambda: verify_samples(args.stage),
        'build': lambda: verify_build(args.stage, 'Development'),
        'shipping': lambda: verify_build(args.shipping, 'Shipping'),
        'assets': lambda: verify_assets(args.stage, args.shipping, require_stage=not args.only or 'build' in steps),
        'play': lambda: verify_play(args.stage, first),
        'direct': lambda: verify_direct(args.stage, first+10),
        'special': lambda: verify_special(args.stage, first+20),
        'campaign': lambda: verify_campaigns(args.stage, numbers),
        'routes': lambda: verify_routes(args.stage, first+60),
        'audio': lambda: verify_audio(args.stage, first+75),
        'review': lambda: player_review(args.stage),
        'preview': lambda: verify_preview(args.stage, args.preview),
    }
    data = {}
    for step in steps:
        if step == 'preview' and not args.preview or step == 'shipping' and not args.shipping:
            continue
        try:
            if step in ('assets', 'routes') and not args.only and args.until != step and not has_routes(args.stage):
                continue
            result = data[step] = checks[step]()
            if step == 'auto':
                detail = f'PixelShift={len(result["pixel"])} (Direct={result["direct"]}), Lyra.Recoil={result["lyra"]}'
            elif step == 'samples':
                detail = f'{len(result["tables"])} CSVs, {sum(row[4] for row in result["tables"])} rows'
                if result['edge']:
                    detail += f', plus {result["edge"][0]} VortexEdge pairs'
                if result['perks']:
                    detail += ', 720 PerkRoutes rows (144 repeated controls), acquired/hit: ' + ', '.join(
                        f'{name} {acquired}/{triggered}' for name, _, acquired, triggered in result['perks'])
                if result['matched']:
                    detail += f', all 7 CSVs match {PRESENTATION[args.stage.name][0]} by SHA-256 ({result["matched"]} rows)'
            elif step in ('build', 'shipping'):
                detail = f'{result["config"]} {result["files"]} files, SHA-256 {result["binary"]}'
            elif step == 'assets':
                staged = ', '.join(result['stages']) or 'not staged yet (source and import only)'
                detail = (f'{result["meshes"]} meshes, {result["sounds"]} sounds, {result["materials"]} materials, '
                          f'DA_07, imports: {result["imports"]}, IoStore: {staged}')
                if result['pairs']:
                    detail += f', {result["pairs"]} identical .utoc/.ucas pairs'
                if result['player']:
                    detail += f', full Shipping cook: {result["player"]["packages"]} packages'
            elif step == 'routes':
                detail = ', '.join(f'{r.name} {CARDS[r.card]} room {r.contact["room"]}, '
                                   f'{r.hits} hits, {r.damage} damage, {r.frame_count} frames' for r in result)
            elif step == 'preview':
                detail = f'{result["frames"]} frames'
            elif step == 'audio':
                detail = f'{result.name} {len(result.meter)} levels'
            elif step == 'review':
                if '<table>' not in result:
                    print('No PlayerReview.csv for this stage. No independent feedback claimed.')
                    continue
                detail = 'PlayerReview.csv'
            else:
                detail = ', '.join(run.name for run in result)
            print(f'OK {step}: {detail}')
        except (ValueError, OSError, LookupError, TypeError, csv.Error, AssertionError, StopIteration) as exc:
            raise SystemExit(f'Failed {step}: {exc}') from exc
    if 'build' in data and 'shipping' in data:
        if data['build']['binary'] == data['shipping']['binary'] or data['build']['sources'] != data['shipping']['sources']:
            raise SystemExit('Development and Shipping require identical module snapshots and distinct binaries')
    if args.only or args.until or args.audit_only:
        print('Audit only. No page written.')
        return
    html = report(args, data)
    args.output.write_text(html, encoding='utf-8', newline='\n')
    print(f'Wrote {args.output}')


if __name__ == '__main__':
    main()
