"""Build the standalone PixelShift gameplay handbook. Python 3.10+, standard library only."""
from __future__ import annotations

import argparse
import base64
import gzip
import hashlib
import html
import json
import math
from pathlib import Path
import re
import struct
import sys

if __package__:
    from .check_language import check_buff_table
else:
    from check_language import check_buff_table

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DOC = ROOT / 'Docs/PixelShift'
RULES = ROOT / 'Source/LyraGame/PixelShift'
SAVED = ROOT / 'Saved/PixelShift'
TARGET = DOC / 'gameplay.html'
TEMPLATE = HERE / 'GameplayHandbook'
DESIGN = {
    'concept': ('故事与核心体验', '开场对话、首次连接、三种结算与第一波选择'),
    'kit': ('武器与水龙卷', '弹道、弱点、击退、贯穿与截停演示'),
    'reload': ('换弹时间轴', '对照主动换弹和打空后的十种情况'),
    'perks': ('强化表与品质', '31 张强化、等级上限、品质与召唤物权重'),
    'direct-perks': ('组合与阵型', '弹道与流派的九种组合和三种遭遇'),
    'level': ('战役地图与无尽', '切换场地、波次、阵容和武器建议'),
    'enemies': ('敌人与首领', '攻击起手、预警、范围与反击时机'),
    'balance': ('伤害与战斗预算', '连射与续航、逐关生命、计分与空投概率'),
    'presentation': ('画面与声音', '界面操作、双人对话、命中与危险预警'),
    'long-term': ('重玩与复盘', '同一局号重试、换武器与继续无尽'),
    'gm': ('GM 训练靶场', '增删强化、改用武器、放怪、冻结 AI、无限血和 DPS 统计'),
}
# Immutable past evidence is embedded in the handbook so clean checkouts can rebuild it
# even when the local Saved/ directory is absent. Do not import discarded builds.
ARCHIVE = {
    'DirectD/gameplay.html': 'D 版 · 潮汐与角色生存',
    'DirectE/gameplay.html': 'E 版 · 水龙卷刹停与落圈压力',
    **{f'Direct{v}/gameplay.html': f'{v} 版 · {label}' for v, label in zip(
        'FGHIJ', ['武器命中与生存', '武器与开局对照', '水龙卷正面命中', '强化路线', '第五关选牌'])},
    **{f'Direct/round{n}.html': f'规则沿革 {n:02d} · {label}' for n, label in [
        (3, '战役与续局'), (4, '潮汐规则'), (6, '命中效果与测试'), (7, '武器与辅助'),
        (9, '护刃、脚印、落雷与支援机'), (10, '第二种弹道')]},
    'Blind/index.html': '早期实玩 · 水龙卷与贴箱视野',
    'DirectF/play.html': 'F 版实玩 · 双曜与潮汐',
    'DirectG/play.html': 'G 版实玩 · 追踪潮汐与首领',
    'DirectI/play.html': 'I 版实玩 · 火路与距离',
    'DirectJ/play.html': 'J 版实玩 · 双曜与脚印',
    'DirectK/handoff.html': 'K 版 · 玩法与验证摘录',
    'DirectM2a/PlayerReview.html': 'M2a 版 · 既有画面记录摘录',
    **{f'DirectMPlan/Balance/round-0{n}.html': f'数值记录 0{n} · {label}' for n, label in enumerate(
        ['三倍怪群的初版参数', '第二关损耗与出牌时点', '补批间隔对照', '提前发牌和走位'], 1)},
    'DirectM/rounds.html': 'M · 前后版本逐局对照',
    'DirectM2a/rounds.html': 'M2a · 提前发牌对照',
    'DirectM2b/rounds.html': 'M2b · 补批与流派对照',
}
NUMERIC = ('ShiftBalance.h', 'ShiftRules.h', 'ShiftRules.cpp', 'ShiftCombat.cpp', 'ShiftMovement.cpp',
           'ShiftPerks.cpp', 'ShiftFormations.cpp', 'ShiftLinks.cpp', 'ShiftVortex.cpp',
           'ShiftPatterns.cpp', 'ShiftCoin.h', 'ShiftEncounter.cpp', 'ShiftSupplies.cpp', 'ShiftSpace.cpp', 'ShiftCharge.cpp', 'ShiftRewards.cpp',
           'ShiftIntro.h', 'ShiftIntro.cpp', 'ShiftGM.cpp', 'ShiftGMPanel.h', 'ShiftDodge.cpp',
           'ShiftBossArt.h')


def check(ok, message):
    if not ok:
        raise ValueError(message)


def read(path):
    return path.read_text(encoding='utf-8-sig')


def pack(data):
    return json.dumps(data, ensure_ascii=False, separators=(',', ':')).replace('<', r'\u003c')


def plain(text):
    text = re.sub(r'<(head|script|style|svg|nav|footer|noscript)\b[^>]*>.*?</\1>', ' ', text, flags=re.S | re.I)
    return ' '.join(html.unescape(re.sub(r'<[^>]+>', ' ', text)).split())


def group(pattern, data):
    found = re.search(pattern, data, re.S)
    check(found, 'Missing input ' + pattern)
    return found[1]


def strings(s):
    return re.findall(r'TEXT\("([^"]*)"\)', s)


