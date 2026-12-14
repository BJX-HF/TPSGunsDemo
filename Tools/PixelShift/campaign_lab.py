"""Validate the 15-room Pixel Shift campaign experiments and build an offline report.

python -X utf8 -B Tools/PixelShift/campaign_lab.py --round DirectC
python -X utf8 -B Tools/PixelShift/campaign_lab.py --round DirectD --base DirectC
python -X utf8 -B Tools/PixelShift/campaign_lab.py --check

No Unreal launch, network or Python packages are needed. For a check without
explicit versions the version pair is read from the output's provenance tag.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import math
import re
import statistics
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SAVED = ROOT / "Saved" / "PixelShift"
REPORT = ROOT / "Docs" / "PixelShift" / "05-qa" / "campaign-lab.html"

# Experiment contracts in ShiftTests.cpp :: FShiftTrials and DirectTrialFields.
QUICK = tuple(16237 + 101*i for i in range(12))
VERIFY = tuple(510109 + 293*i for i in range(36))
BASE_SEEDS = QUICK + VERIFY
LATE_SEEDS = tuple(710001 + 37*i for i in range(96))
OPENINGS = (15, 16, 17)
BOSSES = (5, 10, 15)
BOSS_HP = (2600, 3900, 5600)
ACTS = "初夜港区 空运港 潮电港".split()
ROOMS = "仓库前院 冷藏仓库 货运月台 分拣前场 退货闸口 低温库区 装卸平台 转运前院 霜冻库房 复检闸口 重货月台 发运广场 深冷仓库 末班月台 退货总闸".split()
PORTS = tuple(f"port{i}" for i in range(1, 16))
PICKS = ("first_card", "second_card", "third_card")
EFFECT = {15, 16, 17, 21, 22}
DAMAGE = {5, 7, 24, 25}
DEFENSE = {8, 10, 11, 23, 26}
GROUPS = (EFFECT, DAMAGE, DEFENSE)
ORDINARY = EFFECT | DAMAGE | DEFENSE
NAMES = {
    -1: "未到达", 5: "近距增伤", 7: "快速连射", 8: "过关护盾",
    10: "生命提升", 11: "伤害减免", 15: "分叉弹", 16: "大号弹",
    17: "追踪弹", 18: "贯穿弹", 19: "冲击波", 20: "持久风暴",
    21: "连锁闪电", 22: "击杀爆炸", 23: "屏障", 24: "火力提升",
    25: "弱点增伤", 26: "过关修补",
}
TOOLS = ("赤隼", "双曜", "潮汐")
SHOTS = ("falcon", "gemini", "tide")
TRIGGERS = ("pierce_hits", "shockwaves", "storms")
BONUS = ("pierce_damage", "shockwave_damage", "storm_damage")
CASES = {
    "recall": "赤隼 · 主动引爆", "wait": "赤隼 · 打空换弹", "falcon_pairs": "赤隼 · 频繁转火",
    "express": "赤隼 · 每关挑战", "steady": "赤隼 · 快移低误差", "learning": "赤隼 · 慢移高误差",
    "gemini": "双曜 · 主动引爆", "gemini_wait": "双曜 · 打空换弹", "gemini_queue": "双曜 · 先打一发",
    "gemini_boss_first": "双曜 · 首领优先", "gemini_fast": "双曜 · 快移",
    "tide": "潮汐 · 常规", "tide_boss_first": "潮汐 · 首领优先", "tide_clusters": "潮汐 · 瞄准密集处",
    "tide_fast": "潮汐 · 快移",
}
PROFILES = {
    **CASES,
    "one_stamp": "赤隼 · 近邻转火",
    "retarget": "赤隼 · 频繁转火",
    "opportunity": "赤隼 · 前期转火",
}
CONTRACT = {
    "Trials": (QUICK, tuple(CASES), "短样本"),
    "Validation": (VERIFY, tuple(CASES), "独立局号验证"),
    "SpecialTrials": (BASE_SEEDS, ("recall", "opportunity", "retarget", "gemini", "tide"), "第一关后拿专属"),
    "Lineup": (LATE_SEEDS, ("one_stamp", "retarget", "gemini", "tide"), "第二关后拿专属"),
    "Dispatch": (BASE_SEEDS, ("plain", "express", "red_first", "pair_first"), "第三关可选挑战"),
}
PAIRED = ("SpecialTrials", "Lineup")
BASE_FIELDS = (
    "strategy seed won lost zone seconds hp taken kills score early batch coverage stamps damage "
    "port1 port2 port3 port4 quick falcon gemini tide coin_hits criticals".split()
)
DISPATCH_FIELDS = (
    "strategy seed won zone seconds port1 port2 port3 port4 hp hurt score paired clears paid multi returns quick".split()
)
SPECIAL_FIELDS = "special_stamps special_bursts special_damage returns returned special_posts".split()
COMMON_FIELDS = (
    "opening split_flights heavy_flights seeking_turns pierce_hits shockwaves echo_flights "
    "secondary_hits seeking_hits pierce_damage shockwave_damage secondary_damage split_hits split_damage "
    "echo_hits echo_damage boss_kills vortex_shots vortex_hits vortex_damage storms storm_damage slow_hits "
    "arc_hits arc_damage burst_hits burst_damage blocked_hits shock_direct_damage".split()
)
EXTRA = (
    "vortex_first_hits vortex_first_damage vortex_ticks vortex_tick_damage guided_cores "
    "boss_damage boss_core_hits boss_core_damage".split()
)
DECIMALS = {"seconds", "hp", "damage", "stamps", *PORTS}
LEGACY = "echo_flights echo_hits echo_damage special_posts special_stamps special_bursts special_damage".split()
Row = dict[str, str | int | float]


def check(ok, why):
    if not ok:
        raise ValueError(why)


def equipment(profile: str) -> int:
    return 2 if profile.startswith("tide") else 1 if profile.startswith("gemini") else 0


def header(name: str) -> list[str]:
    keys = list(DISPATCH_FIELDS if name == "Dispatch" else BASE_FIELDS)
    if name in PAIRED:
        keys.append("requested_special")
    keys.extend(PICKS)
    if name in PAIRED:
        keys.extend(SPECIAL_FIELDS)
    return keys + COMMON_FIELDS + list(PORTS[4:])


def identity(r: Row):
    return r["strategy"], r["seed"], r["opening"], r.get("requested_special", -1)


def canonical(name: str) -> list[tuple]:
    seeds, routes, _ = CONTRACT[name]
    expected = []
    for route in routes:
        for i, seed in enumerate(seeds):
            for opening in OPENINGS if name == "Lineup" else [OPENINGS[i % 3]]:
                expected.append((route, seed, opening, -1))
                if name in PAIRED:
                    expected.append((route, seed, opening, 18+equipment(route)))
    return expected


def read_row(keys, values, name, detail, site) -> Row:
    check(len(keys) == len(values), f"{site} wrong column count")
    r: Row = {}
    for k, v in zip(keys, values):
        if k == "strategy":
            r[k] = v
            continue
        x = float(v) if k.endswith("_damage") or k in DECIMALS else int(v)
        check(math.isfinite(x) and (x >= 0 or ((k in PICKS or k == "requested_special") and x == -1)),
              f"{site} bad {k}={v}")
        r[k] = x

    def valid(condition, note):
        check(condition, f"{site} {note}")

    z = r["zone"]
    won = r["won"]
    valid(1 <= z <= 15 and won in (0, 1), "unknown outcome or room")
    if name == "Dispatch":
        # This table omits lost. Its producer asserts WonOrLost. A row without
        # victory or death is retained separately if a future generator times out.
        r["lost"] = int(not won and r["hp"] == 0)
    valid(r["lost"] in (0, 1) and won + r["lost"] <= 1, "conflicting end states")
    valid((r["hp"] == 0) == bool(r["lost"]), "HP does not match end state")
    r["timeout"] = int(not (won or r["lost"]))
    valid(not won or z == 15, "victory outside room 15")
    valid(r["boss_kills"] == sum(b < z for b in BOSSES) + won, "boss count differs from progress")
    valid(r["opening"] in OPENINGS, "missing first-wave choice")
    for i, k in enumerate(PICKS, 1):
        valid((r[k] != -1) == (z > i), f"unexpected pick for clear {i}")
        if r[k] != -1:
            valid(r[k] in ORDINARY or (r[k] == r.get("requested_special", -1) and
                  i == (1 if name == "SpecialTrials" else 2)), f"invalid pick {r[k]} at clear {i}")
    valid(all((r[k] > 0) == (i <= z) for i, k in enumerate(PORTS, 1)), "missing or out-of-order room time")
    # Separate accumulation in 32-bit floats plus 2- and 3-digit CSV rounding.
    valid(abs(sum(r[k] for k in PORTS) - r["seconds"]) < .09 + .00045*r["seconds"],
          "room times do not add up")
    valid(not any(r.get(k, 0) for k in LEGACY), "legacy event recorded")
    valid(r["secondary_hits"] == r["split_hits"] and r["secondary_damage"] == r["split_damage"],
          "secondary effects were not produced by split shots")
    valid(r["split_flights"] % 2 == 0 and (r["seeking_turns"] or not r["seeking_hits"]),
          "bad split/seeking counter")
    valid(r["storm_damage"] <= r["vortex_damage"] + .1, "extension exceeds total vortex damage")
    for count, dmg in zip((*TRIGGERS, "split_hits", "arc_hits", "burst_hits", "vortex_hits", "shockwaves"),
                          (*BONUS, "split_damage", "arc_damage", "burst_damage", "vortex_damage", "shock_direct_damage")):
        valid(r[count] or not r[dmg], f"{dmg} without {count}")
    valid(r[{15: "split_flights", 16: "heavy_flights", 17: "seeking_turns"}[r["opening"]]] > 0,
          "no matching projectile action")
    tool = equipment(r["strategy"])
    if detail:
        valid(r["vortex_first_hits"] + r["vortex_ticks"] == r["vortex_hits"], "missing initial or ongoing hits")
        valid(abs(r["vortex_first_damage"]+r["vortex_tick_damage"]-r["vortex_damage"]) < .16,
              "vortex damage mismatch")
        valid(r["guided_cores"] <= r["vortex_first_hits"], "guided core count")
        valid(r["boss_core_damage"] <= r["boss_damage"]+.1, "boss weak-point damage")
        cleared = sum(hp for room, hp in zip(BOSSES, BOSS_HP) if room < z or (room == z and won))
        allowed = BOSS_HP[BOSSES.index(z)] if z in BOSSES and not won else 0
        valid(cleared-1 <= r["boss_damage"] <= cleared+allowed+1, "boss health ledger")
    if name != "Dispatch":
        shots = r[SHOTS[tool]]
        valid(shots > 0 and sum(r[k] for k in SHOTS) == shots, "more than one weapon used")
        valid(r["vortex_shots"] == r["tide"] and r["vortex_damage"] <= r["damage"] + 1, "water totals")
        valid(r["split_flights"] <= shots*2 and r["heavy_flights"] <= shots + r["split_flights"], "projectile counts")
        if detail:
            valid(max(r["boss_core_hits"], r["guided_cores"]) <= r["criticals"] and
                  r["boss_damage"] <= r["damage"] + 1, "critical counts or boss damage")
        points = r["score"] - (r["kills"]*100 + r["boss_kills"]*1900)
        expected = 500 * max(0, z + won - 2) if r["strategy"] == "express" else 0
        valid(points == expected or (expected >= 1000 and points == expected-200), "unexplained points")
        if tool == 2:
            valid(not r["stamps"] and not r.get("returns", 0), "Tide cannot detonate")
        for i, key in enumerate(TRIGGERS):
            limit = shots if i+18 in (r["first_card"], r["second_card"]) and tool == i else 0
            valid(r[key] <= limit, f"{key} without equipped perk")
        valid(sum(r[k] for k in BONUS)+r["shock_direct_damage"] <= r["damage"]+1, "bonus exceeds total damage")
    else:
        valid(not r["vortex_shots"] and not sum(r[k] for k in TRIGGERS), "unexpected challenge weapon or perk")
        requested = r["strategy"] != "plain"
        valid(r["paired"] in (0, 1) and r["paired"] <= int(requested), "challenge condition")
        valid(r["clears"] == int(requested and z > 3), "challenge completion")
        valid(r["paid"] == r["clears"] * (300 + 200*r["paired"]), "challenge points")
    return r


@dataclass
class Experiment:
    label: str
    sources: list
    tables: dict[str, list[Row]]
    detail: bool


def audit(label: str, source: Path = SAVED) -> Experiment:
    check(re.fullmatch(r"[A-Za-z0-9_-]{1,48}", label), f"Invalid folder {label!r}")
    tables, sources, formats = {}, [], set()
    for name, (seeds, profiles, _) in CONTRACT.items():
        p = source / label / f"{name}.csv"
        data = p.read_bytes()
        records = csv.reader(io.StringIO(data.decode("utf-8-sig"), newline=""), strict=True)
        keys = next(records)
        prefix = header(name)
        check(keys == prefix or keys == prefix + EXTRA, f"{p} has an incompatible campaign schema")
        detail = keys != prefix
        formats.add(detail)
        ordered = canonical(name)
        table = [read_row(keys, v, name, detail, f"{label}/{name}:{i}") for i, v in enumerate(records, 2)]
        indexed = {identity(r):r for r in table}
        check(len(indexed) == len(table) == len(ordered), f"Duplicate or missing {name} records")
        check(set(indexed) == set(ordered), f"Wrong route, seed, first-wave pick or treatment in {name}")
        tables[name] = [indexed[q] for q in ordered]
        sources.append([name, len(table), len(seeds), len(profiles), hashlib.sha256(data).hexdigest()])
        if name in PAIRED:
            early = name == "SpecialTrials"
            for original, changed in zip(tables[name][::2], tables[name][1::2]):
                site = str(identity(changed))
                aligned = ("port1",) if early else ("port1", "port2", "first_card")
                check(all(original[k] == changed[k] for k in aligned), f"{site} inconsistent pre-draft controls")
                key = "first_card" if early else "second_card"
                check((original[key] == -1 and changed[key] == -1) or
                      (original[key] in ORDINARY and changed[key] == changed["requested_special"]),
                      f"{site} mismatched treatment")
                if original[key] == -1:
                    check(all(original[k] == changed[k] for k in original if k != "requested_special"),
                          f"{site} pair differed before draft")
                if not early:
                    group = LATE_SEEDS.index(original["seed"]) % 3
                    check(original["first_card"] in GROUPS[group], f"{site} inconsistent first choice class")
        if name == "Dispatch":
            by_seed = defaultdict(list)
            for r in table:
                by_seed[r["seed"]].append(r)
            for seed, rows in by_seed.items():
                for k in ("port1", "port2", "first_card", "second_card", "opening"):
                    check(len({r[k] for r in rows}) == 1, f"Early route mismatch in {name}/{seed}/{k}")
    check(len(formats) == 1, "Mixed CSV revisions in the same experiment")
    check(sum(map(len,tables.values())) == 3696, "Expected 3696 records")
    # The plain challenge and three early-pick baselines reuse a single reference
    # policy. Never count these duplicates as additional independent evidence.
    refs = {(r["strategy"], r["seed"]):r for name in ("Trials", "Validation") for r in tables[name]}
    duplicate_controls = 0
    for name in ("SpecialTrials", "Dispatch"):
        for r in tables[name]:
            code = r["strategy"]
            if name == "Dispatch":
                if code != "plain":
                    continue
                code = "recall"
            elif code not in ("recall", "gemini", "tide") or r["requested_special"] != -1:
                continue
            ref = refs[code, r["seed"]]
            for k in (set(r) & set(ref)) - {"strategy"}:
                check(r[k] == ref[k], f"Control mismatch {name}/{code}/{r['seed']}/{k}")
            if name == "Dispatch":
                check(r["hurt"] == ref["taken"] and r["multi"] == ref["batch"], "renamed fields mismatch")
            duplicate_controls += 1
    check(duplicate_controls == 192, "Expected 192 repeated control rows")
    return Experiment(label, sources, tables, formats.pop())


def attributes(r: Row) -> list:
    """Store only compact per-row values used by the local controls."""
    w = equipment(r["strategy"])
    damage = r[BONUS[w]] + (r["shock_direct_damage"] if w == 1 else 0)
    return [
        r["strategy"], r["seed"], r["opening"], r.get("requested_special",-1),
        r["won"], r["lost"], r["zone"], round(r["seconds"], 3), r["hp"],
        r["taken"], r["boss_kills"], r["score"], *(r[k] for k in PICKS),
        r[TRIGGERS[w]], round(damage,1), r["damage"], r["shock_direct_damage"], r[SHOTS[w]],
        *(r[k] for k in PORTS[:r["zone"]]),
    ]


def water_metrics(exp: Experiment) -> dict:
    """Read only Lineup's no-special Tide controls for opening comparisons."""
    water = {}
    for card in (0, *OPENINGS):
        rows = [r for r in exp.tables["Lineup"] if r["requested_special"] == -1
                and r["strategy"] == "tide" and (card == 0 or card == r["opening"])]
        keys = "won vortex_shots vortex_damage vortex_hits slow_hits damage".split()
        if exp.detail:
            keys += EXTRA
        water[card] = {k:round(sum(r[k] for r in rows), 1) for k in keys}
    return water


