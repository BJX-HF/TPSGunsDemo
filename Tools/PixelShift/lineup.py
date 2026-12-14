"""Build the archived four-room DirectB report from its frozen UE exports. Pure Python 3.10+.

python -X utf8 -B Tools/PixelShift/lineup.py --csv Saved/PixelShift/DirectB/Lineup.csv
Add --check to revalidate the input, recompute the report, and compare the complete page.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import csv
import hashlib
import io
import json
import math
from pathlib import Path
import random
import re
from statistics import mean, median
import struct

ROOT = Path(__file__).resolve().parents[2]
SNAPSHOT_SHA = {
    "late": "0e8ae911515da603f530667d75b23ff3c605cffa6ca0266e8b1ea7cd222ec2fe",
    "early": "ea615c4571529f21f6b677546cf05209fd8eb8c601126115d7a695ae247ec267",
}
# Frozen 17x17 DirectB artwork from ShiftHUDStamps.h. The live game may use different cards.
SHEET = {
    "FalconPierce": "..a...a.a...a......h...h.h...h......awhwa.awhwa......h###a.h###a......#w#w#.#w#w#......a###a.a###a.a....aaahb.aaahb.ha...bbbbb.bbbbb.hwawwwwwwwwwwwwwwwwwaaaaaaaaaaaaaahwb..bbbba.bbbba.hb...aaaaa.aaaaa.b....babba.babba.......bbb...bbb........b.b...b.b.......................................",
    "GeminiShockwave": ".......aha.............awwha...........ahaaahb.........awwwwwwwb........ahccwccab........ahwwcwwab.....ah.ahwwwwwab.ha..wa..aaaaaab..aw..ha...bbbbc...ah...ab.........ba..h..ah..hwh..ha..hwa..aawwwwwaa..aw.ha....hah....ah...bab...a...bab......aabbbbbba...........ccc........................",
    "TideEcho": ".....aaaaaaa........aahhhhhhhaa.....ha.........ha...wa...........ah..ha...........ab...baa.......aab......bbbaaaabb..........ccccc...........hhhhhhh.......awwwwwwwwwwaa...wwha.......ahwa.whh...........hwawhb...........awa.awa.........aha...aawwwwwwwwwaa......aaaaaaaaa..........bbbbb......",
}
PAGE = ROOT / "Docs/PixelShift/05-qa/lineup.html"
STAGES = ("late", "early")
ROUTES = {
    "late": ("one_stamp", "retarget", "gemini", "tide"),
    "early": ("recall", "retarget", "opportunity", "gemini", "tide"),
}
LABELS = {
    "one_stamp": "赤隼 · 谨慎换目标", "retarget": "赤隼 · 频繁换目标",
    "recall": "赤隼 · 集中射击", "opportunity": "赤隼 · 适时换目标",
    "gemini": "双曜", "tide": "潮汐",
}
WEAPONS = ("falcon", "gemini", "tide")
PROJECTILE = (15, 16, 17)
ATTACK = (7, 5)
DEFENSE = (8, 10, 11)
BLAST = (1, 0)
SPECIAL = (18, 19, 20)
CARDS = ("opening", "first_card", "second_card", "third_card")
NAMES = {0: "引爆增伤", 1: "范围爆炸", 5: "近距增伤", 7: "快速连射",
         8: "过关护盾", 10: "生命提升", 11: "伤害减免", 15: "分叉弹",
         16: "大号弹", 17: "追踪弹", 18: "贯穿弹", 19: "冲击波", 20: "双重光环"}
FIELDS = ("won zone seconds hp taken kills score quick returns early batch damage "
          "port1 port2 port3 port4 first_card second_card third_card split_flights "
          "heavy_flights seeking_turns seeking_hits split_hits split_damage "
          "pierce_hits pierce_damage shockwaves shockwave_damage echo_flights echo_hits "
          "echo_damage falcon gemini tide").split()
REQUIRED = set(FIELDS) | {"strategy", "seed", "lost", "opening", "secondary_hits", "secondary_damage",
                          "requested_special"}
SEEDS = {
    "late": tuple(710001 + 37 * i for i in range(96)),
    "early": tuple(16237 + 101 * i for i in range(12)) + tuple(510109 + 293 * i for i in range(36)),
}
# Fixed historical exports. The old stage is not needed to re-check a released copy.
BASELINE = "90ad8b2083364e0d677de1a9fb62775cd07bcd35adab06eb81a7fb46ca7081f3"
SNAPSHOT = {"rear": 1517, "zero": 160, "total": 576, "damage": 21942.2, "all": 4219841.0,
            "first": 5, "firstN": 96, "firstSec": 13.7743}


def require(condition, label):
    if not condition:
        raise ValueError(label)


def specialize(route):
    return {"gemini": 19, "tide": 20}.get(route, 18)


def deal(seed, room, owned, seen):
    """Replay OfferCards(false), including the seeded shuffle and first-slot fallback."""
    x = seed + room * 1337 + 123
    draft = []

    def index(n):
        nonlocal x
        x = (196314165 * x + 907633515) & 0xffffffff
        # Unreal's random fraction uses the upper 23 bits, followed by float32 scaling.
        return int(struct.unpack("<f", struct.pack("<f", (x >> 9) * n / 8388608))[0])

    for pool in (PROJECTILE, ATTACK, *([BLAST] if room == 2 else []), DEFENSE):
        if len(draft) == 3:
            break
        available = [k for k in pool if k not in owned]
        if available:
            choices = [k for k in available if k not in seen] or available
            draft.append(choices[index(len(choices))])
    require(len(draft) == 3, f"Missing draft slot, seed {seed}, room {room}")
    for i in range(2, -1, -1):
        j = index(i+1)
        draft[i], draft[j] = draft[j], draft[i]
    seen.update(draft)
    return draft


def verify_cards(row, stage, index, label):
    seed = row["seed"]
    who = specialize(row["strategy"])
    late = stage == "late"
    opening = row["opening"] if late else 15 + (index % 3)
    require(opening in PROJECTILE and row["opening"] == opening, f"{label}: opening mismatch")
    require(row["requested_special"] in (-1, who), f"{label}: wrong specialization")
    first = (PROJECTILE, ATTACK, DEFENSE)[index % 3] if late else ATTACK
    needs = (first, ATTACK if first == PROJECTILE else PROJECTILE, DEFENSE)
    seen, owned = set(PROJECTILE), [opening]
    for room, key in enumerate(CARDS[1:]):
        chosen = row[key]
        if row["zone"] <= room + 1:
            require(chosen == -1, f"{label}: card after defeat")
            continue
        options = deal(seed, room, owned, seen)
        wanted = next((c for c in options if c in needs[room]), options[0])
        if row["requested_special"] == who and room == int(late):
            wanted = who
        require(chosen == wanted, f"{label}: {key} should be {wanted} from {options}, got {chosen}")
        owned.append(chosen)
    return owned


def check_run(row, owned, label):
    require(row["won"] in (0, 1) and row["lost"] == 1-row["won"], f"{label}: invalid result")
    require(1 <= row["zone"] <= 4 and (not row["won"] or row["zone"] == 4), f"{label}: invalid room")
    require(row["score"] == row["kills"]*100 + 1900*row["won"], f"{label}: score mismatch")
    require(abs(row["seconds"] - sum(row[f"port{i}"] for i in range(1, 5))) < .15,
            f"{label}: time mismatch")
    for i in range(1, 5):
        require((row[f"port{i}"] > 0) == (i <= row["zone"]), f"{label}: invalid stage time")
    for name in FIELDS + ["secondary_hits", "secondary_damage"]:
        require(name in CARDS or row[name] >= 0, f"{label}: negative {name}")
    weapon = WEAPONS[specialize(row["strategy"])-18]
    require(all((row[w] > 0) == (w == weapon) for w in WEAPONS), f"{label}: wrong weapon")
    require(row["split_hits"] + row["echo_hits"] == row["secondary_hits"] and
            abs(row["split_damage"] + row["echo_damage"] - row["secondary_damage"]) < .11,
            f"{label}: secondary attribution mismatch")
    checks = {
        15: ("split_flights", "split_hits", "split_damage"), 16: ("heavy_flights",),
        17: ("seeking_turns", "seeking_hits"), 18: ("pierce_hits", "pierce_damage"),
        19: ("shockwaves", "shockwave_damage"), 20: ("echo_flights", "echo_hits", "echo_damage"),
    }
    for card, fields in checks.items():
        if card not in owned:
            require(not any(row[k] for k in fields), f"{label}: inactive card {card} did work")
        if card in SPECIAL:
            require(row[fields[0]] <= row[weapon], f"{label}: impossible special count")
    for metric in ("pierce", "shockwave", "split", "echo"):
        key = metric + "_damage"
        count = "shockwaves" if metric == "shockwave" else metric + "_hits"
        require(row[key] <= row["damage"] and (row[count] or not row[key]), f"{label}: invalid {key}")


def read_pairs(file, stage):
    raw = file.read_bytes()
    require(hashlib.sha256(raw).hexdigest() == SNAPSHOT_SHA[stage],
            f"{file}: not the archived DirectB export. Keep the 15-room dataset separate.")
    reader = csv.DictReader(io.StringIO(raw.decode("utf-8-sig")))
    headers = reader.fieldnames or []
    require(set(headers) >= REQUIRED and len(headers) == len(set(headers)), f"{file}: missing/duplicate fields")
    expected = {(name, opening, seed) for name in ROUTES[stage] for i, seed in enumerate(SEEDS[stage])
                for opening in (PROJECTILE if stage == "late" else (15+i % 3,))}
    seeds = {value: i for i, value in enumerate(SEEDS[stage])}
    groups = defaultdict(dict)
    for number, record in enumerate(reader, 2):
        label = f"{file.name}:{number}"
        require(None not in record and not any(value is None for value in record.values()),
                f"{label}: ragged record")
        row = {"strategy": record["strategy"]}
        for key, value in record.items():
            if key != "strategy":
                require(re.fullmatch(r"-?[0-9]+(?:\.[0-9]+)?", value), f"{label}: malformed {key}")
                row[key] = float(value) if "." in value else int(value)
                require(math.isfinite(row[key]), f"{label}: non-finite {key}")
        key = row["strategy"], row["opening"], row["seed"]
        require(key in expected, f"{label}: unexpected strategy, opening or seed")
        owned = verify_cards(row, stage, seeds[row["seed"]], label)
        check_run(row, owned, label)
        side = int(row["requested_special"] != -1)
        require(side not in groups[key], f"{label}: duplicate arm")
        groups[key][side] = row
    require(groups.keys() == expected, f"{file}: incomplete scenario coverage")
    pairs = []
    for key in sorted(groups, key=lambda x: (ROUTES[stage].index(x[0]), x[1], x[2])):
        group = groups[key]
        require(set(group) == {0, 1}, f"{file}: unpaired {key}")
        a, b = group[0], group[1]
        same = ["opening", "port1"] + (["first_card", "port2"] if stage == "late" else [])
        require(all(a[k] == b[k] for k in same), f"{file}: pre-choice state mismatch at {key}")
        slot = "second_card" if stage == "late" else "first_card"
        require(a[slot] >= 0 and b[slot] == specialize(key[0]), f"{file}: missing selection in {key}")
        pairs.append((a, b))
    return pairs, hashlib.sha256(raw).hexdigest()


def icon(name, color):
    """Combine horizontal runs of pixels into an SVG path per ink."""
    lines = [SHEET[name][i:i+17] for i in range(0, len(SHEET[name]), 17)]
    require(len(lines) == 17, f"Bad sprite {name}")
    ink, dark, paper = (18, 33, 62), (30, 43, 70), (255, 251, 233)
    mix = lambda a, b, w: tuple(int(x + (y-x)*w) for x, y in zip(a, b))
    shade = mix(color, ink, .44)
    palette = {"a": color, "b": shade, "c": mix(shade, dark, .48), "w": paper,
               "h": mix(color, paper, .45), "#": dark, "n": ink}
    paths = defaultdict(str)
    for y, row in enumerate(lines):
        for part in re.finditer(r"([#abcwhn])\1*", row):
            paths[part[1]] += f"M{part.start()} {y}h{len(part[0])}v1H{part.start()}Z"
    strokes = "".join(f'<path fill="#{bytes(palette[k]).hex()}" d="{path}"/>' for k, path in paths.items())
    return f'<svg viewBox="0 0 17 17" shape-rendering="crispEdges" aria-hidden="true">{strokes}</svg>'


def nfmt(value):
    return f"{value:,}"


def diff(value):
    return f"+{value}" if value > 0 else str(value).replace("-", "−")


def reaching_boss(pairs):
    return [(a, b) for a, b in pairs if a["zone"] == b["zone"] == 4]


def score(pairs):
    common = sum(a["won"] for a, _ in pairs)
    personal = sum(b["won"] for _, b in pairs)
    gained = sum(not a["won"] and b["won"] for a, b in pairs)
    lost = sum(a["won"] and not b["won"] for a, b in pairs)
    require(personal-common == gained-lost, "Win transitions inconsistent")
    return common, personal, gained, lost


def by_weapon(pairs, kit):
    return [(a, b) for a, b in pairs if b["requested_special"] == kit]


def by_route(pairs, route):
    return [(a, b) for a, b in pairs if a["strategy"] == route]


def same_seed_bounds(pairs):
    """Paired bootstrap, block by seed. Sampling three play styles does not triple the seeds."""
    chunks = defaultdict(list)
    for a, b in pairs:
        chunks[a["seed"]].append(b["won"] - a["won"])
    require(len({len(x) for x in chunks.values()}) == 1, "Different seed weights")
    rng = random.Random(7019)
    per_seed = [mean(values) for values in chunks.values()]
    n = len(per_seed)
    values = sorted(100 * sum(rng.choices(per_seed, k=n)) / n for _ in range(4000))
    return values[99], values[3899]


def weapon_cards(pairs):
    blocks = []
    for kit, device, sprite, color, unit, meaning in [
        (18, "赤隼", "FalconPierce", (255,118,82), "pierce", "命中后排"),
        (19, "双曜", "GeminiShockwave", (255,203,71), "shockwave", "冲击波落点"),
        (20, "潮汐", "TideEcho", (100,246,200), "echo", "第二道光环命中"),
    ]:
        series = by_weapon(pairs, kit)
        runs = [b for _, b in series]
        count = len(series)
        value = sum(b[unit+"_damage"] for b in runs)
        events = sum(b["shockwaves" if kit == 19 else unit+"_hits"] for b in runs)
        common, special, _, _ = score(series)
        reach = [sum(g[j]["zone"] == 4 for g in series) for j in (0, 1)]
        pct = 100 * value / sum(b["damage"] for b in runs)
        text = {
            18: f'有 {sum(b["pierce_hits"]==0 for b in runs)} 局没打到后排。命中次数的中位数为 {median(b["pierce_hits"] for b in runs):g}。',
            19: f'每个落点平均造成 {value/events:.2f} 点范围伤害。此数包括普通攻击本来会波及的敌人。',
            20: f'共安排 {nfmt(sum(b["echo_flights"] for b in runs))} 道追加光环。一道环可扫中多人，单独统计命中和伤害。',
        }[kit]
        blocks.append(f'''<article class="weapon">
<div class="sigil">{icon(sprite, color)}<span>{device}<b>{NAMES[kit]}</b></span></div>
<div class="number">{nfmt(events)} <small>次</small></div>
<p>{meaning}，合计占该组全局伤害的 <strong>{pct:.2f}%</strong>。</p>
<p class="fine">{text}</p>
<div class="ruler"><strong>通用与专属各 {count} 局</strong><span>通用</span><span>专属</span>
<span>进入首领房</span><b>{reach[0]}</b><b>{reach[1]}</b>
<span>最终通关</span><b>{common}</b><b>{special}</b></div>
</article>''')
    return "".join(blocks)


def summary_table(pairs, stage):
    rows = []
    room = 3 if stage == "late" else 2
    for route in ROUTES[stage]:
        series = by_route(pairs, route)
        common, personal, gain, loss = score(series)
        low, high = same_seed_bounds(series)
        cleared = [(a,b) for a,b in series if min(a["zone"],b["zone"]) > room]
        st = f"port{room}"
        delta = f"{mean(b[st]-a[st] for a,b in cleared):+.2f} 秒" if cleared else "无共同过关"
        rows.append(f'''<tr><td>{LABELS[route]}</td><td>{len(series)}</td><td>{common}</td>
<td>{personal}</td><td class="up">{gain}</td><td class="down">{loss}</td>
<td>{diff(personal-common)}</td><td>{delta} <small>({len(cleared)} 对)</small></td>
<td>{low:+.1f} 至 {high:+.1f}</td></tr>''')
    title = "第二关后" if stage == "late" else "第一关后"
    return f'''<div class="table-wrap" role="region" tabindex="0" aria-label="{title}选择的配对汇总">
<table><caption>{title}选专属 · 共 {nfmt(len(pairs))} 对，按操作方式分组</caption>
<thead><tr><th>打法</th><th>对数</th><th>通用胜</th><th>专属胜</th><th>转胜</th><th>转败</th><th>净胜差</th><th>第 {room} 关平均用时差</th><th>通关率差区间<br>百分点</th></tr></thead>
<tbody>{"".join(rows)}</tbody></table></div>'''


def opening_stats(pairs, route):
    per_seed = defaultdict(dict)
    for a, _ in by_route(pairs, route):
        per_seed[a["seed"]][a["opening"]] = a["port1"]
    records = list(per_seed.values())
    require(len(records) == 96 and all(set(r) == set(PROJECTILE) for r in records), "Opening coverage")
    return [(mean(r[k] for r in records),
             sum(r[k] < min(v for o, v in r.items() if o != k) for r in records)) for k in PROJECTILE]


def starting_table(pairs):
    rows = []
    for route, label in (("one_stamp", "赤隼"), ("gemini", "双曜"), ("tide", "潮汐")):
        points = opening_stats(pairs, route)
        cut = min(item[0] for item in points)
        cells = "".join(f'<td class="{"best" if value == cut else ""}">{value:.2f} 秒<small>{wins} 次最快</small></td>'
                        for value, wins in points)
        rows.append(f"<tr><td>{label}</td>{cells}</tr>")
    return '<table id="openings"><thead><tr><th>武器</th><th>分叉弹</th><th>大号弹</th><th>追踪弹</th></tr></thead><tbody>' + "".join(rows) + "</tbody></table>"


def compare_versions(pairs):
    rear = [b for _, b in by_weapon(pairs, 18)]
    total = len(rear)
    count = sum(g["pierce_hits"] for g in rear)
    pct = 100 * sum(g["pierce_damage"] for g in rear) / sum(g["damage"] for g in rear)
    zeros = sum(g["pierce_hits"] == 0 for g in rear)
    old = SNAPSHOT
    prior_pct = 100 * old["damage"]/old["all"]
    sec, wins = opening_stats(pairs, "tide")[-1]
    return f'''<div class="table-wrap" role="region" tabindex="0" aria-label="初版与当前版本">
<table><thead><tr><th>相同输入策略和编号</th><th>第一版 DirectA</th><th>四关版 DirectB</th></tr></thead><tbody>
<tr><td>赤隼贯穿没打到后排的局数</td><td>{old["zero"]} / {old["total"]}</td><td>{zeros} / {total}</td></tr>
<tr><td>赤隼贯穿命中后排的次数</td><td>{nfmt(old["rear"])}</td><td>{nfmt(count)}</td></tr>
<tr><td>赤隼后排实扣占全局伤害</td><td>{prior_pct:.2f}%</td><td>{pct:.2f}%</td></tr>
<tr><td>潮汐选追踪弹的首关平均用时</td><td>{old["firstSec"]:.2f} 秒</td><td>{sec:.2f} 秒</td></tr>
<tr><td>潮汐追踪弹的首关用时严格最短</td><td>{old["first"]} / {old["firstN"]}</td><td>{wins} / 96</td></tr>
</tbody></table></div>'''


def note_for(pairs, stage):
    end = reaching_boss(pairs)
    changed = sum(a["third_card"] != b["third_card"] for a, b in end)
    common3 = [(a, b) for a, b in end if a["third_card"] == b["third_card"]]
    a, b, _, _ = score(common3)
    name = "第二关" if stage == "late" else "第一关"
    return (f'<p>{name}后选专属的实验里，有 <strong>{nfmt(len(end))} 对</strong>都到了首领房。'
            f'其中 {nfmt(changed)} 对在第三关结束时拿了不同的卡。'
            f'剩下 {nfmt(len(common3))} 对的最后一张相同，通用路线通过 {a} 局，专属路线通过 {b} 局。</p>')


def pack(pairs, fields):
    return [[a["strategy"], a["opening"], a["seed"], [a[k] for k in fields], [b[k] for k in fields]]
            for a, b in pairs]


def build(files):
    groups = {}
    sha = {}
    for stage, filename in files.items():
        groups[stage], sha[stage] = read_pairs(filename, stage)
    a, b = groups["late"], groups["early"]
    payload = dict(sha=sha, fields=FIELDS, pairs=pack(a, FIELDS), early=pack(b, FIELDS), routes=ROUTES,
                   labels=LABELS, cards=NAMES)
    outcomes = sorted((score(by_route(a, k))[1] - score(by_route(a, k))[0], k) for k in ROUTES["late"])
    intro = []
    for _, route in (outcomes[-1], outcomes[0]):
        selected = by_route(a, route)
        base, spec, _, _ = score(selected)
        intro.append(f'采用「{LABELS[route]}」打法，同样 {len(selected)} 局，选通用通过 {base} 局，选{NAMES[specialize(route)]}通过 {spec} 局。')
    pilots = by_weapon(a, 18)
    reach = [sum(pair[i]["zone"] == 4 for pair in pilots) for i in (0,1)]
    regular, special, _, _ = score(pilots)
    changed = sum(1 for pair in reaching_boss(a) if pair[0]["third_card"] != pair[1]["third_card"])
    rnd = Counter(r["third_card"] for pair in a for r in pair if r["third_card"] >= 0)
    defense = sum(rnd[k] for k in DEFENSE)
    replacements = {
        "INTRO": "".join(intro), "WEAPONS": weapon_cards(a), "CARD_NOTES": note_for(a, "late")+note_for(b,"early"),
        "OPENING": starting_table(a), "LATE": summary_table(a,"late"), "EARLY": summary_table(b,"early"),
        "REVISIT": compare_versions(a),
        "SHA_LATE": sha["late"], "SHA_EARLY": sha["early"], "SHA_ORIGINAL": BASELINE,
        "REACH": f'两种赤隼打法合计，通用有 {reach[0]} 局进入首领房，专属有 {reach[1]} 局。最终通关分别为 {regular} 局和 {special} 局。'
                 f'先看进房次数，再看通关差，能分清风险出现在哪一关。',
        "OFFER": f'在第二关后做选择的实验里，两条路线合计做了 {nfmt(sum(rnd.values()))} 次第三关结算选择，实际拿到生存卡 {defense} 次。'
                 f'双方都到首领房时，最后一张有 {changed} 对不同。',
        "DATA": json.dumps(payload, separators=(",", ":"), ensure_ascii=False),
    }
    page = re.sub(r"%%([A-Z_]+)%%", lambda m: replacements[m[1]], PAGE_TEMPLATE)
    require("%%" not in page and "\ufffd" not in page and "undefined" not in page, "Template validation failed")
    return page


PAGE_TEMPLATE = r"""<!doctype html>
<html lang="zh-CN">
<head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>四关历史实验 · 夜班退货 · 武器专属</title>
<link rel="stylesheet" href="../site.css">
<style>
main{font-variant-numeric:tabular-nums}
.hero{padding:30px 0 12px}
h1{font-size:clamp(2rem,5vw,3.7rem);margin-bottom:.35em}
.hero .lead{max-width:45em}
.numbers{display:flex;gap:8px 35px;flex-wrap:wrap;margin:.4rem 0 1rem;padding:14px 0;border-block:1px solid var(--rule)}
.numbers b{font:800 1.5rem/1.3 var(--mono);color:var(--teal);margin-right:6px}
.numbers span{font-size:.95rem;align-items:baseline;display:flex}
.chip{font-size:.9rem;color:var(--teal);font-weight:bold}
small,.small,.fine{font-size:.88rem;line-height:1.65}
.fine{color:var(--grey)}
.row{display:flex;flex-wrap:wrap;gap:10px 14px;align-items:center}
.row h2{width:100%}
tr,th,td{font-variant-numeric:tabular-nums}
.table-wrap table{margin:10px 0 20px}
.table-wrap th,.table-wrap td{white-space:nowrap;min-width:unset;text-align:right;padding:10px 11px}
.table-wrap th:first-child,.table-wrap td:first-child{text-align:left}
.table-wrap td small{color:var(--grey)}
#openings{display:table;table-layout:fixed;text-align:center}
#openings th,#openings td{min-width:0;padding:10px 3px}
#openings td:first-child,#openings th:first-child{width:18%}
#openings small{display:block;font-weight:400;color:var(--grey)}
#openings .best{background:#dcf2e8;color:var(--teal);font-weight:800}
.weapons{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:14px;margin:24px 0}
.weapon{padding:0 18px 15px;background:var(--white);border:1px solid var(--rule);border-radius:4px;display:flex;flex-direction:column}
.sigil{background:#12213e;color:#fff4d6;display:flex;gap:16px;align-items:center;margin:0 -18px 14px;padding:14px 18px;font-size:.87rem;line-height:1.45;border-bottom:4px solid #ff7652}
.weapon:nth-child(2) .sigil{border-color:#ffcb47}.weapon:nth-child(3) .sigil{border-color:#64f6c8}
.sigil b{display:block;font-size:1.28rem;letter-spacing:.04em}
.sigil svg{width:51px;height:51px}
.number{font:800 2rem/1.4 var(--mono)}
.weapon p{margin-top:.25em;margin-bottom:1.05em}
.ruler{display:grid;margin-top:auto;grid-template-columns:minmax(0,1fr) 45px 45px;border-top:1px dashed #95aaa8;gap:3px;text-align:right;padding-top:12px;font-size:.84rem}
.ruler :nth-child(3n+1){text-align:left}
.ruler :nth-child(-n+3){color:var(--grey);font-weight:400}
.ruler b{font:700 1.1rem/1.45 var(--mono)}
.up{color:#00655a}.down{color:#9a3916}
#stage{gap:0;display:inline-flex;flex-wrap:wrap;background:#d9e3e4;padding:4px;border-radius:6px}
#stage button{font-weight:700;line-height:1.5;padding:10px 15px;border:none;background:transparent}
#stage [aria-pressed=true]{background:#132943;color:#fff4d6}
#explain{margin:12px 0 15px}
#examples{margin-bottom:14px;gap:8px}
#examples button{font-size:.87rem;padding:5px 10px}
#board{display:grid;grid-template-columns:minmax(0,1.06fr) minmax(0,.94fr);gap:18px;align-items:start}
#matrix{display:grid;grid-template-columns:minmax(0,1.65fr) repeat(3,minmax(0,1fr));gap:4px;line-height:1.4}
#matrix .axis,#matrix .route,#matrix button{display:flex;align-items:center;justify-content:center;text-align:center;font-size:.9rem}
#matrix .axis{background:var(--dark);color:#fff4d6;min-height:3em;padding:6px 1px}
#matrix .route{justify-content:flex-start;text-align:left;font-weight:bold;padding:.45em .65em;background:#e0e9ea}
#matrix button{font:700 1.35rem/1.35 var(--mono);flex-direction:column;gap:1px;padding:9px 2px;min-width:0;border-radius:3px;border:2px solid transparent}
#matrix button small{font-size:.73rem;line-height:1.25;font-weight:500;color:inherit}
#matrix button.pos{background:#d2eee0;color:#045849}
#matrix button.neg{background:#ffe1cb;color:#823b19}
#matrix button.even{background:#eaf1f0;color:var(--grey)}
#matrix button:hover{border-color:#39798a}
#matrix button[aria-pressed=true]{background:#12213e;color:#fff4d6;border-color:#12213e;box-shadow:inset 0 -4px 0 #64f6c8}
.legend{display:flex;gap:12px 20px;flex-wrap:wrap;font-size:.88rem;margin-top:13px}
#panel{padding:17px 19px 14px;background:var(--white);border:1px solid var(--rule);border-radius:5px}
#panel h3{margin:0 0 12px}
#title-note{color:var(--teal);font-weight:bold;font-size:.87rem}
#bars{margin:.5rem 0 1rem}
.bar{display:grid;grid-template-columns:3em 1fr 4.8em;gap:9px;align-items:center;font-size:.9rem}
.bar strong{text-align:right}.bar>span{display:block;height:1rem;background:#dfe8e8}
.bar b{display:block;height:100%;background:#567492}.bar+.bar b{background:var(--teal)}
#story{margin:0 0 .6rem;font-size:.95rem}
#mini{border-top:1px dashed #adbfbd;padding-top:.7em}
#mini p{margin-bottom:.45em}
#showcase{background:#e3eced;padding:18px;margin:22px 0 0;border-radius:6px}
#showcase label{font-size:.88rem;font-weight:bold;flex:1 1 145px;min-width:0}
#showcase select{display:block;width:100%;padding:8px 5px 8px 10px;line-height:1.6}
#showcase .row{align-items:flex-end;gap:9px}
#showcase .navs{display:flex;gap:7px}
#showcase .navs button{padding:6px 11px;font-size:.88rem}
#orderCount{margin:12px 0 0}
#details{margin:12px 0 1px;padding:17px 18px;background:#fcfdfb;border-radius:4px}
#details h3{margin:.2em 0 .6em}
#details .logrow{display:grid;grid-template-columns:minmax(0,.85fr) repeat(2,minmax(0,1fr));align-items:baseline;gap:6px 10px;padding:6px 8px;border-bottom:1px solid #d6e0de;font-size:.93rem}
.logrow>*{min-width:0}.logrow>:not(:first-child){text-align:right}
#details .logrow.key{background:#12213e;color:#fff4d6;font-weight:700}
#details .logrow.pick{background:#cff1e1;color:#064538;font-weight:bold}
#details .logrow.alt{background:#ffead8}
#details .logrow:last-child{border-bottom:none}
#details details{padding:8px;border:1px solid #d6e0de}
#details p{margin:.5rem 0;font-size:.9rem}
#details .head{font-weight:bold;color:#164d55}
#checksum,pre,code{overflow-wrap:anywhere}
#checksum{display:block}
pre{line-height:1.6}
@media(max-width:900px){
 #board{grid-template-columns:minmax(0,1fr)}.weapons{gap:9px}.ruler{grid-template-columns:minmax(0,1fr) 34px 34px}
}
@media(max-width:780px){
 .weapons{grid-template-columns:minmax(0,1fr)}.weapon{padding:0 16px 13px}.sigil{margin:0 -16px 9px;padding:10px 16px}
 .sigil span{display:flex;align-items:baseline;gap:12px}.sigil svg{width:34px;height:34px}.number{font-size:1.65rem}
 .ruler{grid-template-columns:minmax(0,1fr) 54px 54px}.weapon p{margin-top:.2em;margin-bottom:.5em}
 .numbers{gap:5px 18px}.numbers b{font-size:1.25rem}.numbers span{font-size:.86rem}
 .table-wrap table{display:table}.table-wrap td,.table-wrap th{padding:8px 10px}
 .hero{padding:7px 0}.hero h1{font-size:2.1rem}
}
@media(max-width:540px){
 #matrix{grid-template-columns:minmax(0,1.35fr) repeat(3,minmax(0,1fr));gap:3px}
 #matrix .axis,#matrix .route{font-size:.83rem}
 #matrix .route{padding:4px 5px}
 #matrix button{font-size:1.12rem}
 #matrix button small{font-size:.69rem}
 #stage{display:grid;grid-template-columns:1fr 1fr}
 #stage button{font-size:.9rem;padding:9px 3px}
 #details{padding:10px 6px}
 #details .logrow{padding:7px 4px;gap:4px;font-size:.84rem}
 #details .head{font-size:.87rem}
 #details details{padding:7px 3px}
 #showcase{padding:10px 8px}.numbers span{flex:1 1 110px}
 #showcase label{flex:1 1 calc(50% - 6px)}
 #showcase .navs{margin-top:2px}#showcase .navs button{min-height:41px}
 #examples button{font-size:.82rem}
 #panel{padding:12px}
 .bar{grid-template-columns:2.8em 1fr 4.5em}
}
@media print{#showcase,#board,#examples,#stage{display:none}.weapons{display:block}.weapon{break-inside:avoid}}
</style></head>
<body><main>
<nav><a href="../index.html">PIXEL SHIFT</a><a href="index.html">实机验收</a><a href="../03-design/perks.html">强化卡池</a><a href="play.html">试玩指南</a></nav>
<header class="hero">
<p class="eyebrow">05　/　四关版历史实验　·　DirectB　·　UE 5.9</p>
<h1>什么时候选武器专属？</h1>
<p class="note warn"><strong>本页保留四关版的历史数据。</strong> 这里用初版潮汐和四关流程，比较两轮专属调整，供后续改版参考。15 关与无尽模式应单独测试。当前规则请看<a href="play.html">试玩指南</a>。</p>
<p class="lead">第一波过后，两边拿相同的射击强化。到了第二关结算，一边选通用，另一边选武器专属。%%INTRO%%</p>
<div class="numbers"><span><b>1,152</b>对关二后选择</span><span><b>240</b>对关一后选择</span><span><b>2,784</b>局模拟</span><span><b>144</b>个不同编号</span></div>
<p class="fine">每一对使用相同编号、武器和输入策略。后续拿到的卡、走位和受击可能不同。以下结果只反映脚本路线，不能推算真人胜率。</p>
<div class="actions"><a href="#explorer">逐局对照 ↓</a><a href="#first">三种开局</a><a href="#summary">分组结果</a><a href="#versions">改动前后</a><a href="#method">复现方法</a></div></header>
<section id="explorer" aria-labelledby="try">
<h2 id="try">换一张卡，有几局会改变结局？</h2>
<div id="stage" role="group" aria-label="选择专属强化的时机">
<button id="late" type="button" aria-pressed="true">第二关后 · 1,152 对</button>
<button id="early" type="button" aria-pressed="false">第一关后 · 240 对</button>
</div>
<p id="explain"></p>
<div id="board"><div>
<div id="matrix" role="group" aria-label="按打法和首波强化挑选实验"></div>
<div class="legend"><b class="up">＋ 专属多通关</b><b class="down">− 专属少通关</b><span>0 次数相同</span></div>
<p class="small">选择一格，查看两条路线分别过了多少局。每格下方依次列出通用和专属的通关次数。</p>
<div id="examples" class="row"></div>
</div>
<div id="panel" aria-live="polite">
<p id="title-note"></p><h3 id="caption"></h3>
<div id="bars"></div><p id="story"></p><div id="mini" class="small"></div>
</div></div>
<section id="showcase" aria-label="逐局记录">
<div class="row">
<label>结局<select id="outcome">
<option value="all">全部</option><option value="gain">只看转胜</option><option value="loss">只看转败</option>
<option value="both">两边都通关</option><option value="neither">两边都失败</option>
</select></label>
<label>通用拿了什么<select id="replacement"></select></label>
<label>首领房<select id="last">
<option value="all">不限</option><option value="same">都到了，末张相同</option>
<option value="other">都到了，末张不同</option><option value="one">仅一方到达</option>
<option value="none">都没到</option></select></label>
<label>模拟编号<select id="order"></select></label>
<div class="navs"><button type="button" id="prev">上一对</button><button type="button" id="next">下一对</button>
<button id="resetFilters" type="button">清空筛选</button></div>
</div>
<p id="orderCount" class="fine" aria-live="polite"></p>
<div id="details"></div>
</section>
<noscript><p class="note">逐局筛选需要 JavaScript。下面的汇总表和改动对照可离线直接阅读。</p></noscript>
</section>
<section><h2>特效亮了，实际打到了多少？</h2>
<p>以下只统计第二关后选专属的一边。每张卡的次数含义不同，前两关的伤害计入全局分母。每次扣血最多计到敌人剩余生命。</p>
<div class="weapons">%%WEAPONS%%</div>
<p class="small">贯穿只算第二个敌人实际受到的伤害。冲击波按范围伤害登记，普通双曜本来就有溅射。双重光环只算延迟发出的第二道，已剔除分叉弹。三项占比都不能直接当成多拿这张卡的净增伤。</p>
<p class="note">%%REACH%% 需要再看进入首领房时的生命、距离和最后一张卡，才好判断是伤害不足还是承伤偏高。</p>
</section>
<section><h2 id="first">第一波刚过，选什么打得更快？</h2>
<p>同一把武器、同一编号分别拿三种开局，比较第一关两波合计用时。每列 96 局。更短的一项用浅绿底显示。每组只有严格领先时才计一次最快，平局不分胜负。</p>
%%OPENING%%
<p class="small">只取第二关后实验的通用一侧。赤隼两种脚本在第一关的行为相同，只保留谨慎换目标的一份。时长含尚未选卡的第一波。这里的转向与瞄准误差由脚本给定，实际操作时追踪弹能省多少瞄准动作，需要单独试玩。</p>
</section>
<section><h2 id="summary">通关变化和下一关节奏</h2>
<p>转胜是通用失败、专属通关。转败则相反。净胜差用转胜减去转败。用时只比较两边都打过紧接着那一关的记录，负数表示专属更快。括号内为用时对应的对数。</p>
%%LATE%%
%%EARLY%%
<p class="small">最后一列是按模拟编号分组、有放回抽样 4,000 次的经验 95% 区间，单位为百分点。每次抽到某个编号，保留它对应的全部开局。同一编号重复使用，不能按独立玩家数理解。多组对照未校正多重比较。点估计和区间只用于定位要复查的路线。</p>
%%CARD_NOTES%%
<p class="small">按是否到达首领房筛选会排除前面失败的局。只看这部分容易改变原始胜负比例。第一关和第二关实验使用不同编号、选择时机和脚本，不能直接相减来断定越早拿越好。</p>
</section>
<section><h2 id="versions">最初的贯穿和追踪，改完有什么变化？</h2>
<p>初版经常找不到后排，贯穿有时整局都没打到第二人。改动后，在命中前排时立即检查后排。潮汐的追踪也调整了转向方式，减少偏转时漏掉原来能扫中的敌人。</p>
%%REVISIT%%
<p class="fine">两版都用第二关后实验。贯穿取两种赤隼打法的专属侧，潮汐取通用侧第一关。两版之间的总变化可能包括多项改动，这里没有单独隔离某个参数。<a href="../03-design/direct-perks.html">查看设计依据</a>。</p>
</section>
<section><h2 id="method">复现方法和统计边界</h2>
<details><summary>控制器怎样移动和换目标？</summary>
<p>脚本每秒决策 30 次，使用实际战斗、选卡和碰撞规则。全部路线开启手动换弹逻辑，按整场固定武器作战。移动参数为每秒 263 厘米，瞄准偏差参数为 39，每轮最长模拟 320 秒。这里没有实际第三人称镜头、人物动画、鼠标反应或帧率测量。</p>
<ul>
<li><strong>赤隼 · 集中射击</strong> 跟随默认目标，不主动寻找第二人。</li>
<li><strong>赤隼 · 谨慎换目标</strong> 只在第三关，当前敌人只亮一格、附近五米有另一名可见且方向相近的敌人时尝试换目标。</li>
<li><strong>赤隼 · 频繁换目标</strong> 选卡之后，即便到了首领房，也会寻找另一个可见的敌人。</li>
<li><strong>赤隼 · 适时换目标</strong> 在第二、三关尝试。若原目标只亮一格，要求另一个敌人在它五米内。</li>
<li><strong>双曜和潮汐</strong> 跟随默认目标。潮汐会主动靠近，只有距离小于 11 米才开火。</li>
</ul>
<p>换目标还要求当前没有主弹在飞、没有在换弹、只有一名存活敌人头顶亮格，且该敌人未满三格、无法直接引爆击败。两边沿用相同决策规则，目标与走位随局面变化。</p>
</details>
<details><summary>每关怎么选卡？为什么末张会不同？</summary>
<p>第一波结束就选分叉弹、大号弹或追踪弹。之后不重抽，关末用自动发牌的真实候选，两边只在指定关末改用通用或专属。</p>
<p>第二关后选专属的实验使用 96 个编号，从 710001 开始、每次加 37。每个编号都跑三种开局和四条路线。第一关末按编号顺序轮换弹体、射击、生存三类。第二关末通用侧优先选弹体，若上一张已经按弹体选择则优先选射击。</p>
<p>第一关后选专属的实验使用 48 个编号。前 12 个从 16237 开始、每次加 101，后 36 个从 510109 开始、每次加 293。每个编号只分配一种开局，三种开局依次轮换。通用侧第一关后优先选射击，第二关后两边都优先选弹体。</p>
<p>第三关后两边都优先选生存。若候选里没有偏好类别，就选最左边的一张。已持有和已见过的卡会影响后续发牌。%%OFFER%%</p>
</details>
<details><summary>从 UE 5.9 导出并逐字节核验</summary>
<p>历史构建在完整项目根目录执行了前两条命令，调用 <code>PixelShift.Balance.Strategies</code> 并导出同目录的 <code>SpecialTrials.csv</code> 与 <code>Lineup.csv</code>。本页固定读取 <code>Saved/PixelShift/DirectB</code> 内归档的两份 CSV。现行引擎导出无法重现历史玩法，脚本会校验原始摘要并拒绝覆盖。</p>
<pre><code>.\Tools\PixelShift\Build.ps1 -Step Special
.\Tools\PixelShift\Build.ps1 -Step Lineup
python -X utf8 -B Tools/PixelShift/lineup.py --csv Saved/PixelShift/DirectB/Lineup.csv
python -X utf8 -B Tools/PixelShift/lineup.py --check</code></pre>
<p>脚本重新核对编号、首波选择、牌序、先后两边的前置关卡用时、计分和伤害拆分。检查模式会重新生成整页并逐字节比较。当前可玩版的逐场输入和实机结果另见<a href="build.html">独立包验收</a>。</p>
<p class="small" id="checksum">数据文件的 SHA-256</p>
<p class="small">Lineup.csv<br><code>%%SHA_LATE%%</code></p>
<p class="small">SpecialTrials.csv<br><code>%%SHA_EARLY%%</code></p>
<p class="small">DirectA 历史 Lineup.csv<br><code>%%SHA_ORIGINAL%%</code></p>
</details>
</section>
<footer><a href="index.html">实机验收</a><a href="../03-design/perks.html">选卡练习</a><a href="trials.html">720 局策略对照</a><a href="#">回到页首 ↑</a><span>夜班退货　/　强化对照</span></footer>
</main>
<script type="application/json" id="games">%%DATA%%</script>
<script>
(() => {
'use strict';
const $ = id => document.getElementById(id);
const db = JSON.parse($('games').textContent);
const mapRun = values => Object.fromEntries(db.fields.map((key,i)=>[key,values[i]]));
const parse = rows => rows.map(([route,opening,seed,a,b])=>({route,opening,seed,a:mapRun(a),b:mapRun(b)}));
const data={late:parse(db.pairs),early:parse(db.early)};
const card=n=>n===-1?'没有进入':db.cards[n];
const kit=r=>r==='gemini'?19:r==='tide'?20:18;
const status=({a,b})=>a.won?(b.won?'both':'loss'):(b.won?'gain':'neither');
const stageOf=({a,b})=>a.zone===4?(b.zone===4?(a.third_card===b.third_card?'same':'other'):'one'):(b.zone===4?'one':'none');
const total=(rows,f)=>rows.reduce((z,x)=>z+f(x),0);
const sign=n=>n>0?'+'+n:n<0?'−'+Math.abs(n):'0';
const result=r=>r.won?'通关':'止于第 '+r.zone+' 关';
const choices=['opening','first_card','second_card','third_card'];
const clear=el=>el.replaceChildren();
const opt=(el,value,text)=>{const o=document.createElement('option');o.value=value;o.textContent=text;el.append(o);};
const show=(id,markup)=>{$(id).innerHTML=markup;};
const stats=list=>{
 const a=total(list,r=>r.a.won), b=total(list,r=>r.b.won);
 const n=list.length, gain=list.filter(p=>status(p)==='gain').length, loss=list.filter(p=>status(p)==='loss').length;
 return {a,b,gain,loss,n,diff:b-a};
};
let stage,slot,groups,focus,filtered;
function groupsFor(section){
 const rows=data[section], result=[];
 for(const route of db.routes[section]){
  for(const opening of [15,16,17]){
   const part=rows.filter(r=>r.route===route&&r.opening===opening);
   result.push({route,opening,part,...stats(part)});
  }
 }
 return result;
}
function init(section){
 stage=section;slot=stage==='late'?2:1;
 for(const k of ['early','late']) $(k).setAttribute('aria-pressed',String(stage===k));
 const n=stage==='late'?96:16;
 $('explain').textContent='每格 '+n+' 对。横向看第一波选的卡，纵向看武器和打法。格子里的大数字表示选专属后，通关次数的变化。';
 groups=groupsFor(stage);
 const values=groups.map((g,i)=>
   (i%3===0?'<span class="route">'+db.labels[g.route]+'</span>':'')+
   '<button type="button" class="'+(g.diff>0?'pos':g.diff<0?'neg':'even')+'" aria-label="'+db.labels[g.route]+'，'+card(g.opening)+'，通用 '+g.a+' 胜，专属 '+g.b+' 胜" aria-pressed="false" data-index="'+i+'">'+sign(g.diff)+'<small>'+g.a+' → '+g.b+'</small></button>').join('');
 show('matrix',['打法 / 开局',15,16,17].map(k=>'<b class="axis">'+(typeof k==='number'?card(k):k)+'</b>').join('')+values);
 for(const button of $('matrix').querySelectorAll('button')) button.onclick=()=>choose(+button.dataset.index);
 const best=groups.reduce((x,y)=>x.diff>=y.diff?x:y);
 const worst=groups.reduce((x,y)=>x.diff<=y.diff?x:y);
 show('examples','<button type="button">通关增加最多的一组</button><button type="button">通关减少最多的一组</button>');
 $('examples').querySelectorAll('button').forEach((el,i)=>el.onclick=()=>choose(groups.indexOf(i?worst:best)));
 choose(groups.indexOf(best));
}
function choose(index){
 focus=groups[index];
 for(const b of $('matrix').querySelectorAll('button')) b.setAttribute('aria-pressed',String(+b.dataset.index===index));
 const {a,b,gain,loss,n,route,opening,part}=focus;
 $('title-note').textContent='第 '+slot+' 关后选择 · '+n+' 对';
 $('caption').textContent=db.labels[route]+' × '+card(opening);
 const line=(title,count)=>'<div class="bar"><span>'+title+'</span><span><b style="width:'+count/n*100+'%"></b></span><strong>'+count+' / '+n+'</strong></div>';
 show('bars',line('通用',a)+line('专属',b));
 const both=part.filter(p=>p.a.won&&p.b.won);
 const diff=both.length?total(both,p=>p.b.seconds-p.a.seconds)/both.length:0;
 const msg=both.length?'两边都通关的 '+both.length+' 对里，专属平均'+(Math.abs(diff)<.005?'用时相同。':(diff<0?'快 ':'慢 ')+Math.abs(diff).toFixed(2)+' 秒。'):'本组没有双方都通关的记录。';
 show('story','改拿<strong>'+card(kit(route))+'</strong>，<b class="up">'+gain+' 对转胜</b>，<b class="down">'+loss+' 对转败</b>。'+msg);
 const k=choices[slot],cards=Array.from(new Set(part.map(r=>r.a[k]))).sort((l,r)=>l-r);
 clear($('replacement'));opt($('replacement'),'all','全部通用卡');
 const chips=cards.map(id=>{
  const group=part.filter(r=>r.a[k]===id), c=stats(group);
  opt($('replacement'),id,card(id)+' · '+c.n+' 对');
  return '<p><b>'+card(id)+'</b>　'+c.n+' 对中，通用 '+c.a+' 胜，专属 '+c.b+' 胜。</p>';
 });
 show('mini',chips.join(''));
 reset();
}
function reset(){
 for(const id of ['outcome','last','replacement']) $(id).value='all';
 filter();
}
function filter(){
 const fit=(k,v)=>$(k).value==='all'||$(k).value===String(v);
 filtered=focus.part.filter(p=>fit('outcome',status(p))&&fit('last',stageOf(p))&&fit('replacement',p.a[choices[slot]]));
 const sel=$('order');clear(sel);
 for(const p of filtered)opt(sel,p.seed,p.seed);
 sel.disabled=!filtered.length;
 $('prev').disabled=$('next').disabled=filtered.length<2;
 $('orderCount').textContent='符合筛选的记录有 '+filtered.length+' / '+focus.n+' 对。上方汇总保留整格数据。';
 if (filtered.length){sel.value=filtered[0].seed;showPair();}
 else show('details','<p>没有符合条件的记录。清空筛选可以查看本组全部编号。</p>');
}
function showPair(){
 const pair=filtered.find(p=>String(p.seed)===$('order').value);
 if(!pair)return;
 const {a,b,seed,opening,route}=pair;
 const outcome={both:'两边都通关',neither:'两边都失败',gain:'专属转胜',loss:'专属转败'}[status(pair)];
 const row=(text,x,y,t='')=>'<div class="logrow '+t+'"><span>'+text+'</span><span>'+x+'</span><span>'+y+'</span></div>';
 const metric=(label,field,fn=v=>v)=>row(label,fn(a[field]),fn(b[field]));
 const decimal=x=>x.toFixed(1), sec=x=>x.toFixed(2)+' 秒';
 let s='<p class="head">'+db.labels[route]+'　·　'+card(opening)+'</p><h3>编号 '+seed+'　'+outcome+'</h3>';
 s+=row('选择时机','通用路线','专属路线','key')+row('第一波后',card(opening),card(opening));
 for(let i=1;i<=3;i++){
  const k=choices[i],m=a[k],n=b[k];
  s+=row('第 '+i+' 关后',card(m),card(n),i===slot?'pick':m!==n?'alt':'');
 }
 s+=row('本局结果',result(a),result(b),'key');
 for(let i=1;i<=4;i++){
  const duration=x=>i>x.zone?'未到达':sec(x['port'+i])+(!x.won&&x.zone===i?' 失败':'');
  s+=row('第 '+i+' 关',duration(a),duration(b));
 }
 s+=metric('总时长','seconds',sec)+metric('剩余生命','hp',decimal)+metric('受击次数','taken')+metric('击败敌人','kills')+metric('得分','score');
 const counter=kit(route);
 if(counter===18)s+=metric('命中后排','pierce_hits')+metric('后排伤害','pierce_damage',decimal);
 if(counter===19)s+=metric('冲击波落点','shockwaves')+metric('冲击波伤害','shockwave_damage',decimal);
 if(counter===20)s+=metric('追加光环排入','echo_flights')+metric('追加环命中','echo_hits')+metric('追加环伤害','echo_damage',decimal);
 s+=metric('全局伤害','damage',decimal);
 s+='<details><summary>弹体、命中和换弹明细</summary>'+row('整局合计','通用路线','专属路线','key');
 const device=['falcon','gemini','tide'][counter-18];
 s+=metric('开火次数',device)+metric('发出分叉弹','split_flights')+metric('分叉弹命中','split_hits')+metric('分叉弹伤害','split_damage',decimal)+metric('放大弹体','heavy_flights')+metric('实际转向步数','seeking_turns')+metric('转向后命中','seeking_hits')+metric('引爆次数','returns')+metric('提前引爆','early')+metric('多目标引爆','batch')+metric('快速换弹','quick');
 s+='<p class="small">放大数可包含副弹。转向按模拟子步计数。一个光环可能扫到多名敌人，所以命中次数可能大于发出数。失败局的时长只计到失败时。</p></details>';
 show('details',s);
}
$('early').onclick=()=>init('early'); $('late').onclick=()=>init('late');
$('resetFilters').onclick=reset;
for(const k of ['outcome','replacement','last']) $(k).onchange=filter;
$('order').onchange=showPair;
for(const [k,step] of [['prev',-1],['next',1]]) $(k).onclick=()=>{
 if(!filtered.length)return;
 const p=$('order');p.selectedIndex=(p.selectedIndex+step+filtered.length)%filtered.length;showPair();
};
init('late');
})();
</script></body></html>
"""


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--csv", type=Path, default=ROOT / "Saved/PixelShift/DirectB/Lineup.csv")
    cli.add_argument("--check", action="store_true")
    args = cli.parse_args()
    files = {"late": args.csv, "early": args.csv.with_name("SpecialTrials.csv")}
    page = build(files).encode("utf-8")
    if args.check:
        require(PAGE.is_file() and PAGE.read_bytes() == page, "Stale or altered DirectB report")
    else:
        PAGE.write_bytes(page)
    print(f"Verified 1,152 late pairs and 240 early pairs. Report SHA-256 {hashlib.sha256(page).hexdigest()}")


if __name__ == "__main__":
    main()