def number(v):
    return f'{v:.4f}'.rstrip('0').rstrip('.')


def single(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def balance(src):
    out = {}
    for key, value in re.findall(r'constexpr (?:float|int) (\w+)(?:\[\d+\])?\s*=\s*([^;]+);', src):
        raw = value.strip('{} ')
        data = [float(c.strip().rstrip('f')) for c in raw.split(',')]
        out[key] = data if ',' in raw else data[0]
    check(len(out) >= 23, 'Incomplete ShiftBalance.h')
    return out


def read_page(name):
    return read(DOC / '03-design' / (name + '.html'))


def check_story():
    """Compare the readable transcript with the two per-page HUD text runs."""
    intro = read(RULES / 'ShiftIntro.h')
    hud = read(RULES / 'ShiftHUD.cpp')
    count = int(group(r'constexpr int32 PageCount\s*=\s*(\d+)', intro))
    story = group(r'FStoryLine\s+Conversation\[\]\s*=\s*\{(.*?)\};', hud)
    lines = [('安卡希雅' if actor == 'true' else '瑟瑞斯', ''.join(strings(body)))
             for actor, body in re.findall(r'\{\s*(true|false)\s*,([^}]+)\}', story)]
    concept = read_page('concept')
    rows = re.findall(r'<li data-page="(\d+)">.*?<b>(.*?)</b>.*?<p>(.*?)</p></li>', concept, re.S)
    transcript = [(int(n), plain(who), plain(line)) for n, who, line in rows]
    check(len(lines) == count and transcript == [(n, *s) for n, s in enumerate(lines, 1)],
          'Sync the story in 03-design/concept.html with ShiftHUD.cpp')
    replies = group(r'id="vrReport".*?<tbody>(.*?)</tbody>', concept)
    endings = re.findall(r'<th scope="row">([^<]+)</th><td>([^<]+)</td>', replies)
    words = set(strings(hud))
    check(len(endings) == 3 and all(label in words and (reply in words or
          any(reply.startswith(prefix) and reply[len(prefix):] in words for prefix in words if prefix))
          for label, reply in endings), 'Update the three VR report lines in 03-design/concept.html')
    presentation = read_page('presentation')
    controls = group(r'id="fieldKeys".*?<dl class="list">(.*?)</dl>', presentation)
    legend = group(r'FLegendKey\s+CombatKeys\[\]\s*=\s*\{(.*?)\};', hud)
    pairs = [strings(row) for row in re.findall(r'\{([^{}]+)\}', legend)]
    check(all(len(pair) == 2 for pair in pairs) and ['Shift', '闪避'] in pairs and
          re.findall(r'<dt>(.*?)</dt><dd>(.*?)</dd>', controls) == [tuple(pair) for pair in pairs] and
          all(key in words and key in presentation
              for key in ('打空自动换弹', '击中白色弱点增伤', '测试暂停', 'VR 测试报告')),
          'Update the left-side controls and VR menus in 03-design/presentation.html')
    key_list = group(r'<dl class="list keys">(.*?)</dl>', read(DOC / '05-qa/play.html'))
    check('Shift 闪避' in plain(key_list) and any('Shift 闪避' in ' '.join(w.split()) for w in words),
          'Keep the dodge action visible in the pause menu and the handbook control list')
    for name, body in [('concept', concept), ('play', read(DOC / '05-qa/play.html'))]:
        check(all(s in words and s in plain(body) for s in ('剧情重播', '返回主菜单', '成交，开始测试', '跳过')),
              'Keep the replay and first-visit exits distinct in ' + name)
    signals = set(strings(read(RULES / 'PixelRun.cpp')) + strings(read(RULES / 'ShiftIntro.cpp')))
    sounds = read(DOC / '04-art/sound.html')
    check(all(name in signals and name + '.wav' in sounds
              for name in ('StoryConnect', 'StorySiris', 'StoryAnka', 'StoryNext', 'StoryEnd')),
          'Sync the five story sounds and 04-art/sound.html')
    check('PixelShiftFirstVisit' in concept and 'PixelShiftFirstVisit' in read(RULES / 'PixelRun.h'),
          'Check the first-visit save slot in 03-design/concept.html')


def check_heavy_shot(header, values, gemini_hit):
    # The interactive practice pages retain their original version. Compare only
    # the live rank table with the values used when the projectile is fired.
    header = re.sub(r'\s+', '', header)
    step = float(group(r'HeavyMultiplier\(int32Level\)\{return1\.f\+([\d.]+)f\*Level;', header))
    radius = float(group(r'GeminiSplashRadius\(floatSizeScale\)\{return([\d.]+)f\*SizeScale;', header)) / 100
    combat = read(RULES / 'ShiftCombat.cpp')
    land = re.sub(r'\s+', '', group(r'void FSimulation::LandCoin\(.*?\)\s*\{(.*?)\n\t\}', combat))
    damage = float(group(r'Impact\(P,([\d.]+)f\*BulletScale\(\),EPulse::Burst', land))
    check((step, radius, damage, values['SeekingScale']) == (.5, 2.6, 38, .30) and
          header.count('floatHeavyMultiplier(') == 1 and 'GeminiSplashRadius(F.SizeScale)' in land,
          'Sync the shared projectile size and the Gemini splash rules')
    kit = read_page('kit')
    table_body = group(r'id="coinRanks".*?<tbody>(.*?)</tbody>', kit)
    rows = [[float(n) for n in re.findall(r'>([\d.]+)(?: [倍米点])?<', row)]
            for row in re.findall(r'<tr>(.*?)</tr>', table_body)]
    ranks = [0, 1, 2, 5, 10, int(values['MaxHeavy'])]
    expected = [[rank, 1 + step * rank, round(radius * (1 + step * rank), 2), gemini_hit, damage]
                for rank in ranks]
    check(rows == expected and 'id="coverScale"' in kit and
          f"{number(damage * values['SeekingScale'])} 点" in plain(kit),
          'Sync kit.html#coinScale with Heavy Shot, Gemini splash and homing damage')
    values.update(HeavyStep=step, CoinMetres=radius, CoinDamage=damage)


def game_data():
    check_story()
    cpp, h = read(RULES / 'ShiftRules.cpp'), read(RULES / 'ShiftRules.h')
    b = balance(read(RULES / 'ShiftBalance.h'))
    values = {k: float(v) for k, v in re.findall(r'(\w+)\s*=\s*([\d.]+)f?(?=[,;])', h)}
    units = strings(group(r'FType Types\[\] = \{(.*?)\};', cpp))[::2]
    weapons = []
    for row in group(r'FMachine Data\[\] = \{(.*?)\};', cpp).strip().splitlines():
        raw = row.strip().rstrip(',}').split('),')[-1]
        weapons.append([strings(row)[0], *[float(p.rstrip('f')) for p in raw.split(',')]])
    check(len(weapons) == 3 and len(units) == 9, 'Update weapon or enemy layout')
    cards = strings(group(r'FCard Deck\[\] = \{(.*?)\};', cpp))[::3]
    perks = [s.strip() for s in group(r'enum class EPerk : uint8\s*\{(.*?)\};', h).split(',')]
    check(len(cards) == len(perks) == 31, 'Update the card library')
    stack = re.findall(r'EPerk::(\w+)', group(r'constexpr int32 RankLimit\(.*?switch.*?\{(.*?)\}', h))
    check(len(stack) == 25, 'Update the rank limits in the handbook')
    check(values['MaxHeavy'] == 20 and values['MaxSplits'] == 10,
          'Update Heavy Shot and Split Shot limits in the design summary')
    check(values['SplitLength'] == 400 and values['SplitAngle'] == 14 and
          values['SplitDamageScale'] == .35, 'Update the split trajectory and side shot damage')
    # Keep the live reference separate from the archived two-crate calculator.
    check((b['SupplyChance'], b['SupplyExtraChance'], b['SupplyHealth'], b['SupplyShield']) ==
          (.43, .50, 28, 21), 'Sync the delivery odds and recovery amounts in the design chapters')
    check((b['SupplyDelayMin'], b['SupplyDelayMax'], b['SupplyTacticalDelayMin'],
           b['SupplyTacticalDelayMax'], b['SupplyFall']) == (.6, 2.4, 2, 4, 2.4),
          'Sync delivery timing in the supply rules')
    check((b['SupplyBlastRadius'], b['SupplyBlastDamage'], b['SupplyPulseRadius'],
           b['SupplyPushRadius']) == (550, 260, 800, 550), 'Sync tactical supply effects')
    supply = group(r'id="supplyRoll".*?<tbody>(.*?)</tbody>', read_page('balance'))
    chances = [float(x) for x in re.findall(r'<td>([\d.]+)%</td>', supply)]
    weight = b['SupplyExtraChance']
    expected_chances = [v * 100 for p in (1, b['SupplyChance'])
                        for v in (1 - p, p * (1 - weight), p * weight)]
    check(len(chances) == 6 and all(math.isclose(a, b0) for a, b0 in zip(chances, expected_chances)),
          'Sync the per-wave conditional probabilities in balance.html')
    check(values['MaxTurrets'] == 10 and values['TurretRange'] == 1460 and
          (b['TurretDamage'], b['TurretPeriod']) == (28, 1.05),
          'Update the boss volley examples and regular target range')
    coin = re.sub(r'\s+', '', read(RULES / 'ShiftCoin.h'))
    check('LaunchScale=4.f;' in coin and 'MaxScale=4.f*LaunchScale;' in coin,
          'Sync the natural expansion of the Gemini coin in the weapon chapter')
    check_heavy_shot(h, values, weapons[1][-1])
    tips = [(perks.index(a), perks.index(c), tip) for a, c, tip in re.findall(
        r'EPerk::(\w+),EPerk::(\w+),TEXT\("([^"]+)"\)', group(r'FPair Tips\[\]=\{(.*?)\};', cpp))]
    article = read_page('perks')
    errors = []
    check_buff_table(article, h, cpp, errors)
    check(not errors, '\n'.join(errors))
    links = re.sub(r'\s+', '', read(RULES / 'ShiftLinks.cpp'))
    check([values[k] for k in ('MaxSummonPower', 'MaxSummonHaste', 'MaxSummonBounce')] == [5, 5, 3]
          and 'doubleBest=600.*600.;' in links, 'Update summon rank limits and bounce range')
    compact_header = re.sub(r'\s+', '', h)
    check('1.f+.25f*Rank(EPerk::SummonPower)' in compact_header and
          '1.f+.20f*Rank(EPerk::SummonHaste)' in compact_header and
          'JumpDamage*=.5f;' in links,
          'Sync summon damage, attack rate and bounce attenuation in the design chapters')
    check('id="summonStats"' in read_page('balance') and 'id="dodge"' in read_page('presentation'),
          'Add summon and dash rules to the handbook')
    moves = re.findall(r'\b\w+\b', group(r'enum class EBossMove\s*:\s*uint8\s*\{([^}]+)\}', h))
    move_table = group(r'<table id="bossMoves">.*?<tbody>(.*?)</tbody>', read_page('enemies'))
    check(moves[0] == 'None' and len(moves) - 1 == move_table.count('<tr>') == 8,
          'Update the visual attack table for three bosses')
    gm_page = read_page('gm')
    check(all(x in plain(gm_page) for x in
              ('PlayGM.cmd', '-PixelGM', '冻结 AI', '敌人无限血', '移除', 'DPS', '清零', *units, '重压机', '终班监工')),
          'Check the training room and its enemy list')
    gm_summary = group(r'<div class="leadrow" id="gm">(.*?)<div class="chapters">', read(TEMPLATE / 'main.html.in'))
    for text in (gm_page, gm_summary):
        check('<kbd>Tab</kbd> 返回靶场' in text and '<kbd>Tab</kbd> 打开' in text and 'F2' not in plain(text),
              'Sync the Tab toggle in both the GM guide and the handbook summary')
    by_id = {int(k): body for k, body in re.findall(r'<article id="card-(\d+)">(.*?)</article>', article, re.S)}
    dt = [(int(a), int(c), tip) for a, c, tip in re.findall(
        r'<dt data-pair="(\d+) (\d+)">.*?</dt><dd>(.*?)。</dd>', article)]
    check(len(tips) == 21 and tips == dt, 'Update 03-design/perks.html comboTable to match ComboHint')
    check(sorted(by_id) == list(range(len(cards))), 'Incomplete set of card descriptions')
    check(all(s in plain(by_id[6]) for s in ('50%', '11 倍', '溅射半径', '集装箱', '伤害不变')),
          'Sync the current Heavy Shot card in perks.html')
    check('4 米' in plain(by_id[5]) and '平行' in plain(by_id[5]) and
          'id="splitPath"' in read_page('kit') and 'id="reroll"' in article,
          'Check the split trajectory or redraw rule in kit.html and perks.html')
    for i, name in enumerate(cards):
        check(plain(by_id[i]).startswith(name) and ('可升级' in by_id[i]) == (perks[i] in stack),
              'Check card name and upgrade status ' + name)
    for i in range(21, len(cards)):
        check(group(r'<svg[^>]*>(.*?)</svg>', by_id[i]) ==
              group(fr'data-card="{i}".*?<svg[^>]*>(.*?)</svg>', read(DOC/'04-art/ui-style.html')),
              'Update the card sprite in perks.html for ' + cards[i])
    scale = values['SplitDamageScale']
    appendix = group(r'id="linkedDamage".*?<tbody>(.*?)</tbody>', read_page('balance'))
    rows = [[float(n) for n in re.findall(r'<td>([\d.]+)</td>', row)]
            for row in re.findall(r'<tr>(.*?)</tr>', appendix)]
    expected = [b['DroneDamage'], b['TurretDamage'], *[w[-1] * b['ArcScale'] for w in weapons]]
    check(len(rows) == len(expected) and all(
        math.isclose(source, amount) and math.isclose(extra, amount * scale)
        for (source, extra), amount in zip(rows, expected)), 'Update balance.html#linkedDamage')
    schedule = plain(read_page('direct-perks'))
    for key in ('MaxLive', 'Batch', 'SpawnPeriod'):
        series = '、'.join(f'{n:.2f}' if key == 'SpawnPeriod' else str(int(n)) for n in b[key])
        check(series in schedule, 'Update the batch schedule in direct-perks.html for ' + key)
    return cpp, b, values, units, weapons, cards, by_id, tips


def table(head, rows, label):
    return ('<div class="scroll" tabindex="0" role="region" aria-label="' + label + '"><table><thead><tr>' +
            ''.join(f'<th scope="col">{x}</th>' for x in head) + '</tr></thead><tbody>' + ''.join(
                '<tr><th scope="row">' + str(row[0]) + '</th>' +
                ''.join(f'<td>{v}</td>' for v in row[1:]) + '</tr>' for row in rows) +
            '</tbody></table></div>')


def weapon_cards(weapons):
    icons = re.findall(r'<div class="gates">(<svg.*?</svg>)', read_page('index'), re.S)
    plays = ['横移找正面弱点。拿到贯穿弹后，主弹可以打到后排。', '主币击退追兵，首次落点向四周溅射。大号弹让它覆盖更大一群敌人。',
             '水龙卷碰敌后刹停。每 0.25 秒再打 36.4 点，普通敌人减速 40%。']
    notes = ['普通弱点 42.9 点，追踪弹命中身体 7.8 点', '未强化时，直径从模型的 4 倍展开至 16 倍', '首次接触刹停，停留 1.05 秒']
    check(len(icons) == 3, 'Missing weapon icons')
    rows = []
    for i, (name, mag, period, reload, hit) in enumerate(weapons):
        rows.append(f'''<article class="weapon"><h3>{icons[i]}{name}</h3><p>{plays[i]}</p>
        <dl><dt>容量 / 基础命中</dt><dd>{mag:g} 发 / {hit:g} 点</dd>
        <dt>射击间隔</dt><dd>{period:g} 秒</dd><dt>主动换弹</dt><dd>{reload:g} 秒</dd>
        <dt>打空后至补满</dt><dd>{number(period+reload)} 秒</dd></dl><small>{notes[i]}</small></article>''')
    return ''.join(rows)


def card_library(names, articles):
    groups = {'弹道': [5, 6, 7, 8, 9], '召唤物': [19, 20, 28, 29, 30], '范围与移动': [10, 11, 16, 17, 18, 27],
              '火力': [0, 1, 13, 14, 22, 23, 24], '生存': [2, 3, 4, 12, 15, 21, 25, 26]}
    check(sorted(sum(groups.values(), [])) == list(range(len(names))), 'Revise card categories')
    tabs = f'<button data-filter="全部" aria-pressed="true">全部 {len(names)}</button>'
    cards = []
    for group_name, ids in groups.items():
        tabs += f'<button data-filter="{group_name}" aria-pressed="false">{group_name} {len(ids)}</button>'
        for i in ids:
            body = articles[i]
            icon = group(r'(<svg.*?</svg>)', body)
            paras = re.findall(r'<p\b[^>]*>(.*?)</p>', body, re.S)
            check(paras and '<h3' not in paras[0], 'Missing description ' + names[i])
            tag = {5: '最多 10 束侧弹', 6: '最多 20 级', 8: '最多穿 5 只', 9: '最多弹 5 只',
                   10: '最多 5 跳', 16: '最多 6 片', 17: '最多 5 级', 19: '最多 5 架', 20: '最多 10 座',
                   21: '最多 3 级', 22: '最多 3 级', 23: '最多 4 级', 24: '最多 5 级',
                   25: '最多 3 级', 26: '最多 3 级', 27: '最多 3 级',
                   28: '最多 5 级', 29: '最多 5 级', 30: '最多 3 级'}.get(
                i, '可升级' if '可升级' in body else '单次')
            text = ''.join(f'<p>{html.escape(plain(p))}</p>' for p in paras)
            cards.append(f'''<article class="perk" data-type="{group_name}" id="card-{i}">
            <h3><a href="#read/03-design/perks!card-{i}">{icon}{names[i]}</a><small>{tag}</small></h3>{text}</article>''')
    return tabs, ''.join(cards)


def enemy_tables(b, units):
    rows = []
    attacks = ['前扑', '直线光块', '预判落圈', '披甲冲锋', '', '挑战光块', '编队冲刺', '双向斜射', '精英回身冲锋']
    for i in (0, 6, 1, 7, 2, 3, 8, 5):
        rows.append([units[i], attacks[i], int(b['Life'][i]), number(b['Pace'][i] / 100), int(b['AttackDamage'][i]),
                     number(b['Windup'][i]), number(b['Cooldown'][i])])
    enemies = table(['敌人', '攻击', '生命', '移速 m/s', '单击伤害', '起手 s', '冷却 s'], rows, '敌人基础参数')
    batches = table(['关卡', '同场上限', '每批最多', '补批间隔'], [
        [n, int(b['MaxLive'][i]), int(b['Batch'][i]), f"{b['SpawnPeriod'][i]:.2f} 秒"]
        for i, n in enumerate(['第 1 关', '第 2 关', '第 3 关', '第 4 关起及无尽'])], '分批进场')
    bosses = re.findall(r'<article><h3>(第 \d+ 关 · .*?)</h3><p>(.*?)</p>', read_page('enemies').split('id="low"')[0], re.S)
    check(len(bosses) == 3, 'Expected three boss move descriptions')
    boss = ''.join(f'''<article><h3>{title}</h3><strong>{int(b['BossLife'][i]):,} 生命</strong>
        <p>{desc}</p><small>冷却 {cd:g} 秒　半血后 {number(cd*.78)} 秒</small></article>'''
        for i, ((title, desc), cd) in enumerate(zip(bosses, b['BossCooldown'])))
    return enemies, batches, boss


def campaign(cpp, b):
    # Recheck the displayed ledger against group definitions and per-enemy UE float rounding.
    level = read_page('level')
    base = json.loads(group(r'const baseRooms=(.*?);', level))
    groups = group(r'FGroup Groups\[\]\[2\]=\{(.*?)\};', cpp)
    groups = json.loads('[' + groups.replace('{', '[').replace('}', ']') + ']')
    names = strings(group(r'const TCHAR\* Names\[\]=\{(.*?)\};', cpp))
    ledger = [re.findall(r'<td[^>]*>(.*?)</td>', row, re.S) for row in
              re.findall(r'<tr[^>]*>(.*?)</tr>', read_page('balance'), re.S) if '关</td>' in row][:15]
    check(len(groups) == len(names) == len(base) == len(ledger) == 15, 'Update the campaign tables')
    rows, count, total, extra = [], 0, 0, 0
    check(b['EarlyHealthScale'] == .7 and b['HealthPerRoom'] == .025 and
          b['BossLife'] == [8120, 17600, 26400], 'Sync the early health curve and boss thresholds')
    for room, (name, _, waves, hp) in enumerate(base):
        boss = room % 5 == 4
        check(name == names[room] and waves == groups[room] and hp == (b['BossLife'][room//5] if boss else 0),
              'Mismatch between level.html and WaveList ' + name)
        k = max(0, room-2)
        multiplier = single(1 + single(single(b['HealthPerRoom']) * room))
        if room < 5:
            multiplier = single(multiplier * single(b['EarlyHealthScale']))
        damage = 1 + .018 * k
        life = [math.floor(single(single(x * multiplier) + .5)) for x in b['Life']]
        if room > 0:
            extra += life[5]  # One optional red bee from room 2 through room 15.
        cells, amount, health = [], 2 if boss else 0, int(hp + (2 * life[0] if boss else 0))
        for wave in waves:
            original = sum(wave)
            amount += 3 * original
            cells.append(3 * original)
            health += sum(n * life[i] for i, n in enumerate(wave))
            i = 0
            while i < 2 * original:
                if i % 8 == 0 and i + 3 <= original * 2:
                    health += 3 * life[6]
                    i += 3
                else:
                    elite = room >= 3 and i == 6 and (not boss or room >= 9)
                    health += life[8 if elite else 7 if room >= 1 and i % 8 == 4 else 0]
                    i += 1
        entry = ledger[room]
        check(int(entry[2]) == amount and entry[3] == f'× {multiplier:.4f}' and
              int(entry[5].replace(',', '')) == health,
              f'Check per-enemy health in balance.html for {name} ({amount}, {health}) vs {entry}')
        count += amount
        total += health
        label = f'<a href="#read/03-design/level!room-{room}">{room+1:02d}　{name}</a>'
        if boss:
            label += ' <span class="boss">首领</span>'
        rows.append([label, ('3 + ' if boss else '') + ' + '.join(map(str, cells)), amount + int(boss),
                     f'× {multiplier:.4f}', f'× {damage:.3f}', f'{health:,}'])
    overview = plain(group(r'id="pace".*?</h2>(.*?)<div class="table-wrap">', read_page('balance')))
    check(all(f'{hp:,}' in overview for hp in (total, total + extra, int(sum(b['BossLife'])))),
          'Check campaign totals and optional red bees in balance.html')
    return table(['地图', '分波 / 增援', '合计', '非首领生命', '攻击', '总生命'], rows, '十五关预算'), count, total


def historical():
    # Reuse the exact compressed source snapshot after moving to a new checkout.
    previous = {}
    if TARGET.exists():
        found = re.search(r'<script id="evidence" type="application/json">(.*?)</script>', read(TARGET), re.S)
        if found:
            previous = json.loads(found[1])
    result = {}
    for name in ARCHIVE:
        path = SAVED / name
        if path.exists():
            raw = read(path)
            if name == 'DirectK/handoff.html':
                excerpt = group(r'(<h2[^>]*>已确定的玩法.*?)(?=<h2[^>]*>继续时的次序)', raw)
                raw = text_companion('<main>'+excerpt+'</main>', ARCHIVE[name])
            elif name.endswith('/play.html') or name in ('Blind/index.html', 'DirectM2a/PlayerReview.html'):
                raw = text_companion(raw, ARCHIVE[name])
            cached = previous.get(name)
            if cached and unzip(cached) == raw:
                result[name] = cached
            else:
                result[name] = zip_text(raw)
        else:
            check(name in previous, 'Missing historical input ' + name)
            result[name] = previous[name]
    return result


def zip_text(raw):
    payload = bytearray(gzip.compress(raw.encode(), compresslevel=6, mtime=0))
    payload[9] = 255
    return base64.b64encode(payload).decode('ascii')


def unzip(raw):
    return gzip.decompress(base64.b64decode(raw)).decode()


def text_companion(raw, title):
    # Art and audio are separate deliverables. Keep their explanatory text, excluding
    # large playback files, old screenshots, controls and packaging instructions.
    body = group(r'<main\b[^>]*>(.*?)</main>', raw)
    body = re.sub(r'<(script|style|nav|footer|noscript|svg|video|audio|button)\b[^>]*>.*?</\1>', '',
                  body, flags=re.S | re.I)
    parts = []
    for tag, attrs, content in re.findall(r'<(h[23]|p|li|dt|dd|tr|summary|figcaption)\b([^>]*)>(.*?)</\1>', body, re.S):
        text = plain(content)
        if text and text != title:
            name = 'h3' if tag in ('summary', 'dt', 'h3') else 'h2' if tag == 'h2' else 'p'
            anchor = re.search(r'\sid="[\w-]+"', attrs)
            parts.append(f'<{name}{anchor[0] if anchor else ""}>{html.escape(text)}</{name}>')
    return f'''<!doctype html><html lang="zh-CN"><head><meta charset="utf-8">
    <title>{html.escape(title)}</title><link rel="stylesheet" href="../site.css"></head>
    <body><main><p class="eyebrow">关联资料　/　文字摘编</p><h1>{html.escape(title)}</h1>
    <p class="note">本篇保留设计说明。原图、录音、演示和旧版截图另存于项目，具体数值见总览。</p>
    {''.join(parts)}</main></body></html>'''


def library(evidence):
    pages = {}
    current = {p.stem for p in (DOC/'03-design').glob('*.html')} - {'index'}
    check(current == set(DESIGN), 'Add the new design chapter to DESIGN')
    groups = {g: [] for g in ('设计正文', '乐趣拆解', '游戏参考', '演出与操作', '历史数据')}

    def add(key, raw, cat, title=None, desc='', archive=None):
        title = title or plain(group(r'<title>(.*?)</title>', raw))
        title = re.sub(r'\s*(?:\||· PIXEL SHIFT).*$', '', title).strip()
        if cat == '演出与操作':
            raw = text_companion(raw, title)
        # Standalone articles contain no load-time asset requests.
        check(not re.search(r'<(?:img|iframe|video|audio|source|embed|script)\s[^>]*\bsrc=', raw, re.I),
              'Media must be embedded or linked explicitly ' + key)
        search_text = plain(raw)
        compressed = len(raw) > 600000 and not archive
        pages[key] = dict(name=title, cat=cat, desc=desc, text=search_text,
                          raw='' if archive else zip_text(raw) if compressed else raw,
                          zip=compressed, archive=archive)
        groups[cat].append(key)

    for name, (title, desc) in DESIGN.items():
        add('03-design/' + name, read_page(name), '设计正文', title, desc)
    for folder, cat in [('02-fun', '乐趣拆解'), ('01-research', '游戏参考')]:
        for file in sorted((DOC / folder).rglob('*.html'), key=lambda p: (p.stem != 'index', p.as_posix())):
            add(file.relative_to(DOC).with_suffix('').as_posix(), read(file), cat)
    for name, title in [('05-qa/play', '操作与入门'), ('04-art/feedback-design', '命中与反馈'),
                        ('04-art/cast', '角色与武器'), ('04-art/port', '场景与空间'),
                        ('04-art/districts', '三幕港区'), ('04-art/ui-crew', '战斗界面'),
                        ('04-art/ui-style', '界面规范'), ('04-art/sound', '声音设计')]:
        add(name, read(DOC / (name + '.html')), '演出与操作', title)
    for name, title in [('feedback', '旧版命中表现与证据范围'), ('build', 'K 版 · 主线与无尽验证记录')]:
        key = '05-qa/' + name
        raw = read(DOC / (key + '.html'))
        if name == 'build':
            raw = re.sub(r'<h2[^>]*>构建与清单.*?(?=<h2[^>]*>自动化与规则模拟)', '', raw, flags=re.S)
            raw = re.sub(r'<h2[^>]*>复现与复核.*?</main>', '</main>', raw, flags=re.S)
        add(key, text_companion(raw, title), '历史数据', title)
    add('05-qa/pressure', read(DOC/'05-qa/pressure.html'), '历史数据', 'I → J · 第五关与压力对照')
    for name, title in ARCHIVE.items():
        add('archive/' + name[:-5], unzip(evidence[name]), '历史数据', title, archive=name)
    return pages, groups


def index_html(pages, groups):
    chapters = []
    lists = []
    for cat, keys in groups.items():
        links = []
        for n, key in enumerate(keys, 1):
            title = html.escape(pages[key]['name'])
            if cat == '设计正文':
                chapters.append(f'''<a href="#read/{key}"><span>{n:02d}</span><div><b>{title}</b>
                <small>{pages[key]['desc']}</small></div></a>''')
            else:
                links.append(f'<li><a href="#read/{key}">{title}</a></li>')
        if links:
            copy = {'乐趣拆解': '设计问题与案例分析', '游戏参考': '已有研究，独立于本作规则',
                    '演出与操作': '文字摘编，原图和音频留在项目中', '历史数据': '旧版规则与脚本对照，按版本阅读'}
            shelf = 'archive' if cat == '历史数据' else keys[0].split('/')[0]
            lists.append(f'''<details id="shelf-{shelf}"><summary>{cat}　{len(keys)}
            <small>{copy[cat]}</small></summary><ul>{''.join(links)}</ul></details>''')
    return ''.join(chapters), ''.join(lists)


def build():
    cpp, b, v, units, weapons, cards, articles, tips = game_data()
    evidence = historical()
    pages, groups = library(evidence)
    chapters, shelves = index_html(pages, groups)
    ledger, count, total = campaign(cpp, b)
    filters, library_html = card_library(cards, articles)
    enemies, batches, bosses = enemy_tables(b, units)
    keys = group(r'(<dl class="list keys">.*?</dl>)', read(DOC/'05-qa/play.html'))
    combos = table(['弹道', '支援机', '连锁闪电', '自动炮台'],
                   [[cards[i]] + [t for a, _, t in tips[:9] if a == i] for i in [5, 6, 7]], '九种弹道与流派组合')
    routes = [[cards[a] + ' ＋ ' + cards[c], t] for a, c, t in tips[9:]]
    others = table(['搭配', '同时持有的效果'], routes, '其他搭配')
    raw = read_page('direct-perks')
    examples = group(r'id="fronts".*?<div class="grid">(.*?)</div>', raw)
    hashes = {n: hashlib.sha256(read(RULES / n).encode()).hexdigest() for n in NUMERIC}
    cfg = dict(b=b, v={k: v[k] for k in ['SplitDamageScale', 'ArcRange', 'ThunderRadius',
               'DroneRange', 'TurretRange', 'MaxDrones', 'MaxArcs', 'MaxTurrets']},
               weapons=weapons, hits=[t for _, _, t in tips[:9]])
    heavy_max = 1 + v['HeavyStep'] * v['MaxHeavy']
    fields = dict(CSS=read(TEMPLATE/'handbook.css'), JS=read(TEMPLATE/'handbook.js'),
                   NCARDS=len(cards), STACKABLE=sum('可升级' in a for a in articles.values()),
                   NCHAPTERS=len(DESIGN),
                   BUFFTABLE=group(r'(<table id="buffTable">.*?</table>)', read_page('perks')),
                   BOSSMOVES=group(r'(<table id="bossMoves">.*?</table>)', read_page('enemies')),
                  SITE=pack(read(DOC/'site.css')), DATA=pack(pages), EVIDENCE=pack(evidence),
                  SOURCES=pack(hashes), CFG=pack(cfg), CHAPTERS=chapters, SHELVES=shelves,
                  CARDS=library_html, FILTERS=filters, COMBOS=combos, OTHERS=others, KEYS=keys,
                  ARMS=weapon_cards(weapons), MOBS=enemies, BATCHES=batches, BOSSES=bosses, EXAMPLES=examples,
                  LEDGER=ledger, COUNT=count, HEALTH=f'{total:,}', SCORE=f'{count*100 + 6000:,}',
                  MAXSCORE=f'{count*100 + 6000 + 14*400 + 200:,}', HIST=len(groups['历史数据']),
                  HEAVYSTEP=number(100*v['HeavyStep']), HEAVYMAX=number(heavy_max),
                  COINBASE=number(v['CoinMetres']), COINMAX=number(v['CoinMetres']*heavy_max),
                  COINHIT=number(v['CoinDamage']), COINSEEK=number(v['CoinDamage']*v['SeekingScale']),
                  SUPPLY=number(100*b['SupplyChance']), EXTRA=number(100*b['SupplyExtraChance']),
                  FALL=number(b['SupplyFall']), DROPMIN=number(b['SupplyDelayMin']),
                  DROPMAX=number(b['SupplyDelayMax']), EXTRAMIN=number(b['SupplyTacticalDelayMin']),
                  EXTRAMAX=number(b['SupplyTacticalDelayMax']),
                  BLASTRANGE=number(b['SupplyBlastRadius']/100), BLASTDAMAGE=number(b['SupplyBlastDamage']),
                  PULSERANGE=number(b['SupplyPulseRadius']/100), PUSHRANGE=number(b['SupplyPushRadius']/100),
                  MED=int(b['SupplyHealth']), SHIELD=int(b['SupplyShield']),
                  BOLT=number(b['BoltSpeed']/100), BBOLT=number(b['BossBoltSpeed']/100),
                  BHIT=number(b['AttackDamage'][4]), BWAIT=number(b['Windup'][4]),
                  BDROP=number(b['BossDropDamage']), BFLY=number(b['BossDropFlight']), FLY=number(b['DropFlight']),
                  SWEEPWAIT=f"{b['LowSweepWindup']:.2f}", SWEEPTIME=number(b['LowSweepDuration']),
                  SWEEPHIT=number(b['LowSweepDamage']), RINGWAIT=number(b['ShockRingWindup']),
                  RINGHIT=number(b['ShockRingDamage']),
                  ARC=number(b['ArcScale']*100), DRONE=int(b['DroneDamage']), DP=number(b['DronePeriod']),
                  TOWERLIMIT=int(v['MaxTurrets']), TOWERRANGE=number(v['TurretRange']/100),
                  TURRET=int(b['TurretDamage']), TP=number(b['TurretPeriod']), SECONDARY=number(v['SplitDamageScale']*100),
                  SPLASH=number(v['ThunderRadius']/100), RADIUS=number(v['ArcRange']/100))
    out = re.sub(r'@@([A-Z]+)@@', lambda m: str(fields[m[1]]), read(TEMPLATE/'main.html.in'))
    check('@@' not in out, 'Unresolved template field')
    for key in re.findall(r'href="#read/([^"!]+)', out):
        check(key in pages, 'Unknown chapter ' + key)
    print(f'{len(pages)} pages, {len(cards)} cards, {len(tips)} pairs, 15 rooms, {count}+3 opponents, {total} HP')
    return out.encode('utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='Check that the master HTML matches current sources.')
    args = parser.parse_args()
    result = build()
    if args.check:
        if not TARGET.is_file() or result != read(TARGET).encode('utf-8'):
            sys.exit('Gameplay handbook is out of date. Update design sources, then rerun without --check.')
        print('OK', TARGET)
    else:
        TARGET.write_bytes(result)
        print('Wrote', TARGET, len(result), 'bytes')