def export_data(exp: Experiment) -> dict:
    data = {
        "label":exp.label, "water":water_metrics(exp), "detail":exp.detail,
        "quick":[attributes(r) for r in exp.tables["Trials"]],
        "verify":[attributes(r) for r in exp.tables["Validation"]],
    }
    for key, name in (("late", "Lineup"), ("early", "SpecialTrials")):
        table = exp.tables[name]
        data[key] = [[attributes(a), attributes(b)] for a,b in zip(table[::2],table[1::2])]
    return data


def dispatch_table(exp: Experiment) -> str:
    rows = []
    labels = ["不接挑战", "接挑战，按常规打", "优先击败红蜂", "先打红蜂，再转火"]
    for i, key in enumerate(CONTRACT["Dispatch"][1]):
        group = [r for r in exp.tables["Dispatch"] if r["strategy"] == key]
        n = len(group)
        arrived = sum(r["zone"]>=3 for r in group)
        paired = sum(r["paired"] for r in group)
        five = sum(r["paid"]==500 for r in group)
        completed = sum(r["zone"]>3 for r in group)
        won = sum(r["won"] for r in group)
        total = sum(r["paid"] for r in group)
        cells = [
            f'{completed}/{arrived}', paired if i else "—", five if i else "—",
            f"{total/n:.1f}", f"{won}/{n}", sum(r["lost"] for r in group), sum(r["timeout"] for r in group),
        ]
        rows.append(f'<tr><th scope="row">{labels[i]}</th>' + ''.join(f'<td>{v}</td>' for v in cells) + '</tr>')
    return '\n'.join(rows)


def provenance(experiments: list[Experiment]) -> str:
    lines = []
    for e in experiments:
        rows = []
        for name, records, seeds, routes, digest in e.sources:
            rows.append(f'<tr><th scope="row">{name}.csv<small>{CONTRACT[name][2]}</small></th>'
                        f'<td>{records:,}</td><td>{seeds}</td><td>{routes}</td><td><code>{digest}</code></td></tr>')
        lines.append(f'<h3>{e.label} · <code>Saved/PixelShift/{e.label}</code></h3>'
                     '<div class="scroll"><table class="proof"><thead><tr><th>文件</th><th>行数</th>'
                     '<th>局号</th><th>打法</th><th>SHA-256</th></tr></thead><tbody>'
                     + ''.join(rows) + '</tbody></table></div>')
    return ''.join(lines)


def top_summary(exp: Experiment) -> str:
    table = exp.tables["Lineup"]
    lines = []
    for code in ("one_stamp", "gemini", "tide"):
        tool = equipment(code)
        plain = [r for r in table if r["strategy"]==code and r["requested_special"]==-1]
        per_card = []
        for n in OPENINGS:
            rows = [r for r in plain if r["opening"]==n]
            per_card.append((NAMES[n],sum(r["won"] for r in rows),len(rows)))
        wins = sum(v for _,v,_ in per_card)
        high = max(v for _,v,_ in per_card)
        buttons = []
        for n,(pick, count, total) in zip(OPENINGS,per_card):
            bright = ' class="strong"' if count == high else ''
            buttons.append(f'<button type="button"{bright} data-go="{code}" data-pick="{n}" '
                           f'aria-label="查看{TOOLS[tool]}{pick}，通关 {count} 局，共 {total} 局">'
                           f'<span>{pick}</span><b>{count}<small> / {total}</small></b></button>')
        mode = "近邻转火" if code == "one_stamp" else "常规"
        lines.append(f'<article class="tool t{tool}"><header><b>{TOOLS[tool]}</b>'
                     f'<span>{mode} · 通用</span></header><div class="big">{wins}'
                     f'<span> / {len(plain)} 局通关</span></div><div class="picks">{"".join(buttons)}</div></article>')
    return ''.join(lines)


def headline(exp: Experiment) -> str:
    rows = [r for r in exp.tables["Lineup"] if r["strategy"] in ("one_stamp", "gemini", "tide")
            and r["requested_special"] == -1]
    counts = Counter(r["zone"] for r in rows if r["lost"])
    if not counts:
        return "这组三种常规路线均未记录战败，请继续检查首领战用时和未结算样本。"
    room, failures = counts.most_common(1)[0]
    reached = sum(r["zone"]>=room for r in rows)
    longer = [r["seconds"] for r in rows if r["won"]]
    pace = (f'通关局的战斗时长中位数为 {statistics.median(longer)/60:.1f} 分钟。' if longer else "")
    return (f'下面三条通用路线合计在第 {room} 关「{ROOMS[room-1]}」战败最多。'
            f'{reached} 局到达，{failures} 局止步，占 {failures/reached:.1%}。{pace}')


def revision_summary(current: Experiment, previous: Experiment | None) -> str:
    if previous is None:
        return (f"当前为 {current.label} 单版记录。选择首波强化，可查看第一场首领战和最终通关人数。"
                "后续版本用相同局号重跑后，这里会显示胜负变化。")
    old, new = previous.tables["Lineup"], current.tables["Lineup"]
    check(list(map(identity, old)) == list(map(identity, new)), "Unmatched revision controls")
    changes = []
    for s in ("one_stamp", "retarget", "gemini", "tide"):
        matches = [(a,b) for a,b in zip(old,new) if a["strategy"]==s]
        changed = sum(any(x != b[k] for k,x in a.items() if k in b) for a,b in matches)
        changes.append(f'{PROFILES[s]} {changed}/{len(matches)}')
    return (f"按打法、局号、首波和计划专属逐行匹配 {previous.label} 与 {current.label}。"
            f"第二关后选牌实验中，公共字段出现变化的局数为{'，'.join(changes)}。"
            "单局的走位和后续选卡可能随战况改变。")


PAGE = """<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="campaign-rounds" content="@@VERSIONS@@">
<title>15 关战役实测 · 局号对照与掉队分布 · 夜班退货</title>
<link rel="stylesheet" href="../site.css">
<style>
:root{--navy:#10233c;--mint:#78ecc7;--sky:#87d7f1;--sand:#ffe2ab;--faint:#e0eae9}
main{font-variant-numeric:tabular-nums}
h1{font-size:clamp(2rem,5vw,3.7rem)}
header.intro{padding-top:0}.intro .lead{max-width:50em}
.counts{display:flex;gap:6px 26px;flex-wrap:wrap;padding:12px 0;border-block:1px solid var(--rule)}
.counts span{display:flex;align-items:baseline;gap:6px;font-size:.9rem}
.counts b,.big,.score b{font:800 1.65rem/1.3 var(--mono);color:var(--teal)}
.tools{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:14px;margin:23px 0 13px}
.tool{background:var(--white);border:1px solid var(--rule);border-radius:5px;overflow:hidden}
.tool header{display:flex;gap:12px;align-items:center;background:var(--navy);color:white;padding:12px 16px;border-bottom:4px solid var(--color)}
.tool header b{font-size:1.3rem;color:var(--color)}
.tool header span{font-size:.88rem}
.t0{--color:#ff9883}.t1{--color:#ffd167}.t2{--color:#77dfed}
.big{padding:18px 15px 8px;font-size:2rem}
.big span{font-size:.9rem;color:var(--grey);font-weight:500}
.picks{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));margin:0 14px 16px;gap:6px}
.picks button{padding:7px 0;font-size:.85rem;display:grid;gap:1px;text-align:center}
.picks b{font:700 1.15rem/1.5 var(--mono)}
.picks small{font-size:.78rem}
.picks button.strong{background:#ddf3e5;color:var(--teal);border-color:#72a99c}
.picks button:hover{background:#fbe9c9;border-color:#a87435}
.panel{background:var(--navy);color:#f8faea;border-radius:6px;padding:clamp(14px,2.5vw,25px);margin:12px 0}
.panel .muted,.panel .small{color:#bbcdde}
.panel h3{margin:.35em 0 .45em;color:white}
.panel p{font-size:.94rem;line-height:1.72}
.panel p:last-child{margin-bottom:0}
.panel select,.panel button,.panel input{border:1px solid #68849b;background:#1c3651;color:#eef9fc;padding:8px 12px}
.panel button[aria-pressed=true],.panel button:hover{background:var(--mint);border-color:var(--mint);color:#082435}
.tabs,.controls,.metrics,.legend,.navlinks{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.navlinks{margin:0 0 10px;gap:6px 24px;font-size:.88rem;font-weight:700}
.controls{align-items:flex-end;gap:12px 15px}
.controls label{display:grid;gap:4px;font-size:.88rem;font-weight:700;min-width:0;flex:1 1 132px}
.controls .long{flex:1.4 1 193px}
.controls select{width:100%;padding:9px;font-weight:500}
.metrics{align-items:baseline;gap:5px 23px;margin:14px 0}
.metrics strong{font:800 1.4rem/1.6 var(--mono);margin-right:4px}
.metrics span{font-size:.86rem}
.panel strong{color:var(--mint)}
.routes{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:10px;margin-top:10px}
.leg h4{font-size:.85rem;color:#ccdeef;margin:.25em 0 .5em}
.leg>div{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:3px;align-items:stretch}
.leg button{padding:5px 2px;display:grid;justify-items:center;grid-template-rows:1.65rem 96px 1.8rem;gap:3px;min-width:0}
.leg button[aria-pressed=true]{background:#32577b;color:white;border-color:var(--mint);box-shadow:0 2px 0 var(--mint)}
.leg button:hover{background:#31526e;color:white}
.leg button em{display:block;width:min(80%,34px);background:#112a41;position:relative;align-self:stretch}
.leg i{display:block;width:100%;position:absolute;bottom:0;background:var(--sky)}
.leg i>b{display:block;background:#f58e6b}
.leg .boss i{background:#ffd375}
.leg button b,.leg button span{font:700 .86rem/1.85rem var(--mono)}
.legend{gap:5px 16px;margin:15px 0 0;color:#cea;font-size:.82rem}
.legend span{display:flex;align-items:center;gap:6px;color:#e2ebf2}
.legend span::before{content:"";background:var(--swatch);display:inline-block;width:11px;height:11px}
.stage{border-top:1px dashed #5d7a96;padding-top:10px;margin-top:15px}
.score{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px;margin:0 0 15px}
.score>div{padding:12px 16px;background:#deedeb;border-left:4px solid var(--teal)}
.score p{margin:0;font-size:.91rem;line-height:1.6}
.score b{display:block;font-size:1.4rem}
.callout p{margin:0 0 .4em}
.scroll{overflow:auto}
.scroll table{display:table;margin:9px 0 15px;white-space:nowrap;line-height:1.6}
.scroll th,.scroll td{min-width:0;padding:9px 12px;text-align:right}
.scroll th:first-child,.scroll td:first-child{text-align:left}
.scroll tbody th{background:#e2e9ec;color:var(--ink)}
.scroll tbody tr.active td,.scroll tbody tr.active th{background:#d8f2e7}
.scroll th small,.scroll td small{display:block;font-weight:400}
.scroll td b{color:var(--teal)}
.scroll th button{padding:3px 9px;font-size:.87rem;font-weight:700}
.proof code{font: .8rem/1 var(--mono);letter-spacing:-.025em}
#routebox{max-width:100%;margin-bottom:20px}
#routebox tr td:nth-child(2){text-align:left}
#routebox .ruler{display:inline-block;width:4.7rem;height:.7rem;background:#dde7e5;margin-right:8px}
.ruler i{display:block;height:100%;background:#128577}
.notice{border-left:4px solid #b35022;padding:11px 15px;background:#f8ebdb;color:#703714}
.timeline{display:grid;grid-template-columns:repeat(15,minmax(0,1fr));gap:3px;margin:.7em 0}
.timeline span{text-align:center;line-height:1.6;font:700 .84rem/1.7 var(--mono);padding:4px 0;background:#3e526a;color:#c8d4df}
.timeline .passed{background:#62d9bb;color:#092637}
.timeline .died{background:#ff9975;color:#321808}
.timeline .halted{background:#ffce6f;color:#321808}
.timeline span:nth-child(5n){box-shadow:inset 0 -3px #ffc14c}
#match p{margin:0 0 5px}
#match h3{margin-top:16px;font-size:1.05rem}
#match strong{color:var(--sand)}
.compare{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:20px}
.compare>section{min-width:0}
#tide-story .score b{color:var(--navy)}
code{overflow-wrap:anywhere;font: .89rem/1.7 var(--mono)}
.steps{margin:0 0 15px;display:block;color:#cef6ed;background:var(--navy);padding:13px 17px}
button:disabled{opacity:.45;cursor:default}
@media(max-width:880px){
.tools{grid-template-columns:1fr}.tool{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1.4fr)}
.tool header{grid-column:1/-1;display:flex;justify-content:space-between;padding:6px 12px}
.tool header b{font-size:1rem}
.tool .big{align-self:center;padding:11px}
.big span{display:block}
.picks{margin:9px 10px 9px 0}
.picks b{font-size:1rem}.picks small{font-size:.7rem}
.routes{gap:8px;grid-template-columns:1fr}
.leg button{display:grid;grid-template-rows:1fr;grid-template-columns:1.2em 1fr;gap:2px;padding:5px}
.leg button em{width:100%;height:56px;grid-row:1/3;grid-column:2/3}
.leg button span{grid-column:1/2}
.leg button b,.leg button span{font-size:.76rem;line-height:1.7}
.leg>div{gap:5px}
.compare{grid-template-columns:1fr;gap:0}
.controls .long{flex:1 1 220px}
.score>div{padding:9px 8px}.score p{font-size:.83rem}.score b{font-size:1.04rem}
}
@media(max-width:520px){
.leg button{display:grid;grid-template-rows:1fr 51px 1fr;grid-template-columns:1fr;gap:0;padding:3px}
.leg button em{grid-row:2/3;grid-column:auto;height:51px;width:77%}
.leg button span{grid-row:3/4}
.metrics{gap:0 14px}.metrics strong{font-size:1.25rem}
.tabs button{font-size:.88rem;padding:6px 10px}
.score{grid-template-columns:1fr}.score>div{display:flex;gap:4px 15px;align-items:center;justify-content:space-between}
.tool .big{font-size:1.55rem}.big span{font-size:.82rem}
.timeline{gap:2px}.timeline span{font-size:.76rem}
.controls{gap:7px}.controls label{flex-basis:128px}
}
@media print{.tools,.routes{grid-template-columns:repeat(3,1fr)}.panel,.tool,.score{print-color-adjust:exact}.panel{break-inside:avoid}.leg button,.picks button{display:grid}.scroll{overflow:visible}.proof code{white-space:normal;word-break:break-all}}
</style></head>
<body><main>
<nav><a href="../index.html">夜班退货</a><a href="index.html">试玩与复盘</a><a href="play.html">上手指南</a><a href="../03-design/level.html#campaign">战役地图</a><a href="../03-design/perks.html">选牌练习</a></nav>
<header class="intro">
<p class="eyebrow">战斗规则模拟　 /　15 关　 /　@@VER@@</p>
<h1>哪一关最容易倒下？</h1>
<p class="lead">@@HEAD@@</p>
<p class="small">同一把武器打完 15 关，首波从分叉、大号和追踪里选一个。所有统计来自简化控制器操作下的战斗模拟。真人的准星操作、阅读时间与游玩感受需另行实测。</p>
</header>
<div class="counts"><span><b>3,696</b>本版模拟局</span><span><b>144</b>不同局号</span><span><b>1,392</b>专属对照组</span><span><b>@@TIMEOUT@@</b>超时未结算</span></div>
<div class="tools">@@TOP@@</div>
<p class="small">点任一强化查看逐关表现。每把武器各用相同 96 个局号跑三种首波，后续只拿通用强化。浅绿标出同武器内通关最多的首波。赤隼另有频繁转火策略，可在下方切换。三个路线的瞄准和换弹行为不同。</p>
<div class="navlinks"><a href="#stages">逐关存活</a><a href="#tide">潮汐改动</a><a href="#perk">专属与通用</a><a href="#styles">15 种打法</a><a href="#rush">可选挑战</a><a href="#source">数据复核</a></div>
<noscript><p class="notice">请在本地浏览器开启 JavaScript 使用筛选和逐局对照。页首和末尾保留静态统计。</p></noscript>
<section id="stages">
<h2>从第 1 关追到第 15 关</h2>
<p>数字表示进入该关的局数。点任一列查看战败、超时与成功通过的局数。金色列是首领，红色段是当关战败。每列共用起始样本数作高度基准。</p>
<div class="panel" id="stagedata">
<div class="controls">
<label class="long">武器与打法<select id="route"></select></label>
<label>首波强化<select id="op">@@OPTIONS@@</select></label>
<label>第 2 关后<select id="path"><option value="0">选通用</option><option value="1">选武器专属</option></select></label>
</div>
<div id="stats" class="metrics"></div>
<div id="room-plot" class="routes"></div>
<div class="legend"><span style="--swatch:#87d7f1">普通关</span><span style="--swatch:#ffd375">首领关</span><span style="--swatch:#f58e6b">战败</span></div>
<div id="room-info" class="stage" aria-live="polite"></div>
</div>
<div class="score" id="boss-cards"></div>
<p class="small">通过数按进入下一关计，末关按最终通关计。分母只含到达该关的局。过关时长只算通过者，含波间等待，不含选牌读秒。首领在剩余 70% 和 35% 生命时召援，优先击败首领可直接过关。</p>
</section>
<section id="tide">
<h2>水龙卷在哪些关卡改变了结果？</h2>
<p>@@REVISION@@</p>
<div class="tabs" id="water-op" aria-label="潮汐首波筛选">@@WATER_BUTTONS@@</div>
<div id="tide-story" aria-live="polite"></div>
<p class="small">只看潮汐通用路线，按首波分组。主风发射数和水龙卷伤害按全程汇总，分叉的小风也能造成伤害。追踪弱点次数含后续补选追踪的局，不能只归功于首波。首击和持续伤害按实际扣血统计，延长停留造成的伤害已经包含在持续伤害里。</p>
</section>
<section id="perk">
<h2>专属强化能多赢几局？</h2>
<p>两条路线先用同一个局号、首波强化和走位脚本，再用一次选牌机会换通用或本武器专属。保留未走到选牌页的开局。先看胜负互换，再看实际触发和伤害。</p>
<div class="controls">
<label>取牌时机<select id="station"><option value="late">第 2 关后</option><option value="early">第 1 关后</option></select></label>
<label class="long">武器与打法<select id="profile"></select></label>
<label>首波强化<select id="pair-op">@@OPTIONS@@</select></label>
</div>
<p class="small" id="pair-context"></p>
<div class="score" id="pair-score" aria-live="polite"></div>
<div id="pair-results"></div>
<div id="by-card"></div>
<div class="panel">
<div class="controls"><label class="long">筛选对照结果<select id="outcome">
<option value="all">全部对照</option><option value="gain">仅专属通关</option><option value="loss">仅通用通关</option>
<option value="both">都通关</option><option value="failed">都战败</option><option value="missed">未到选牌</option>
<option value="silent">拿到但没有额外伤害</option><option value="halt">含超时</option>
</select></label><label class="long">模拟局号与首波<select id="seed"></select></label>
<div class="tabs"><button type="button" id="prev">上一个</button><button type="button" id="next">下一个</button></div></div>
<div id="match" aria-live="polite"></div>
</div>
<details><summary>如何解释专属触发与收益</summary>
<p>赤隼统计穿过第一个敌人后再命中的次数和伤害。双曜统计冲击波次数，伤害同时计入主目标追加和周围敌人受伤。潮汐统计持久主风停驻次数，只有额外停留的时段产生的伤害才归入专属。</p>
<p>一局触发上百次仍然可能战败。选了专属就放弃了同一轮的通用强化，之后的候选、敌人位置和存活时长也可能不同。两局相减衡量的是这套选牌路径的整体表现。单次冲击波、穿透或持久风暴本身的伤害请看对应记录。</p>
<p>赤隼近邻转火只在第 3 至 5 关找方向接近的邻近目标。前期转火只在第 2 至 5 关尝试，频繁转火会一直寻找第二个敌人。双曜和潮汐使用本武器常规策略。局号只复现初始随机条件，手动操作无法保证重现模拟结局。</p>
</details>
</section>
<section id="styles">
<h2>换一种走位，难度如何变化？</h2>
<p>每个打法分别跑 12 个短样本局号和 36 个验证局号，首波按分叉、大号、追踪依次轮转。表格按武器排列。选中一行查看三种首波和三个首领的表现。</p>
<div class="tabs" id="sample">
<button type="button" data-mode="verify" aria-pressed="true">验证组 · 36 局</button>
<button type="button" data-mode="quick" aria-pressed="false">短样本 · 12 局</button>
<button type="button" data-mode="combined" aria-pressed="false">两组合看 · 48 局</button>
</div>
<div id="routebox" class="scroll"></div><div class="callout" id="route-detail" aria-live="polite"></div>
<p class="small">同一张表里，不同打法共享局号，三种首波各自使用不同局号。若要在相同局号下比较三种首波，请看<a href="#stages">逐关存活</a>。快移表示脚本移动速度较高。快速连射是一张独立强化。</p>
</section>
<section id="rush">
<h2>第三关的可选挑战值得接吗？</h2>
<p>赤隼在同一批 48 个局号上走四种路线。接挑战时多一只红蜂，引爆伤害提高 25%。清完第 3 关得 300 分，若曾同时引爆红蜂和另一名敌人，额外得 200 分。战败不支付奖励。</p>
<div class="scroll"><table><thead><tr><th>选择</th><th>第 3 关通过</th><th>同时引爆</th><th>拿满 500 分</th><th>每局奖励</th><th>最终通关</th><th>战败</th><th>超时</th></tr></thead>
<tbody>@@DISPATCH@@</tbody></table></div>
<p class="small">奖励均值包含未通过和未领取的开局。这里仅在第 3 关接一次挑战。上表“赤隼 · 每关挑战”从第 2 关开始逢关必接，不能合并统计。潮汐及无尽不提供该挑战。</p>
</section>
<section id="source">
<h2>数据从哪里来</h2>
<p>@@VER@@ 的五份 CSV 共 3,696 行。前两组各有 15 种打法，专属两组为 240 对与 1,152 对，挑战组为 48 组四路对照。第一关后选牌的三条通用路线与未接挑战路线复用了 192 条参照记录，已跨表逐项比对。局号重复使用，不计算全表合并通关率。</p>
<p>控制器每秒更新 30 次，战斗规则细分到最多 1/120 秒一步，单局模拟上限 1,800 秒。失败按阵亡计，超时单列。挑战表没有独立失败列，非胜利且生命为零计战败，否则列为未结算。首波数据能证明拿到了哪张牌，未记录首波单独用时。五组均在主线结束时停止，无法据此推断无尽后期难度。</p>
<details open><summary>每份 CSV 的行数和原始文件指纹</summary>@@PROVENANCE@@</details>
<details><summary>从项目目录重新核验</summary>
<p>读取相同目录下的五份 CSV，逐行检查选牌时机、单武器发射、关卡连续性、首领和分数、伤害归属、配对起点与跨表重复记录。生成命令在主项目目录执行。</p>
<code class="steps">python -X utf8 -B Tools/PixelShift/campaign_lab.py @@COMMAND@@<br>python -X utf8 -B Tools/PixelShift/campaign_lab.py --check</code>
<p class="small">第二条命令会比对当前页面和重新计算的全部内容，不改文件。CSV 原始数据留在开发项目中，阅读本页和逐局切换无需访问本机路径或联网。</p>
</details>
</section>
<footer><a href="index.html">试玩与复盘</a><a href="../03-design/level.html">逐关设计</a><a href="../03-design/perks.html">选牌练习</a><span>夜班退货 · 15 关战役</span></footer>
</main>
<script type="application/json" id="lab">@@DATA@@</script>
<script>
'use strict';
const $=id=>document.getElementById(id);
const {now,prior,routes,titles,rooms,acts,bosses,profiles,cases,groups}=JSON.parse($('lab').textContent);
const openings=[15,16,17], major=[5,10,15], opTitle=id=>titles[id]||'三种首波合计';
const weapon=route=>route.startsWith('tide')?2:route.startsWith('gemini')?1:0;
const total=(a,f)=>a.reduce((sum,item)=>sum+f(item),0);
const wins=a=>total(a,x=>x[4]), losses=a=>total(a,x=>x[5]), timed=a=>a.length-wins(a)-losses(a);
const sign=n=>n>0?'+'+n:String(n);
const decimal=(n,k=1)=>Number(n).toLocaleString('zh-CN',{minimumFractionDigits:k,maximumFractionDigits:k});
const ratio=(n,d)=>d?decimal(100*n/d)+'%':'—';
const tenth=(n,d)=>d?decimal(n/d):'—';
const median=a=>{
 if(!a.length)return null;
 const s=a.slice().sort((x,y)=>x-y), i=Math.floor(s.length/2);
 return s.length%2?s[i]:(s[i-1]+s[i])/2;
};
const seconds=v=>v===null?'—':decimal(v)+' 秒';
const score=(n,note)=>`<div><p>${note}</p><b>${n}</b></div>`;
const meter=(n,note)=>`<span><strong>${n}</strong>${note}</span>`;
const menu=(list,alias)=>list.map(k=>`<option value="${k}">${alias[k]}</option>`).join('');
const table=(head,body)=>`<div class="scroll"><table><thead><tr>${head.map(h=>`<th>${h}</th>`).join('')}</tr></thead><tbody>${body.join('')}</tbody></table></div>`;
const line=(name,cells)=>`<tr><th scope="row">${name}</th>${cells.map(x=>`<td>${x}</td>`).join('')}</tr>`;
function switches(id,key,active){
 for(const b of $(id).querySelectorAll('button'))b.setAttribute('aria-pressed',String(b.dataset[key]===String(active)));
}
function view(a,z){
 const entered=a.filter(x=>x[6]>=z);
 const passed=entered.filter(x=>x[6]>z || x[4]);
 const lost=entered.filter(x=>x[6]===z && x[5]).length;
 return {n:entered.length,passed:passed.length,lost,timeout:entered.length-passed.length-lost,
         duration:median(passed.map(x=>x[19+z]))};
}
function passage(a,z){
 const v=view(a,z);return v.n?`${v.passed} / ${v.n}`:'未到达';
}
function sample(data,period,route,op){
 return data[period].filter(([x])=>(x[0]===route && (!op || x[2]===op)));
}
let selectedRoom=5;
function roomDetails(a){
 const z=selectedRoom,v=view(a,z);
 const boss=major.includes(z)?` · 首领 ${bosses[z/5-1]} 生命`:'';
 $('room-info').innerHTML=`<h3>第 ${z} 关　${rooms[z-1]}${boss}</h3>`+
  (v.n?`<p>${v.n} 局进入，<strong>${v.passed} 局通过</strong>，${v.lost} 局战败，${v.timeout} 局超时。通过率 ${ratio(v.passed,v.n)}，通过者用时中位数 ${seconds(v.duration)}。</p>`:
        '<p>这一组没有到达该关的样本。</p>');
 switches('room-plot','room',z);
}
function drawRooms(){
 const a=sample(now,'late',$('route').value,+$('op').value).map(p=>p[+$('path').value]);
 $('stats').innerHTML=meter(a.length,'局开场')+meter(wins(a),'通关')+meter(losses(a),'战败')+
  meter(timed(a),'超时')+meter(ratio(wins(a),a.length),'通关率');
 let plot='';
 for(let act=0;act<3;act++){
  let bars='';
  for(let i=1;i<=5;i++){
   const z=act*5+i,v=view(a,z);
   const label=`第 ${z} 关，${rooms[z-1]}，进入 ${v.n}，战败 ${v.lost}，通过 ${v.passed}`;
   bars+=`<button type="button" class="${i===5?'boss':''}" title="${label}" aria-label="${label}" aria-pressed="false" data-room="${z}"><b>${String(z).padStart(2,'0')}</b><em><i style="height:${100*v.n/a.length}%"><b style="height:${v.n?100*v.lost/v.n:0}%"></b></i></em><span>${v.n}</span></button>`;
  }
  plot+=`<div class="leg"><h4>${act+1}　${acts[act]}</h4><div>${bars}</div></div>`;
 }
 $('room-plot').innerHTML=plot;
 for(const b of $('room-plot').querySelectorAll('button'))b.onclick=()=>{selectedRoom=+b.dataset.room; roomDetails(a)};
 $('boss-cards').innerHTML=major.map(z=>score(passage(a,z),`第 ${z} 关首领 · 通过 / 进入`)).join('');
 roomDetails(a);
}
$('route').innerHTML=menu(routes.late,profiles);
$('route').value='tide';
for(const id of ['route','op','path'])$(id).onchange=drawRooms;
for(const b of document.querySelectorAll('button[data-go]'))b.onclick=()=>{
 $('route').value=b.dataset.go;
 $('op').value=b.dataset.pick;
 $('path').value='0';
 selectedRoom=5;drawRooms();$('stages').scrollIntoView();
};
drawRooms();

function drawTide(op){
 switches('water-op','water',op);
 const waterRun=d=>sample(d,'late','tide',op).map(pair=>pair[0]);
 const cur=waterRun(now);
 const stats=d=>{
  const a=waterRun(d);
  const w=d.water[op];
  return line(d.label,[...([3,...major].map(z=>passage(a,z))),`<b>${wins(a)} / ${a.length}</b>`,
                    tenth(w.vortex_damage,w.vortex_shots),tenth(w.vortex_hits,w.vortex_shots)]);
 };
 let out=table(['版本','第 3 关','第 5 关','第 10 关','第 15 关','全程通关','每发风伤害','每发命中次数'],[
   ...(prior?[stats(prior)]:[]),stats(now)]);
 out+='<p class="small">各关显示通过 / 进入。每发以主风发射次数作分母，命中含首次接触与持续伤害。未到达的关卡不估算通过率。</p>';
 if(prior){
  const base=waterRun(prior);
  const up=cur.filter((x,i)=>x[4]&&base[i][5]);
  const down=cur.filter((x,i)=>x[5]&&base[i][4]);
  const net=wins(cur)-wins(base);
  out+=`<div class="score">${score(up.length+' 局','由败转胜')}${score(down.length+' 局','由胜转败')}${score(sign(net)+' 局','通关数变化')}</div>`;
  if(up.length || down.length){
   const ids=arr=>arr.slice(0,5).map(r=>`${r[1]}（${titles[r[2]]}）`).join('、')||'无';
   out+=`<details><summary>查看胜负变化的局号</summary><p>各列最多展示五例，括号内为首波选择。</p><p>由败转胜　${ids(up)}</p><p>由胜转败　${ids(down)}</p></details>`;
  }
 }
 if(now.detail){
  const w=now.water[op], fraction=ratio(w.vortex_tick_damage,w.vortex_damage);
  out+=`<p><b>${now.label} · ${opTitle(op)}</b>　累计 ${w.vortex_shots.toLocaleString('zh-CN')} 次发射。水龙卷伤害中，持续部分占 ${fraction}。追踪的首击命中正面弱点 ${w.guided_cores.toLocaleString('zh-CN')} 次。</p>`;
  out+=table(['伤害来源','命中次数','实际伤害','每次命中伤害'],[
    line('首次接触',[w.vortex_first_hits,decimal(w.vortex_first_damage),tenth(w.vortex_first_damage,w.vortex_first_hits)]),
    line('持续伤害',[w.vortex_ticks,decimal(w.vortex_tick_damage),tenth(w.vortex_tick_damage,w.vortex_ticks)]),
    line('首领弱点 · 单列观察',[w.boss_core_hits,decimal(w.boss_core_damage),tenth(w.boss_core_damage,w.boss_core_hits)])]);
  out+='<p class="small">首领弱点行与前两行有重叠。首领受伤总量还包括闪电、爆炸等来源，比较弱点覆盖时请分别看命中次数和伤害。</p>';
 }
 $('tide-story').innerHTML=out;
}
for(const b of $('water-op').querySelectorAll('button'))b.onclick=()=>drawTide(+b.dataset.water);
drawTide(17);

let group=[], matched=[];
function fillRoutes(first=false){
 const period=$('station').value, old=first?'tide':$('profile').value;
 $('profile').innerHTML=menu(routes[period],profiles);
 $('profile').value=routes[period].includes(old)?old:routes[period][0];
 $('pair-context').textContent=period==='late'?
   '每种首波使用相同 96 个局号。每组的两局在第 1 关用时、第 1 关后选牌和第 2 关用时上逐项一致。首关三种取牌偏好各分配 32 个局号。':
   '共 48 个局号，每种首波各用其中 16 个。每组两局的首波强化和第 1 关用时一致。首波之间使用不同局号，不要把三组差异全归因于首波强化。';
 drawPairs();
}
function drawPairs(){
 const period=$('station').value, route=$('profile').value, at=period==='early'?12:13, perk=18+weapon(route);
 group=sample(now,period,route,+$('pair-op').value);
 const A=group.map(p=>p[0]), B=group.map(p=>p[1]), acquired=B.filter(r=>r[at]===perk);
 const trigger=acquired.filter(x=>x[15]>0), damage=acquired.filter(x=>x[16]>0);
 const gain=group.filter(([a,b])=>a[5]&&b[4]).length, loss=group.filter(([a,b])=>a[4]&&b[5]).length;
 $('pair-score').innerHTML=score(`${wins(A)} / ${A.length}`,'通用 · 最终通关')+
    score(`${wins(B)} / ${B.length}`,`${titles[perk]} · 最终通关`)+score(sign(wins(B)-wins(A))+' 局','通关数变化');
 const cells=a=>[...major.map(z=>passage(a,z)),wins(a),losses(a),timed(a),
   seconds(median(a.filter(x=>x[4]).map(x=>x[7])))];
 const segment=`<p>${gain} 对由败转胜，${loss} 对由胜转败。计划选「${titles[perk]}」的 ${B.length} 局中，${acquired.length} 局拿到专属，${trigger.length} 局触发，${damage.length} 局造成额外伤害。</p>`;
 const status=`<p class="small">实际拿到的局里，每局专属触发次数中位数 ${median(acquired.map(r=>r[15]))??'—'}，每局专属伤害中位数 ${acquired.length?decimal(median(acquired.map(r=>r[16]))):'—'}。各首领列为通过 / 进入。</p>`;
 $('pair-results').innerHTML=segment+
    table(['路线','第 5 关','第 10 关','第 15 关','胜','败','超时','胜局用时中位数'],[
      line('通用',cells(A)),line(titles[perk],cells(B))])+status;
 if(period==='late'){
  const labels=['首关选效果','首关选火力','首关选防御'];
  const rows=groups.map((ids,i)=>{
   const g=group.filter(([x])=>ids.includes(x[12]));
   const normal=g.map(p=>p[0]), special=g.map(p=>p[1]);
   const diff=wins(special)-wins(normal);
   const left=g.filter(([x,y])=>x[5]&&y[4]).length;
   const right=g.filter(([x,y])=>x[4]&&y[5]).length;
   return line(labels[i],[g.length,wins(normal),wins(special),sign(diff),left,right]);
  });
  $('by-card').innerHTML='<h3>第一关选了什么？</h3>'+
   table(['第 1 关后','对数','通用胜','专属胜','胜局变化','由败转胜','由胜转败'],rows)+
   '<p class="small">每行内比较相同开局的两条路线。行与行之间的局号不同，不能单独据此给首关三类强化排强弱。效果类包括连锁闪电和击杀爆炸，火力类包括快速连射和弱点增伤，防御类包括屏障和生命提升。</p>';
 }else{
  $('by-card').innerHTML='';
 }
 $('outcome').value='all';
 filterPairs();
}
function filterPairs(){
 const f=$('outcome').value;
 const picked=r=>r[12]===r[3] || r[13]===r[3];
 matched=group.filter(([a,b])=>({
   all:true,gain:a[5]&&b[4],loss:a[4]&&b[5],both:a[4]&&b[4],
   failed:a[5]&&b[5],missed:!picked(b),silent:picked(b)&&!b[16],
   halt:!a[4]&&!a[5]||!b[4]&&!b[5],
 })[f]);
 $('seed').innerHTML=matched.length?matched.map(([r],i)=>`<option value="${i}">${r[1]} · ${titles[r[2]]}</option>`).join(''):'<option>没有对应样本</option>';
 $('seed').disabled=!matched.length;
 showPair(0);
}
function showPair(i){
 const n=matched.length;
 $('prev').disabled=$('next').disabled=n<2;
 if(!n){
  $('match').innerHTML='<p style="margin-top:15px">当前筛选没有对应样本。可改选其他结果或查看全部对照。</p>';
  return;
 }
 i=(i+n)%n;$('seed').value=String(i);
 const [a,b]=matched[i];
 const timeline=r=>Array.from({length:15},(_,j)=>{
  const z=j+1;
  const passed=r[4] || z<r[6];
  const tag=passed?'passed':z>r[6]?'':r[5]?'died':'halted';
  const duration=z>r[6]?'未到达':decimal(r[19+z],2)+' 秒';
  return `<span class="${tag}" title="${rooms[j]} · ${duration}">${z}</span>`;
 }).join('');
 function one(r,title){
  const outcome=r[4]?'通关':`第 ${r[6]} 关${r[5]?'战败':'超时'}`;
  const picks=r.slice(12,15).map(k=>titles[k]).join(' → ');
  const direct=r[18]?`，其中主目标追加 ${decimal(r[18])}`:'';
  const perk=r[3]>0 && [r[12],r[13]].includes(r[3]);
  return `<section><h3>${title}　<strong>${outcome}</strong></h3><div class="timeline">${timeline(r)}</div>
  <p>关末前三次　${picks}</p>
  <p>${seconds(r[7])}　受伤 ${r[9]} 次　击败 ${r[10]} 名首领　${r[11]} 分</p>
  <p>总伤害 ${decimal(r[17])}　发射 ${r[19]} 次　剩余生命 ${decimal(r[8])}</p>
  ${r[3]>0?(perk?`<p>专属触发 ${r[15]} 次，伤害 ${decimal(r[16])}${direct}。</p>`:'<p>未到达本轮专属选牌。</p>'):''}</section>`;
 }
 $('match').innerHTML=`<div class="stage"><p>第 ${i+1} / ${n} 对　局号 <strong>${a[1]}</strong>　首波 ${titles[a[2]]}</p>
 <div class="compare">${one(a,'通用')}${one(b,titles[b[3]])}</div>
 <p class="small">绿色通过，橙色战败，灰色未到达，底部带金线的是首领关。停在关号上可读该关用时。</p></div>`;
}
$('station').onchange=()=>fillRoutes();
$('pair-op').onchange=$('profile').onchange=drawPairs;
$('outcome').onchange=filterPairs;
$('seed').onchange=()=>showPair(+$('seed').value);
$('next').onclick=()=>showPair(+$('seed').value+1);
$('prev').onclick=()=>showPair(+$('seed').value-1);
fillRoutes(true);

let bucket=now.verify, style='tide';
function explain(){
 const a=bucket.filter(r=>r[0]===style);
 const speed=style==='learning'?145:['steady','gemini_fast','tide_fast'].includes(style)?390:263;
 const error=style==='learning'?56:style==='steady'?16:39;
 const hint={
   wait:'等打空自动换弹。',recall:'能收掉当前敌人或同时命中两人时尝试引爆。',
   falcon_pairs:'多次尝试寻找第二个敌人，切换目标要重新等待准星稳定。',
   steady:'提高走位速度，同时减小瞄准误差。',learning:'降低走位速度，同时放大瞄准误差。',
   express:'每关都接下一关的额外挑战，从第 2 关开始生效。',
   gemini:'能收掉目标或同时命中两人时按 R。',gemini_wait:'等两枚金轮都用完。',
   gemini_queue:'打出第一枚后立即按 R，命中结果尚未揭晓。',
   gemini_boss_first:'看见首领就优先瞄准其弱点。',gemini_fast:'提高双曜走位速度。',
   tide:'靠近目标后发射，走位以约 7 米为接近目标。',
   tide_boss_first:'优先瞄准首领弱点，在 11 米内发射。',tide_fast:'提高潮汐走位速度。',
   tide_clusters:'优先选周围 1.85 米内其他敌人较多的目标。',
 }[style];
 const body=openings.map(op=>{
  const rs=a.filter(r=>r[2]===op);
  return line(titles[op],[...major.map(z=>passage(rs,z)),`${wins(rs)} / ${rs.length}`]);
 });
 $('route-detail').innerHTML=`<h3>${cases[style]}</h3><p>${hint}脚本移动速度上限 ${decimal(speed/100,2)} 米/秒，基础瞄准误差参数 ${error} 厘米。首领列为通过 / 进入。</p>`+
    table(['首波','第 5 关','第 10 关','第 15 关','通关 / 开场'],body);
 for(const b of $('routebox').querySelectorAll('button')){
  b.setAttribute('aria-pressed',String(style===b.dataset.style));
  b.closest('tr').classList.toggle('active',style===b.dataset.style);
 }
}
function compareStyles(mode){
 switches('sample','mode',mode);
 bucket=mode==='combined'?[...now.quick,...now.verify]:now[mode];
 const body=Object.keys(cases).map(k=>{
   const a=bucket.filter(r=>r[0]===k),w=wins(a);
   const rate=`<span class="ruler"><i style="width:${100*w/a.length}%"></i></span>${w} / ${a.length}`;
   return line(`<button type="button" data-style="${k}">${cases[k]}</button>`,
    [rate,losses(a),timed(a),...major.map(z=>a.filter(x=>x[6]>=z).length),seconds(median(a.filter(x=>x[4]).map(x=>x[7])))]);
 });
 $('routebox').innerHTML=table(['模拟打法','通关','战败','超时','到达 5','到达 10','到达 15','胜局用时中位数'],body);
 for(const b of $('routebox').querySelectorAll('button'))b.onclick=()=>{style=b.dataset.style;explain()};
 explain();
}
for(const b of $('sample').querySelectorAll('button'))b.onclick=()=>compareStyles(b.dataset.mode);
compareStyles('verify');
</script>
</body></html>
"""


def render(current: Experiment, previous: Experiment | None) -> str:
    versions = [current] if not previous else [previous, current]
    names = [e.label for e in versions]
    data = {
        "now":export_data(current), "prior":export_data(previous) if previous else None,
        "groups":[sorted(g) for g in GROUPS],
        "routes":{"late":CONTRACT["Lineup"][1],"early":CONTRACT["SpecialTrials"][1]},
        "titles":NAMES, "rooms":ROOMS, "acts":ACTS, "bosses":BOSS_HP, "profiles":PROFILES,
        "cases":CASES,
    }
    labels = {0:"三种合计", **{n:NAMES[n] for n in OPENINGS}}
    entries = {
        "VERSIONS":",".join(names), "VER":current.label, "HEAD":headline(current),
        "TIMEOUT":str(sum(r["timeout"] for rows in current.tables.values() for r in rows)),
        "TOP":top_summary(current),
        "OPTIONS":''.join(f'<option value="{i}">{n}</option>' for i,n in labels.items()),
        "REVISION":revision_summary(current,previous),
        "WATER_BUTTONS":''.join(f'<button type="button" data-water="{i}" aria-pressed="false">{n}</button>'
                                for i,n in labels.items()),
        "DISPATCH":dispatch_table(current),
        "PROVENANCE":provenance(versions),
        "COMMAND":f"--round {current.label}" + (f" --base {previous.label}" if previous else ""),
        "DATA":json.dumps(data,ensure_ascii=False,separators=(',',':')).replace('<',r'\u003c'),
    }
    page = PAGE
    for name,value in entries.items():
        tag = f"@@{name}@@"
        check(tag in page, f"Missing marker {name}")
        page = page.replace(tag,value)
    check("@@" not in page, "Missing content marker")
    ids = re.findall(r'\bid="([-\w]+)"', page)
    check(len(set(ids))==len(ids), "Duplicate element ID")
    return page


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--round", dest="selected", help="Directory under Saved/PixelShift")
    parser.add_argument("--base", help="Optional comparison directory. For example, DirectC")
    parser.add_argument("--check",action="store_true",help="Recompute and compare without writing")
    opts = parser.parse_args()
    if opts.check and not opts.selected:
        prior = REPORT.read_text("utf-8")
        stored = re.search(r'<meta name="campaign-rounds" content="([a-zA-Z0-9_,-]+)">',prior)
        check(stored, "Missing provenance")
        pair = stored[1].split(",")
        check(len(pair) in (1,2), "Invalid version count")
        opts.selected=pair[-1]
        if len(pair)>1 and not opts.base:
            opts.base=pair[0]
    if not opts.selected:
        opts.selected = "DirectC"
    check(opts.selected != opts.base, "Reference and current experiments must be different")
    active = audit(opts.selected)
    baseline = audit(opts.base) if opts.base else None
    report = render(active,baseline)
    if opts.check:
        check(REPORT.read_text("utf-8")==report,
              "Source CSV or report content changed. Regenerate the campaign page first.")
    else:
        REPORT.write_text(report,encoding="utf-8",newline="\n")
    print(f"{'Verified' if opts.check else 'Wrote'} {REPORT.relative_to(ROOT)}")
    print(f"Current {active.label}: 3696 rows / 1392 matched pairs / 192 repeated controls / 48 challenge groups")
    print(revision_summary(active,baseline))
    print(headline(active))


if __name__ == "__main__":
    main()
