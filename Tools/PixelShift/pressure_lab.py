"""Compare Pixel Shift campaigns by seed, weapon, test slot, opening and draft plan.

python -B -X utf8 Tools/PixelShift/pressure_lab.py --earlier DirectG --prior DirectH --base DirectI --round DirectJ
python -B -X utf8 Tools/PixelShift/pressure_lab.py --check

VortexEdge.csv and PerkRoutes.csv are audited separately when present. Read-only
with respect to the archived CSVs. No UE process or third-party package is needed.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import math
import re
from statistics import median
from dataclasses import asdict, dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SAVED = ROOT / "Saved/PixelShift"
REPORT = ROOT / "Docs/PixelShift/05-qa/pressure.html"

# ShiftTests.cpp :: FShiftTrials. The 48 control seeds and the 96 Lineup seeds
# are disjoint. An opening in Lineup is crossed with every seed.
QUICK = tuple(16237 + 101*i for i in range(12))
VERIFY = tuple(510109 + 293*i for i in range(36))
CONTROL = QUICK + VERIFY
LINEUP = tuple(710001 + 37*i for i in range(96))
OPENINGS = {5: "分叉弹", 6: "大号弹", 7: "追踪弹"}
FLIGHT_FIELDS = {5: "split_flights", 6: "heavy_flights", 7: "seeking_turns"}
TOOLS = ("赤隼", "双曜", "潮汐")
SHOTS = ("falcon", "gemini", "tide")
SPECIALS = ("贯穿弹", "弹跳金币", "持久风暴")
SPECIAL_FIRST = 8
ROOMS = ("仓库前院 冷藏仓库 货运月台 分拣前场 退货闸口 低温库区 装卸平台 转运前院 "
         "霜冻库房 复检闸口 重货月台 发运广场 深冷仓库 末班月台 退货总闸").split()
PORTS = tuple(f"port{i}" for i in range(1, len(ROOMS) + 1))
KINDS = dict(runner="跑单仔", bee="扫码蜂", whale="投递鲸", crab="推车蟹", boss="退货总机", rush="红蜂")
MAIN = ("falcon_weakpoints", "gemini", "tide")
FAST = ("steady", "gemini_fast", "tide_fast")
PROFILES = {
    "tap_fire": "赤隼 · 点射", "falcon": "赤隼 · 常规", "falcon_retarget": "赤隼 · 优先最近目标",
    "gemini": "双曜 · 常规", "tide": "潮汐 · 近身控场", "express": "赤隼 · 每关挑战",
    "steady": "赤隼 · 快移低误差", "learning": "赤隼 · 慢移高误差",
    "gemini_boss_first": "双曜 · 首领优先", "tide_boss_first": "潮汐 · 首领优先",
    "tide_fast": "潮汐 · 快移", "gemini_fast": "双曜 · 快移", "tide_clusters": "潮汐 · 瞄准密集处",
    "gemini_distance": "双曜 · 控制距离", "gemini_single_coin": "双曜 · 单枚换弹",
    "retarget": "赤隼 · 优先最近目标", "falcon_weakpoints": "赤隼 · 瞄准弱点",
}
CHALLENGE = {"plain": "赤隼 · 不接挑战", "express": "赤隼 · 常规挑战",
             "red_first": "赤隼 · 先打红蜂", "red_weakpoint": "赤隼 · 瞄准红蜂弱点"}
POLICIES = tuple(p for p in PROFILES if p not in {"retarget", "falcon_weakpoints"})
CONTRACT = {
    "Trials": (QUICK, POLICIES),
    "Validation": (VERIFY, POLICIES),
    "SpecialTrials": (CONTROL, ("falcon", "retarget", "gemini", "tide", "falcon_weakpoints")),
    "Lineup": (LINEUP, ("falcon_weakpoints", "retarget", "gemini", "tide")),
    "Dispatch": (CONTROL, tuple(CHALLENGE)),
}
PAIRED = {"SpecialTrials": 1, "Lineup": 2}
SUITES = {
    "Lineup": "第 2 关后选牌 · 96 局号 × 3 开局",
    "SpecialTrials": "第 1 关后选牌 · 48 局号",
    "Policies": "走位与打法 · 48 局号",
    "Dispatch": "第 3 关挑战 · 48 局号",
}
LEDGER = [kind + "_" + field for kind in KINDS for field in ("attacks", "attack_hits", "attack_damage")]
ROOM_DETAIL = {field + str(i) for i in range(1, 4) for field in ("hurt", "taken_damage", "stalls")}
CHECKPOINT = (*PORTS[:5], *sorted(ROOM_DETAIL), "first_card", "second_card", "third_card",
              "first_hit_time", "first_kill_time")
DIRECT = {"first_hit_time", "first_kill_time", "bounce_hits", "bounce_damage"}
COMMON = {"strategy", "seed", "opening", "zone", "won", "hp", "seconds", "slow_hits",
          "vortex_shots", "vortex_hits", "vortex_first_hits", "vortex_ticks", "blocked_hits",
          "first_card", "second_card", "third_card", "pierce_hits", "pierce_damage", "storms", "storm_damage",
          "damage_taken", "stalls", "explosions", "boss_kills", *LEDGER, *PORTS}

EDGE_ROUTES = ("distance_gate", "vortex_edge")
EDGE_CLOCKS = {"first_fire_time", "first_hit_time", "first_kill_time"}
EDGE_DISTANCES = {"first_fire_d", "first_fire_origin_distance"}
EDGE_REAL = {*EDGE_CLOCKS, *EDGE_DISTANCES, "seconds", "hp", "damage", *PORTS[:5],
             "taken_damage1", "taken_damage2", "taken_damage3", "hits_per_main_vortex",
             "boss_damage", "boss_core_damage"}
EDGE_COUNTS = {"seed", "opening", "opening_taken", "won", "zone", "hurt", "hurt1", "hurt2", "hurt3",
               "stalls", "vortex_shots", "vortex_hits", "vortex_first_hits", "main_vortex_hits",
               "boss_kills", "boss_core_hits", "guided_cores", "early_shots"}
EDGE_FIELDS = EDGE_REAL | EDGE_COUNTS
PERK_NAMES = {"orbit": "旋转护刃", "trail": "火焰脚印", "thunder": "弱点落雷", "drone": "支援机"}
PERK_IDS = {"baseline": -1, **{name: i for i, name in enumerate(PERK_NAMES, 17)}}
CARDS = ("近距增伤", "快速连射", "过关护盾", "生命提升", "伤害减免", *OPENINGS.values(), *SPECIALS,
         "连锁闪电", "击杀爆炸", "屏障", "火力提升", "弱点增伤", "过关修补", *PERK_NAMES.values())
PERK_FIELDS = tuple(f"{p}_{field}" for p in PERK_NAMES for field in ("hits", "damage"))
ROUTE_COMMON = ("won", "lost", "zone", "seconds", "hp", "kills", "boss_kills", "damage", "slow_hits", *PERK_FIELDS)
ROUTE_FIELDS = ("seed", "weapon", "opening", "opening_taken", "first_card", "target_perk",
                "first_offered_room", "acquired_room", "acquired", "target_hits", "target_damage",
                "timed_out", "failed_room", *ROUTE_COMMON)


def check(ok, why):
    if not ok:
        raise ValueError(why)


def equipment(profile):
    return 2 if profile.startswith("tide") else 1 if profile.startswith("gemini") else 0


def canonical(table):
    seeds, profiles = CONTRACT[table]
    for profile in profiles:
        for i, seed in enumerate(seeds):
            for opening in OPENINGS if table == "Lineup" else [5 + i % 3]:
                yield profile, seed, opening, -1
                if table in PAIRED:
                    yield profile, seed, opening, SPECIAL_FIRST + equipment(profile)


def profile_map(table, rows, direct):
    # The E exporter groups by strategy (interleaved per seed in Dispatch).
    # Only its original test slots are stable across the change in controls.
    # Do not carry retired strategy labels or columns into the generated page.
    raw = tuple(dict.fromkeys(r["strategy"] for r in rows))
    profiles = CONTRACT[table][1]
    check(len(raw) == len(profiles) and all(raw), f"{table} wrong number of test slots")
    if direct:
        check(set(raw) == set(profiles), f"{table} unknown strategy")
        return {p: p for p in profiles}
    check(all(p == q or p not in profiles for p, q in zip(raw, profiles)),
          f"{table} archived strategy slots are out of order")
    return dict(zip(raw, profiles))


@dataclass
class Run:
    # A campaign ending with a win cleared all 15 rooms, a loss cleared zone - 1.
    clear: int
    hp: float
    sec: float
    hits: int
    blocked: int
    water: list
    damage: float
    stalls: int
    enemies: list
    start: list | None
    first: list | None
    effect: list | None
    perks: list | None
    draft2: int | None = None
    projectiles: list | None = None
    fifth: list | None = None


@dataclass
class Archive:
    label: str
    direct: bool
    room_detail: bool
    sources: list
    tables: dict
    rounded_wins: list
    edge: list
    perk_routes: list
    checkpoints: dict | None = None
    directory: Path | None = None


def fifth_offer(seed, opening):
    """Reconstruct the candidate, never the time at which its effect was observed.

    In DirectJ the unrerolled offer at Room=4 draws first from two unowned
    projectiles in deck order. UE 5.9 FRandomStream::RandRange(0,1) reads the
    high bit of its first mutated uint32 (Core/Public/Math/RandomStream.h).
    """
    candidates = [card for card in OPENINGS if card != opening]
    draw = ((seed + 4*1337 + 123)*196314165 + 907633515) & 0xffffffff
    return candidates[draw >> 31]


def fifth_prefers_effect(table, seed):
    # FShiftTrials rotates FirstChoice only in Lineup. On Room=4, Trial
    # chooses firepower after an Effect start and an effect otherwise.
    return table != "Lineup" or LINEUP.index(seed) % 3 != 0


def has_perk_columns(headers, src):
    present = set(PERK_FIELDS).intersection(headers)
    check(not present or len(present) == len(PERK_FIELDS), f"{src} missing {set(PERK_FIELDS) - present}")
    check(not present or tuple(headers[-len(PERK_FIELDS):]) == PERK_FIELDS,
          f"{src} expected the four hit/damage pairs at the end in export order")
    return bool(present)


def perk_effects(row, site):
    if PERK_FIELDS[0] not in row:
        return None
    values = [float(row[k]) if k.endswith("_damage") else int(row[k]) for k in PERK_FIELDS]
    for name, hits, damage in zip(PERK_NAMES, values[::2], values[1::2]):
        check(hits >= 0 and math.isfinite(damage) and damage >= 0 and bool(hits) == bool(damage),
              f"{site} inconsistent {name} contacts")
    # Perk damage has six decimal places. The main tables round total damage to tenths.
    if "damage" in row:
        check(sum(values[1::2]) <= float(row["damage"]) + 1.051, f"{site} perk damage exceeds total")
    zone = int(row["zone"])
    check(zone > 2 or not any(values), f"{site} effects before the first eligible draft")
    if "third_card" in row:
        picks = [int(row[field]) for field in ("first_card", "second_card", "third_card")]
        check(all((0 <= pick <= PERK_IDS["drone"]) if room < zone else pick == -1
                  for room, pick in enumerate(picks, 1)), f"{site} bad early draft")
        check(picks[0] < PERK_IDS["orbit"], f"{site} support card before second room")
        if zone <= 4:
            for name, hits in zip(PERK_NAMES, values[::2]):
                check(not hits or PERK_IDS[name] in picks, f"{site} {name} hit before acquisition")
    return values


def parse(row, profile, direct, table, site):
    def number(key, cast=int):
        value = cast(row[key])
        check(math.isfinite(value) and value >= 0, f"{site} invalid {key}")
        return value

    won, zone, hp = number("won"), number("zone"), number("hp", float)
    check(1 <= zone <= 15 and won in (0, 1) and (not won or zone == 15), f"{site} invalid ending")
    # HP is exported to one decimal place. At very low positive health a win
    # can read 0.0, so use the end state, room and boss count to verify it.
    check((won or hp == 0) and int(row.get("lost", 1 - won)) == 1 - won and
          number("boss_kills") == (3 if won else (zone - 1) // 5),
          f"{site} unfinished or conflicting outcome")
    seconds = number("seconds", float)
    times = [number(port, float) for port in PORTS]
    check(all((t > 0) == (i < zone) for i, t in enumerate(times)), f"{site} bad room times")
    check(abs(sum(times) - seconds) < .09 + seconds * .00045 and seconds > 0, f"{site} time mismatch")
    # E used 15..17 and 18..20. Keep the F ids throughout the model and UI.
    shift = 0 if direct else 10
    tool = equipment(profile)
    special = int(row.get("requested_special", -1))
    if special != -1:
        special -= shift
        check(table in PAIRED and special == SPECIAL_FIRST + tool, f"{site} wrong planned specialization")
    key = profile, number("seed"), number("opening") - shift, special
    if table != "Dispatch":
        fired = [number(k) for k in SHOTS]
        check(fired[tool] > 0 and sum(fired) == fired[tool], f"{site} weapon changed")
    if table in PAIRED:
        pick = "second_card" if table == "Lineup" else "first_card"
        reached = zone > PAIRED[table]
        card = int(row[pick])
        check((card >= 0) == reached, f"{site} incorrect draft availability")
        if special != -1:
            check(card == (special + shift if reached else -1), f"{site} wrong specialization")
        else:
            check(card - shift not in range(SPECIAL_FIRST, SPECIAL_FIRST + 3), f"{site} unexpected specialization")
    hits = number("hurt" if table == "Dispatch" else "taken")
    water = [number(k) for k in ("vortex_shots", "vortex_hits", "vortex_ticks", "slow_hits")]
    check(number("vortex_first_hits") + water[2] == water[1] and water[3] <= water[1],
          f"{site} invalid vortex counters")
    check(tool == 2 or not any(water), f"{site} non-Tide slow or vortex")
    damage, stalls = number("damage_taken", float), number("stalls")
    enemies = [number(k, float if k.endswith("_damage") else int) for k in LEDGER]
    for a, h, d in zip(enemies[::3], enemies[1::3], enemies[2::3]):
        check(h <= a and bool(h) == bool(d), f"{site} impossible attacks or hits")
    check(sum(enemies[1::3]) == hits, f"{site} hit sum mismatch")
    # Six subtotals and one total independently rounded to tenths.
    check(abs(sum(enemies[2::3]) - damage) <= .35001, f"{site} damage sum mismatch")
    first = effect = None
    if direct:
        first = [float(row[k]) for k in ("first_hit_time", "first_kill_time")]
        check(all(t == -1 or 0 <= t <= seconds for t in first) and
              (first[1] == -1 or 0 <= first[0] <= first[1]), f"{site} inconsistent hit or kill time")
        if table != "Dispatch":
            check((first[0] >= 0) == (number("damage", float) > 0) and
                  (first[1] >= 0) == (number("kills") > 0), f"{site} missing or spurious event time")
        else:
            red, cleared, paid = (number(k) for k in ("red_killed_first", "clears", "paid"))
            check(red <= int(profile != "plain" and zone >= 3) and
                  cleared == int(profile != "plain" and zone > 3) and paid == cleared*(300 + red*200),
                  f"{site} inconsistent challenge score")
        effects = (("pierce_hits", "pierce_damage"), ("bounce_hits", "bounce_damage"), ("storms", "storm_damage"))
        for i, (count, points) in enumerate(effects):
            uses, dealt = number(count), number(points, float)
            if special == SPECIAL_FIRST + i and zone > PAIRED[table]:
                check(uses <= fired[i] and (uses or not dealt), f"{site} invalid specialization counters")
                effect = [uses, dealt]
            else:
                check(not uses and not dealt, f"{site} unearned specialization effect")
    start = None
    if "hurt1" in row:
        start = [[number(f"hurt{k}"), number(f"taken_damage{k}", float), number(f"stalls{k}")]
                 for k in range(1, 4)]
        for k, (h, d, s) in enumerate(start, 1):
            check((k <= zone or not (h or d or s)) and bool(h) == bool(d), f"{site} bad room {k} ledger")
        for col, total, margin in ((0, hits, 0), (1, damage, .20001), (2, stalls, 0)):
            partial = sum(r[col] for r in start)
            check(partial <= total + margin and (zone > 3 or abs(partial - total) <= margin),
                  f"{site} per-room counters do not match totals")
    second = int(row["second_card"]) if direct and zone > 2 else None
    check(second is None or 0 <= second < len(CARDS), f"{site} invalid second-room card")
    return key, Run(15 if won else zone - 1, hp, seconds, hits, number("blocked_hits"),
                    water, damage, stalls, enemies, start, first, effect, perk_effects(row, site), second), times


def validate_edge(row, site):
    """Check the dedicated export without inferring missing per-enemy or late-room data."""
    r = {k: float(row[k]) if k in EDGE_REAL else int(row[k]) for k in sorted(EDGE_FIELDS)}
    values = perk_effects(row, site)
    if values is not None:
        r.update(zip(PERK_FIELDS, values))
    for key, value in r.items():
        sentinel = key in EDGE_CLOCKS | EDGE_DISTANCES | {"opening_taken"} and value == -1
        check(math.isfinite(value) and (value >= 0 or sentinel), f"{site} invalid {key}")
    zone, won, sec = r["zone"], r["won"], r["seconds"]
    check(won in (0, 1) and 1 <= zone <= 15 and (not won or zone == 15) and
          (r["hp"] > 0) == bool(won) and r["boss_kills"] == (3 if won else (zone - 1)//5),
          f"{site} inconsistent outcome")
    check(r["opening_taken"] == r["opening"] or (zone == 1 and r["opening_taken"] == -1),
          f"{site} wrong opening")
    durations = [r[k] for k in PORTS[:5]]
    check(all((t > 0) == (i < zone) for i, t in enumerate(durations)) and sec > 0 and
          sum(durations) <= sec + .05 and (zone > 5 or abs(sum(durations) - sec) <= .05),
          f"{site} bad first-five-room timings")
    hits = 0
    for i in range(1, 4):
        h, d = r[f"hurt{i}"], r[f"taken_damage{i}"]
        check((i <= zone or h == 0) and bool(h) == bool(d), f"{site} bad room {i} ledger")
        hits += h
    check(hits <= r["hurt"] and (zone > 3 or hits == r["hurt"]), f"{site} hurt subtotal mismatch")
    shots, main, contacts = r["vortex_shots"], r["main_vortex_hits"], r["vortex_hits"]
    check(r["early_shots"] <= shots and main <= contacts and
          r["guided_cores"] <= r["vortex_first_hits"] <= contacts and
          r["boss_core_damage"] <= r["boss_damage"] <= r["damage"] + 1,
          f"{site} inconsistent contact totals")
    check(abs(r["hits_per_main_vortex"] - (main / shots if shots else 0)) <= .000000501,
          f"{site} incorrect main-vortex hit rate")
    fire, hit, kill = (r[k] for k in ("first_fire_time", "first_hit_time", "first_kill_time"))
    check(all((r[k] >= 0) == bool(shots) for k in EDGE_DISTANCES | {"first_fire_time"}) and
          fire <= sec and (hit >= 0) == (r["damage"] > 0) and (hit == -1 or 0 <= fire <= hit <= sec) and
          (kill == -1 or 0 <= hit <= kill <= sec), f"{site} inconsistent first events")
    if row["strategy"] == "distance_gate":
        check(not r["early_shots"] and r["first_fire_d"] < 1100, f"{site} distance gate violated")
    return r


def read_edge(src, controls, sources, with_perks):
    if not src.exists():
        check(not with_perks, f"{src} missing for campaigns with perk counters")
        return []
    raw = src.read_bytes()
    reader = csv.DictReader(io.StringIO(raw.decode("utf-8-sig"), newline=""), strict=True)
    headers = reader.fieldnames or []
    required = {"strategy", *EDGE_FIELDS}
    check(len(headers) == len(set(headers)) and required.issubset(headers),
          f"{src} invalid header or missing {required.difference(headers)}")
    check(has_perk_columns(headers, src) == with_perks, f"{src} mixed perk telemetry revisions")
    runs = {}
    for line, row in enumerate(reader, 2):
        site = f"{src.name}:{line}"
        check(None not in row and None not in row.values(), f"{site} wrong number of columns")
        run = validate_edge(row, site)
        key = run["seed"], run["opening"], row["strategy"]
        check(key not in runs, f"{site} duplicate {key}")
        runs[key] = run
    expected = {(s, o, p) for s in CONTROL for o in OPENINGS for p in EDGE_ROUTES}
    check(set(runs) == expected, f"{src} missing or unexpected seed, opening or policy")
    # Exactly one opening per seed is duplicated in the primary campaigns.
    check(len(controls) == len(CONTROL), f"{src} missing campaign controls")
    for (seed, opening), reference in controls.items():
        actual = runs[seed, opening, "distance_gate"]
        for field, value in reference.items():
            check(actual[field] == value, f"{src} {seed}/{opening} differs from campaign in {field}")
    pairs = []
    for opening in OPENINGS:
        for seed in CONTROL:
            a, b = (runs[seed, opening, p] for p in EDGE_ROUTES)
            old, new = a["first_fire_time"], b["first_fire_time"]
            check(old < 0 or 0 <= new <= old, f"{src} {seed}/{opening} delayed first shot")
            if new >= 0 and (old < 0 or new < old):
                check(b["first_fire_d"] >= 1100 and b["early_shots"] > 0,
                      f"{src} {seed}/{opening} unexplained earlier shot")
            pairs.append([a, b])
    sources.append(["VortexEdge", len(runs), hashlib.sha256(raw).hexdigest()])
    return pairs


def read_perk_routes(src, controls, sources, with_perks):
    """FShiftPerkRoutes repeats 144 baseline runs from Trials/Validation."""
    if not with_perks:
        check(not src.exists(), f"{src} found beside campaigns without perk counters")
        return []
    check(src.is_file(), f"{src} missing for campaigns with perk counters")
    raw = src.read_bytes()
    reader = csv.DictReader(io.StringIO(raw.decode("utf-8-sig"), newline=""), strict=True)
    headers = reader.fieldnames or []
    required = {"strategy", *ROUTE_FIELDS}
    check(len(headers) == len(set(headers)) and required.issubset(headers),
          f"{src} invalid header or missing {required.difference(headers)}")
    check(has_perk_columns(headers, src), f"{src} missing perk counters")
    records = {}
    for line, row in enumerate(reader, 2):
        site = f"{src.name}:{line}"
        check(None not in row and None not in row.values(), f"{site} wrong number of columns")
        name = row["strategy"]
        check(name in PERK_IDS, f"{site} unknown perk strategy")
        r = {"strategy": name}
        for field in ROUTE_FIELDS:
            value = (float if field in ("seconds", "hp") or field.endswith("damage") else int)(row[field])
            minimum = -1 if field in ("target_perk", "first_card", "opening_taken") else 0
            check(math.isfinite(value) and value >= minimum, f"{site} invalid {field}")
            r[field] = value
        key = r["seed"], r["weapon"], r["opening"]
        check(key in controls and (key, name) not in records, f"{site} wrong or duplicate seed, weapon or opening")
        records[key, name] = r
        ref = controls[key]
        check(r["first_card"] == ref["first_card"] and r["opening_taken"] == r["opening"],
              f"{site} changed opening or first draft")
        check(r["target_perk"] == PERK_IDS[name], f"{site} wrong target card")
        won, lost, timeout = r["won"], r["lost"], r["timed_out"]
        zone = r["zone"]
        check(won + lost + timeout == 1 and 1 <= zone <= 15 and r["seconds"] > 0 and
              (won == 0 or zone == 15) and r["failed_room"] == lost * zone and
              (r["hp"] == 0) == bool(lost), f"{site} inconsistent outcome")
        check(r["boss_kills"] == (3 if won else (zone - 1)//5) and r["boss_kills"] <= r["kills"] and
              (r["weapon"] == 2 or not r["slow_hits"]), f"{site} invalid kills or slow effects")
        perk_effects(r, site)
        offer, acquired = r["first_offered_room"], r["acquired_room"]
        check(r["acquired"] == int(acquired > 0) and
              (not offer and not acquired or name != "baseline" and 2 <= offer == acquired < zone),
              f"{site} inconsistent offer and acquisition")
        target = (r[name + "_hits"], r[name + "_damage"]) if name != "baseline" else (0, 0)
        check((r["target_hits"], r["target_damage"]) == target and (acquired or not r["target_hits"]),
              f"{site} target damage without acquisition or mismatched counters")
        if name == "baseline":
            for field in ROUTE_COMMON:
                tolerance = .050001 if field == "damage" else 0
                check(abs(r[field] - ref[field]) <= tolerance, f"{site} campaign mismatch in {field}")
    check(len(controls) == len(CONTROL)*len(TOOLS) and len(records) == len(controls)*len(PERK_IDS),
          f"{src} expected 48 seeds × three weapons × five routes")
    ordered = []
    for key in sorted(controls):
        baseline = records[key, "baseline"]
        for name in PERK_IDS:
            r = records[key, name]
            if not r["acquired"]:
                check(all(r[k] == baseline[k] for k in ROUTE_COMMON),
                      f"{src} {name}/{key} diverges without acquiring a card")
            ordered.append(r)
    sources.append(["PerkRoutes", len(ordered), hashlib.sha256(raw).hexdigest()])
    return ordered


def read_archive(label: str, root: Path = SAVED) -> Archive:
    check(re.fullmatch(r"[A-Za-z0-9_-]{1,48}", label), f"Invalid experiment label {label!r}")
    sources, tables, shapes, rounded_wins = [], {}, set(), []
    edge_controls, route_controls, checkpoints = {}, {}, {}
    for table in CONTRACT:
        src = root / label / (table + ".csv")
        raw = src.read_bytes()
        reader = csv.DictReader(io.StringIO(raw.decode("utf-8-sig"), newline=""), strict=True)
        headers = reader.fieldnames or []
        check(len(set(headers)) == len(headers), f"{src} duplicate CSV column")
        direct = DIRECT.issubset(headers)
        check(direct or not DIRECT.intersection(headers), f"{src} partial timing or bounce counters")
        required = COMMON | ({"hurt"} if table == "Dispatch" else {"taken", "lost", "kills", "damage", *SHOTS})
        if direct:
            required.update(FLIGHT_FIELDS.values())
        if direct and table == "Dispatch":
            required.update(("red_killed_first", "clears", "paid"))
        if table in PAIRED:
            required.add("requested_special")
        check(required.issubset(headers), f"{src} missing {required.difference(headers)}")
        room_detail = ROOM_DETAIL.issubset(headers)
        check(room_detail or (not direct and not ROOM_DETAIL.intersection(headers)),
              f"{src} incomplete first-three-room counters")
        with_perks = has_perk_columns(headers, src)
        shapes.add((direct, room_detail, with_perks))
        rows = list(reader)
        profiles = profile_map(table, rows, direct)
        data, controls = {}, {}
        for n, row in enumerate(rows, 2):
            site = f"{src.name}:{n}"
            check(None not in row and None not in row.values(), f"{site} wrong number of columns")
            key, run, times = parse(row, profiles[row["strategy"]], direct, table, site)
            if direct:
                counts = {card: int(row[field]) for card, field in FLIGHT_FIELDS.items()}
                check(min(counts.values()) >= 0 and counts.get(key[2], 0) > 0, f"{site} bad opening telemetry")
                run.projectiles = [card for card, count in counts.items() if count]
            if with_perks:
                # Preserve checks separately so they are never repeated in the browser payload.
                digest = hashlib.sha256(repr(sorted(row.items())).encode("utf-8")).digest()
                checkpoints[table, key] = tuple(row[column] for column in CHECKPOINT), digest
                if label == "DirectJ" and run.clear >= 5:
                    run.fifth = [fifth_offer(key[1], key[2]), fifth_prefers_effect(table, key[1])]
            if run.clear == 15 and float(row["hp"]) == 0:
                rounded_wins.append((table, n, key))
            if table in ("Trials", "Validation") and key[0] == "tide":
                shared = {k: float(row[k]) for k in EDGE_FIELDS.intersection(row)}
                if with_perks:
                    shared.update(zip(PERK_FIELDS, run.perks))
                edge_controls[key[1:3]] = dict(shared, hurt=run.hits, opening_taken=key[2])
            if with_perks and table in ("Trials", "Validation") and key[0] in SHOTS:
                route_key = key[1], equipment(key[0]), key[2]
                route_controls[route_key] = {k: float(row[k]) for k in ("first_card", *ROUTE_COMMON)}
            check(key not in data, f"{site} duplicate {key}")
            data[key] = run
            # A planned specialization includes runs that died before the draft.
            if table in PAIRED or table == "Dispatch":
                count = PAIRED.get(table, 2)
                opening = (times[:count], row["first_card"] if count == 2 else None,
                           run.start[:count] if room_detail else None, run.first)
                control_key = key[1:3] if table == "Dispatch" else key[:3]
                check(controls.setdefault(control_key, opening) == opening, f"{site} pre-draft mismatch")
        expected = list(canonical(table))
        check(set(data) == set(expected), f"{src} missing or unexpected seed, route, opening or specialization")
        tables[table] = {k: data[k] for k in expected}
        sources.append([table, len(data), hashlib.sha256(raw).hexdigest()])
    check(len(shapes) == 1, f"{label} mixed telemetry revisions")
    # These 192 campaigns repeat control policies. Detect accidental mixing
    # of different runs even if filenames, row counts and headers all match.
    refs = tables["Trials"] | tables["Validation"]
    for (strategy, seed, opening, special), run in tables["SpecialTrials"].items():
        if strategy in SHOTS and special == -1:
            check(refs[strategy, seed, opening, -1] == run,
                  f"{label} inconsistent control {strategy}/{seed}")
    for (strategy, seed, opening, _), run in tables["Dispatch"].items():
        if strategy == "plain":
            check(refs["falcon", seed, opening, -1] == run, f"{label} inconsistent dispatch control {seed}")
    direct, room_detail, with_perks = shapes.pop()
    edge = read_edge(root / label / "VortexEdge.csv", edge_controls, sources, with_perks)
    routes = read_perk_routes(root / label / "PerkRoutes.csv", route_controls, sources, with_perks)
    return Archive(label, direct, room_detail, sources, tables, rounded_wins, edge, routes,
                   checkpoints, root / label)


def compare(base, current):
    check(base.label != current.label, "Use two different archives")
    check(current.direct, "The newer archive must include first hit, first kill and bounce counters")
    groups = {suite: {} for suite in SUITES}
    for table, old in base.tables.items():
        suite = "Policies" if table in ("Trials", "Validation") else table
        for key, a in old.items():
            profile, seed, opening, special = key
            route = groups[suite].setdefault(profile, {"plain": [], "special": []})
            route["special" if special != -1 else "plain"].append(
                [seed, opening, asdict(a), asdict(current.tables[table][key])])
    return groups


def audit_fifth(base, current):
    """Require identical observable pre-draft play, not identical later play."""
    check(base.checkpoints and current.checkpoints and base.checkpoints.keys() == current.checkpoints.keys(),
          "Expected two complete sets of fifth-room checkpoints")
    test = json.loads((current.directory / "Tests.json").read_text("utf-8-sig"))
    contract = [t for t in test["tests"] if t["fullTestPath"] == "PixelShift.Perks.FirstBossDraft"]
    check(len(contract) == 1 and contract[0]["state"] == "Success"
          and not contract[0]["errors"] and not contract[0]["warnings"], "FirstBossDraft did not pass")
    table_rows = []
    seen = set()
    for table, keyed in current.tables.items():
        entered = take = skip = two_before = three_after = 0
        for key, b in keyed.items():
            a = base.tables[table][key]
            old, old_hash = base.checkpoints[table, key]
            new, new_hash = current.checkpoints[table, key]
            site = f"{table} {key}"
            check(old == new and min(a.clear, 5) == min(b.clear, 5),
                  f"{site} first-five mismatch in {[c for c,x,y in zip(CHECKPOINT,old,new) if x != y]}")
            if b.clear < 5:
                check(old_hash == new_hash and not b.fifth and len(b.projectiles) == 1,
                      f"{site} changed before first boss was cleared")
                continue
            entered += 1
            candidate, accepts = b.fifth
            seen.add((key[2], candidate))
            two_before += len(a.projectiles) >= 2
            three_after += len(b.projectiles) == 3
            if accepts:
                take += 1
                check(candidate != key[2] and candidate in b.projectiles, f"{site} missing predicted projectile")
            else:
                skip += 1
                check(old_hash == new_hash and len(b.projectiles) == 1, f"{site} changed on firepower policy")
        table_rows.append([table, len(keyed), len(keyed)-entered, entered, skip, take, two_before, three_after])
    check(len(seen) == 6, "Missing ordered projectile combinations")
    # Neither separate CSV contains the primary tables' projectile counters.
    # VortexEdge includes five room times. PerkRoutes has only whole-run results.
    check(len(base.edge) == len(current.edge) == 144 and len(base.perk_routes) == len(current.perk_routes) == 720,
          "Missing dedicated experiments")
    keys = ("seed", "opening", "opening_taken", *PORTS[:5], *EDGE_CLOCKS, *EDGE_DISTANCES,
            "hurt1", "hurt2", "hurt3", "taken_damage1", "taken_damage2", "taken_damage3")
    for old, new in zip(base.edge, current.edge):
        for a, b in zip(old, new):
            check(all(a[k] == b[k] for k in keys) and (a["zone"] > 5) == (b["zone"] > 5)
                  and (a["zone"] > 5 or a == b), f"VortexEdge pre-draft difference at {a['seed']}")
    delayed = []
    for a, b in zip(base.perk_routes, current.perk_routes):
        check(all(a[k] == b[k] for k in ("seed", "weapon", "opening", "first_card", "strategy"))
              and (a["zone"] > 5) == (b["zone"] > 5) and (a["zone"] > 5 or a == b),
              f"PerkRoutes pre-draft difference at {a['seed']}")
        check(b["acquired_room"] != 5 and
              (a["acquired_room"] == b["acquired_room"] or
               all(r["acquired_room"] == 0 or r["acquired_room"] >= 5 for r in (a, b))),
              f"PerkRoutes unexpected early card or fifth-room support pick at {a['seed']}")
        if a["acquired_room"] == 5:
            delayed.append(b["acquired_room"])
    totals = [sum(row[i] for row in table_rows) for i in range(1, len(table_rows[0]))]
    n, early, reached, skipped, selected, two, three = totals
    message = (f'五张主表的 {n:,} 对记录中，前五关逐关用时、首击、首杀、前三关选牌和受击记录均相同。'
               f'未通过第 5 关的 {early:,} 对和通过后优先火力的 {skipped:,} 对，整行数据都相同。'
               f'通过第 5 关的 {reached:,} 对中，整局至少两种弹道生效的记录从 {two:,} 条增至 {selected:,} 条，'
               f'其中 {three:,} 条三种都生效。重复对照也计入核验，不能将这些记录视为独立开局。')
    html = ''.join('<tr>'+''.join(f'<td>{value}</td>' for value in row)+'</tr>' for row in table_rows)
    later = "、".join(f"第 {room} 关 {delayed.count(room)} 条" for room in sorted(set(delayed) - {0}))
    tradeoff = (f'在单独的四张新卡优先选牌试验中，DirectI 有 {len(delayed)} 条记录在第 5 关拿到目标卡。'
                f'同一批记录在 DirectJ 的取得时间为{later}，另有 {delayed.count(0)} 条到结束都没拿到。'
                '每局号会分别用三把武器和四种优先路线重跑，不能据此推算玩家遇到某张卡的概率。')
    return message, html, tradeoff


def fifth_headline(groups):
    rows = [r for profile in MAIN for r in groups["Lineup"][profile]["plain"]]
    passed = [r for r in rows if r[3]["clear"] >= 5]
    counts = [sum(len(r[i]["projectiles"]) >= 2 for r in passed) for i in (2, 3)]
    wins = [sum(r[i]["clear"] == 15 for r in passed) for i in (2, 3)]
    gained = sum(r[2]["clear"] < 15 == r[3]["clear"] for r in rows)
    lost = sum(r[3]["clear"] < 15 == r[2]["clear"] for r in rows)
    result = (f'三把武器常规路线共 {len(rows)} 对开局，两轮都通过第 5 关的有 {len(passed)} 对。'
              f'整局至少两种弹道生效的局数从 {counts[0]} 增至 {counts[1]}，通关从 {wins[0]} 增至 {wins[1]}。'
              f'按局号和开局配对，{gained} 局转胜，{lost} 局转败。')
    def room_rate(room, side):
        reached = sum(r[side]["clear"] >= room - 1 for r in rows)
        lost = sum(r[side]["clear"] == room - 1 for r in rows)
        return f"{lost / reached:.1%}" if reached else "未到达"
    rates = "，".join(f"第 {k} 关从 {room_rate(k,2)} 变为 {room_rate(k,3)}" for k in (7, 9, 15))
    evidence = f"前五关的过关结果逐局相同。只看进入各关的对局，阵亡率在{rates}。"
    return result, evidence


def short(rows):
    minutes = sum(r["sec"] for r in rows) / 60
    return {
        "first": sum(r["clear"] < 3 for r in rows),
        "boss": sum(r["clear"] >= 5 for r in rows),
        "wins": sum(r["clear"] == 15 for r in rows),
        "hits": sum(r["hits"] for r in rows) / minutes,
        "stuck": sum(bool(r["stalls"]) for r in rows),
        "stalls": sum(r["stalls"] for r in rows),
        "damage": sum(r["damage"] for r in rows) / minutes,
    }


def summary(groups):
    lines = []
    for profile in MAIN + ("retarget",):
        tool = PROFILES[profile] if equipment(profile) == 0 else TOOLS[equipment(profile)]
        for path, name in (("plain", "常规"), ("special", "专属")):
            group = groups["Lineup"][profile][path]
            a, b = [short([row[v] for row in group]) for v in (2, 3)]
            metrics = [f'{a[k]} → {b[k]}' for k in ("first", "boss", "wins")]
            metrics.extend([f'{a["hits"]:.2f} → {b["hits"]:.2f}',
                            f'{a["damage"]:.1f} → {b["damage"]:.1f}', f'{b["stuck"]}'])
            button = f'<button data-profile="{profile}" data-path="{path}">{tool} · {name}</button>'
            lines.append('<tr><td>' + button + '</td>' + ''.join(f'<td>{v}</td>' for v in metrics) + '</tr>')
    return '\n'.join(lines)


def manifest(*archives):
    rows = []
    for archive in archives:
        for table, size, digest in archive.sources:
            rows.append(f'<tr><td>{archive.label}</td><td>{table}.csv</td><td>{size:,}</td>'
                        f'<td><code>{digest}</code></td></tr>')
    return '\n'.join(rows)


def assessment(groups):
    matches = [row for profile in MAIN for row in groups["Lineup"][profile]["plain"]]
    n = len(matches)
    old, new = ([r[i] for r in matches] for i in (2, 3))
    a, b = short(old), short(new)
    worse = sum(x["clear"] >= 3 > y["clear"] for x, y in zip(old, new))
    better = sum(y["clear"] >= 3 > x["clear"] for x, y in zip(old, new))
    peak = max(range(3), key=lambda stage: sum(r["clear"] == stage for r in new))
    count = sum(r["clear"] == peak for r in new)
    arrival = sum(r["clear"] >= peak for r in new)
    result = (f'三把武器共 {n} 局，前三关阵亡从 {a["first"]} 局变为 {b["first"]} 局。'
              f'其中第 {peak + 1} 关有 {arrival} 局到达，{count} 局阵亡。' if count else
              f'三把武器共 {n} 局，本轮全部通过前三关。')
    wins = [sum(row[3]["clear"] == 15 for row in groups["Lineup"][p]["plain"]) for p in MAIN]
    result += '本轮每把各跑 288 局，' + '、'.join(f'{name}通关 {w} 局' for name, w in zip(TOOLS, wins)) + '。'
    evidence = (f'只有本轮通过前三关的有 {better} 局，只有上轮通过的有 {worse} 局。'
                f'全程每分钟实扣从 {a["damage"]:.1f} 点变为 {b["damage"]:.1f} 点。'
                f'通过第 5 关从 {a["boss"]} 局变为 {b["boss"]} 局，'
                f'通过第 12 关从 {sum(x["clear"] >= 12 for x in old)} 局变为 {sum(x["clear"] >= 12 for x in new)} 局。'
                f'最终通关从 {a["wins"]} 局变为 {b["wins"]} 局。')
    whale = list(KINDS).index("whale") * 3
    def whale_stats(rows):
        tries, hits, points = [sum(r["enemies"][whale+i] for r in rows) for i in range(3)]
        total = sum(r["damage"] for r in rows)
        return (f'{hits / tries:.1%}' if tries else '无落点',
                f'{points / total:.1%}' if total else '无实扣')
    before, after = whale_stats(old), whale_stats(new)
    harm = (f'落圈造成实扣的比例从 {before[0]} 变为 {after[0]}，'
            f'占全程实扣点数的比例从 {before[1]} 变为 {after[1]}。')
    deaths = [r for r in new if r["clear"] < 3]
    if deaths:
        harm += f'只看本轮前三关阵亡的 {len(deaths)} 局，投递鲸占实扣点数的 {whale_stats(deaths)[1]}。'
    movement = (f'这 {n} 局中，{b["stuck"]} 局记录到长时间卡位，共 {b["stalls"]} 次。'
                if b["stuck"] else f'这 {n} 局未记录到长时间卡位。')
    return result, evidence, harm + movement


def stage_profile(groups):
    rows = []
    for tool, profile, standard, fast in zip(TOOLS, MAIN, SHOTS, FAST):
        matches = groups["Lineup"][profile]["plain"]
        runs = [row[3] for row in matches]
        def losses(room):
            n = sum(r["clear"] >= room - 1 for r in runs)
            lost = sum(r["clear"] == room - 1 for r in runs)
            return f"{lost} / {n}" if n else "未到达"
        def speed(p):
            policies = groups["Policies"][p]["plain"]
            return f'{sum(r[3]["clear"] == 15 for r in policies)} / {len(policies)}'
        by_card = [str(sum(r[3]["clear"] == 15 and r[1] == op for r in matches)) for op in OPENINGS]
        values = [tool, " / ".join(by_card), *(losses(i) for i in (3, 5, 6, 15)), speed(standard), speed(fast)]
        rows.append("<tr>" + "".join(f"<td>{v}</td>" for v in values) + "</tr>")
    return "\n".join(rows)


def advice(groups):
    routes = [[r[3] for r in groups["Lineup"][profile]["plain"]] for profile in MAIN]
    weakest = min(range(len(TOOLS)), key=lambda i: (short(routes[i])["wins"], sum(r["clear"] for r in routes[i])))
    runs = routes[weakest]
    peak = max(range(15), key=lambda k: sum(r["clear"] == k for r in runs))
    lost = sum(r["clear"] == peak for r in runs)
    reached = sum(r["clear"] >= peak for r in runs)
    slow = [r[3] for r in groups["Policies"]["learning"]["plain"]]
    if lost:
        focus = (f'{TOOLS[weakest]}常规路线通关最少，第 {peak + 1} 关损失最多，'
                 f'到达 {reached} 局，阵亡 {lost} 局。先在这关对照横移和绕箱，记录落圈与其他攻击是否同时封路。')
    else:
        focus = '常规组全部通过。复测时逐步减慢横移，记录首次连续受击发生在哪一关。'
    return (f'<strong>优先复测</strong>　{focus}慢移且瞄准误差较大的赤隼另跑 {len(slow)} 局，'
            f'前三关阵亡 {short(slow)["first"]} 局。快移赤隼同时降低了瞄准误差，双曜和潮汐的快移组只改移动速度。')


def edge_summary(label, pairs):
    """All comparisons in this panel stay within one version of the game."""
    def earlier(k):
        return sum(b[k] >= 0 and (a[k] < 0 or b[k] < a[k]) for a, b in pairs)

    def table_row(values):
        return '<tr>' + ''.join(f'<td>{v}</td>' for v in values) + '</tr>'

    def progress(group, room):
        return ' → '.join(str(sum(pair[i]['won'] or pair[i]['zone'] > room for pair in group)) for i in (0, 1))

    def typical(rows, key, scale=1):
        values = [row[key] / scale for row in rows if row[key] >= 0]
        return f'{median(values):.3f}' if values else '未发生'

    by_card = []
    for op, name in {0: "三种开局", **OPENINGS}.items():
        matched = [(a, b) for a, b in pairs if not op or a["opening"] == op]
        lost = sum(a["won"] > b["won"] for a, b in matched)
        gained = sum(a["won"] < b["won"] for a, b in matched)
        by_card.append(table_row([name, len(matched), *(progress(matched, k) for k in (3, 5, 6, 10, 15)),
                                  lost, gained]))
    timings = []
    for i, name in enumerate(("距离内开火", "边缘可达即开火")):
        rows = [pair[i] for pair in pairs]
        shots = sum(r["vortex_shots"] for r in rows)
        extra = sum(r["early_shots"] for r in rows)
        rate = f'{sum(r["main_vortex_hits"] for r in rows) / shots:.3f}' if shots else '无记录'
        times = [typical(rows, key) for key in ("first_fire_time", "first_hit_time", "first_kill_time")]
        distance = [typical(rows, key, 100) for key in ("first_fire_d", "first_fire_origin_distance")]
        timings.append(table_row([name, *times, *distance, f'{extra:,} / {shots:,}', rate]))
    n = len(pairs)
    advanced = [earlier(k) for k in ("first_fire_time", "first_hit_time", "first_kill_time")]
    speed = ('每对都更早出手、更早命中，也更早击败首只敌人。' if min(advanced) == n else
             f'{advanced[0]} 对更早出手，{advanced[1]} 对更早命中，{advanced[2]} 对更早击败首只敌人。')
    report = f'{label} 的 {n} 对记录中，{speed}通关局数为 {progress(pairs, 15)}。'
    by_seed = {seed: [] for seed in CONTROL}
    for a, b in pairs:
        by_seed[a["seed"]].append(b["won"] - a["won"])
    gain = sum(sum(changes) > 0 for changes in by_seed.values())
    loss = sum(sum(changes) < 0 for changes in by_seed.values())
    mixed = [s for s, changes in by_seed.items() if 1 in changes and -1 in changes]
    recovered = sum(a["zone"] <= 3 < b["zone"] for a, b in pairs)
    dropped = sum(a["zone"] > 3 >= b["zone"] for a, b in pairs)
    detail = (f'每个局号合并三种开局后，{gain} 个局号的胜场增加，{loss} 个减少，'
              f'{len(by_seed)-gain-loss} 个持平。单看第 3 关，{recovered} 对由失败变为通过，{dropped} 对由通过变为失败。')
    if mixed:
        detail += f'有 {len(mixed)} 个局号在不同开局下出现相反的胜负变化，可从局号 {mixed[0]} 开始复测。'
    html = (f'<p class="note"><strong>{report}</strong></p>'
            '<div class="scroll" tabindex="0"><table><thead><tr><th>首波强化</th><th>配对数</th>'
            '<th>过第 3 关</th><th>过第 5 关</th><th>过第 6 关</th><th>过第 10 关</th>'
            '<th>通关</th><th>仅距离内胜</th><th>仅边缘胜</th></tr></thead>'
            f'<tbody>{"".join(by_card)}</tbody></table></div><p>{detail}</p>'
            '<div class="scroll" tabindex="0"><table><thead><tr><th>开火条件</th>'
            '<th>首发（秒）</th><th>首击（秒）</th><th>首杀（秒）</th><th>角色距离（米）</th>'
            '<th>发射点距离（米）</th><th>提前发射 / 总发</th><th>每发主风命中</th></tr></thead>'
            f'<tbody>{"".join(timings)}</tbody></table></div>')
    return report, html


def route_summary(label, rows):
    normal = {(r["seed"], r["weapon"]): r for r in rows if r["strategy"] == "baseline"}
    wins = sum(r["won"] for r in normal.values())
    metrics, damage_rows = [], []
    for key, name in PERK_NAMES.items():
        runs = [r for r in rows if r["strategy"] == key]
        picked = [r for r in runs if r["acquired"]]
        active = sum(r["target_hits"] > 0 for r in picked)
        matched = [(normal[r["seed"], r["weapon"]], r) for r in runs]
        gains = sum(a["lost"] and b["won"] for a, b in matched)
        losses = sum(a["won"] and b["lost"] for a, b in matched)
        middle = median(r["acquired_room"] for r in picked) if picked else None
        damage = median(r["target_damage"] for r in picked) if picked else None
        values = [name, f"{len(picked)} / {len(runs)}", active, len(picked) - active,
                  f"{middle:g}" if picked else "—", f"{damage:,.1f}" if picked else "—",
                  f'{wins} → {sum(r["won"] for r in runs)}', gains, losses,
                  sum(r["timed_out"] for r in runs)]
        metrics.append("<tr>" + "".join(f"<td>{v}</td>" for v in values) + "</tr>")
        # A control may pick up the same card naturally. Include every run in
        # both arms, even when it ended before the first eligible draft.
        def contact_totals(arm):
            hits = [r[key + "_hits"] for r in arm]
            points = sum(r[key + "_damage"] for r in arm)
            return (sum(h > 0 for h in hits), f"{sum(hits):,}", f"{points:,.1f}", f"{points/len(hits):,.1f}")
        before, after = contact_totals(normal.values()), contact_totals(runs)
        columns = [name, *(f"{a} → {b}" for a, b in zip(before, after))]
        damage_rows.append("<tr>" + "".join(f"<td>{v}</td>" for v in columns) + "</tr>")
    text = "，".join(f'{title} {sum(r["acquired"] for r in rows if r["strategy"] == name)}'
                    for name, title in PERK_NAMES.items())
    return (f'{label} 每条优先路线各跑 {len(normal)} 局，实际拿到的局数为{text}。',
            ''.join(metrics), ''.join(damage_rows))


FIFTH_PANEL = """
<section id="fifthPanel" aria-labelledby="fifth">
<h2 id="fifth">第五关后，第二种弹道有多少局真正生效？</h2>
<p>DirectJ 击败首位首领后，如果只持有一种弹道，首次选牌会提供一种未持有的弹道，同时保留火力和生存选项。玩家可以跳过、改拿专属或重抽。重抽恢复常规候选。</p>
<p class="small">下表沿用上方的打法、路线和开局，只看两轮都通过第 5 关的配对。下方两个筛选仅作用于本节。箭头从 DirectI 指向 DirectJ。</p>
<div class="lab-control">
<label>第 5 关选牌策略<select id="fifthPlan"><option value="all">全部过关组</option>
<option value="take">优先效果，选弹道</option><option value="skip">优先火力，跳过弹道</option></select></label>
<label>推算的候选弹道<select id="fifthPick"><option value="0">全部</option>
<option value="5">分叉弹</option><option value="6">大号弹</option><option value="7">追踪弹</option></select></label>
<button id="fifthReset" type="button">重置本节</button></div>
<p id="fifthInfo" class="note" aria-live="polite"></p>
<div class="scroll" tabindex="0"><table><thead><tr><th>开局 → 候选</th><th>配对数</th><th>J 选弹道</th>
<th>至少两种生效</th><th>三种生效</th><th>过第 10 关</th><th>通关</th><th>转胜</th><th>转败</th></tr></thead>
<tbody id="fifthRows"></tbody></table></div>
<p id="fifthSeeds" class="small"></p>
<div class="scroll" tabindex="0"><table><thead><tr><th>关卡</th><th>到达</th><th>本关阵亡</th>
<th>本关阵亡率</th><th>累计通过</th><th>仅旧版通过</th><th>仅新版通过</th></tr></thead>
<tbody id="fifthRoomRows"></tbody></table></div>
<div class="actions"><button type="button" id="fifthCases">按局号查看这些配对</button>
<button type="button" id="fifthLoss">只看转败</button><button type="button" id="fifthGain">只看转胜</button></div>
<p class="muted">分叉按产生副弹、大号按发出放大弹体、追踪按实际转向计数。两种或三种生效指整局出现相应计数，不能确定首次触发时刻或每发都叠加。CSV 只记录前三关选牌。第 5 关候选和选择按局号与脚本推算，随后选牌也会变化，不能把胜负差归给一张牌。</p>
<p id="fifthTradeoff"><strong>其他强化会推迟多久？</strong>　@@TRADEOFF@@ <a href="#perks">核对四条路线</a></p>
<details><summary>核对前五关、推算方法与有效范围</summary>
<p id="fifthAudit">@@AUDIT@@</p>
<div class="scroll" tabindex="0"><table><thead><tr><th>主表</th><th>配对数</th><th>未过第 5 关</th>
<th>过第 5 关</th><th>优先火力</th><th>优先效果</th><th>I 至少两种</th><th>J 三种</th></tr></thead>
<tbody id="fifthProof">@@AUDIT_ROWS@@</tbody></table></div>
<p>候选按归档的 <code>ShiftRules.cpp</code> 与 UE 5.9 的随机数规则复算。用局号加 4 × 1337 + 123 初始化随机流，首次抽取在另外两种弹道中选一种。<code>ShiftTests.cpp</code> 中的自动打法不会重抽。Lineup 的 96 个局号中，每三个局号的第一个在本关优先火力，另两个优先效果。其他四份主表本关优先效果。所有优先效果的过关记录都核对到候选弹道的实际触发计数。</p>
<p>归档的 <code>PixelShift.Perks.FirstBossDraft</code> 已通过。测试用 96 个种子各试三种开局，覆盖跳过、重抽、专属和已有两种弹道的情况。主表只导出前三关的分关受击，不能核对第 4、5 关的单关扣血。潮汐专项另核对前五关用时。四张新卡的路线表没有分关用时，只核对过关状态和未过第五关的整行记录。</p>
</details></section>
"""


PERK_PANEL = """
<section aria-labelledby="perks">
<h2 id="perks">优先拿一张新卡，会改变多少局的结果？</h2>
<p class="note" id="perkIntro">@@PERK_INTRO@@</p>
<p>每版用同一批 48 个局号，每个局号固定一种开局，三把武器各跑常规和四条优先路线，共 720 局。常规的 144 局也在主表里。每条优先路线都在第 2 关结束后开始等目标卡自然出现，第一次看到就选，没出现时照常选牌。</p>
<div class="lab-control"><label>试验档案<select id="perkVersion"></select></label>
<label>武器<select id="perkTool"></select></label><label>首波强化<select id="perkOpening"></select></label>
<button id="perkReset" type="button">重置筛选</button></div>
<p id="perkGroup" class="small" aria-live="polite"></p>
<div class="scroll" tabindex="0"><table><thead><tr><th>优先路线</th><th>拿到 / 开局</th>
<th>打出伤害</th><th>拿到未命中</th><th>拿到关卡中位数</th><th>伤害中位数</th>
<th>通关 · 常规 → 优先</th><th>转胜</th><th>转败</th><th>超时</th></tr></thead>
<tbody id="perkRows">@@PERK_ROWS@@</tbody></table></div>
<p class="muted">命中与伤害只算目标卡自身的记录。伤害中位数按拿到该卡的局计算，包含零伤害。通关数覆盖所有开局。转胜和转败按同一局号、武器与开局逐对核算。常规路线也可能选中同一张卡，不能据此推算单张卡的独立增益或第一次触发的手感。</p>
<details><summary>同一张卡在常规和优先路线各打出多少伤害？</summary>
<p class="small">箭头从常规指向优先。每局伤害按所有开局取平均，包括没拿到卡的局。两边的选牌时机和存活时间都可能不同。</p>
<div class="scroll" tabindex="0"><table><thead><tr><th>强化</th><th>命中局数</th><th>命中次数</th>
<th>实际伤害</th><th>每局伤害</th></tr></thead><tbody id="perkDamageRows">@@PERK_DAMAGE@@</tbody></table></div></details>
<details><summary>按局号核查选牌与胜负变化</summary>
<div class="lab-control"><label>优先选牌<select id="perkStrategy"></select></label>
<label>对局结果<select id="perkOutcome"><option value="all">全部</option><option value="gain">常规失败，优先通关</option><option value="loss">常规通关，优先失败</option>
<option value="active">拿到并打出伤害</option><option value="quiet">拿到未命中</option><option value="absent">没拿到</option><option value="timeout">超时</option></select></label></div>
<div class="actions"><button type="button" id="perkPrev">上一组</button><label>局号与开局 <select id="perkPick"></select></label><button type="button" id="perkNext">下一组</button></div>
<p class="small" aria-live="polite" id="perkStatus"></p>
<div class="scroll" tabindex="0"><table><thead><tr><th>路线</th><th>首次提供</th><th>拿到</th><th>结果</th><th>耗时（秒）</th><th>剩余生命</th>
<th>旋转护刃</th><th>火焰脚印</th><th>弱点落雷</th><th>支援机</th></tr></thead><tbody id="perkCases"></tbody></table></div>
<p class="muted">首次提供与拿到的数值为关卡编号，记录该关的结算选牌。常规路线未指定目标，前两列不适用。最后四列分别显示该效果的命中次数和实际伤害。</p>
</details></section>
"""

MAIN_EFFECTS = """
<section id="mainPerks" hidden><h3>当前打法下的四张新卡</h3>
<p class="small" id="mainPerkNote"></p>
<div class="scroll" tabindex="0"><table><thead><tr><th>档案与强化</th><th>命中局 / 开局</th><th>命中次数</th><th>实际伤害</th><th>每局伤害</th></tr></thead><tbody id="mainPerkRows"></tbody></table></div>
<p class="muted">主表只列前三关的选牌，无法确定整局拿到了哪些卡。每局伤害用实扣总和除以全部开局。<a href="#perks">查看单独的选牌试验</a>，区分没有拿到和拿到未命中。</p>
<details><summary>第 2 关结束时换了哪张牌？第 3 关的压力有何变化？</summary>
<p class="small" id="draftNote"></p>
<div class="scroll" tabindex="0"><table><thead><tr><th>第 2 关选牌</th><th>配对数</th><th>第 3 关阵亡</th>
<th>第 3 关每局实扣</th><th>通关</th><th>转胜</th><th>转败</th></tr></thead><tbody id="draftRows"></tbody></table></div>
<p class="muted">只纳入两轮都进入第 3 关的配对。同牌只表示这一关选择相同，后续抽牌和选牌仍可能不同。转胜和转败按第 15 关是否通关计算。</p>
</details></section>
"""


EDGE_PANEL = """
<section aria-labelledby="edge"><h2 id="edge">潮汐能更早打中第一下吗？</h2>
<p>每份 <code>VortexEdge.csv</code> 单独比较同一版本的两种开火判断。48 个局号各试三种开局，每种打法各 144 局，共 288 条记录。距离对照中有 48 条也出现在主表，本节不并入主表。</p>
<p>以下箭头只比较开火条件。左边等角色与目标的水平距离小于 11 米再开火。右边还允许在主水龙卷边缘能碰到敌人、路径可见时提前开火。两边风眼最多飞 11 米，瞄准误差和走位规则相同。脚本整局都用各自的判断，胜负变化不能单独归因于第一发。</p>
@@EDGE_SUMMARIES@@
<p class="muted">时间与距离均取中位数，未发生的事件不参与计算。角色距离是首发前到敌人的水平距离，发射点距离是首发位置到目标中心的直线距离。两者都不等于风眼飞行距离。提前发射统计全程在 11 米以外发出的主水龙卷。每发命中用主风总命中次数除以主风发数，包括持续伤害，排除分叉副风。</p>
<details><summary>逐对查看提前开火改变了哪些局号</summary>
<div class="lab-control"><label>试验档案<select id="edgeVersion"></select></label>
<label>首波强化<select id="edgeOpening"></select></label>
<label>对局结果<select id="edgeOutcome"><option value="all">全部</option><option value="gain">仅边缘胜</option><option value="loss">仅距离内胜</option><option value="both">都通关</option><option value="neither">都阵亡</option><option value="third">通过第 3 关的结果不同</option><option value="mixed">同一局号既有转胜也有转败</option></select></label></div>
<div class="actions"><button id="edgePrev" type="button">上一对</button><label>局号和开局 <select id="edgePick"></select></label><button id="edgeNext" type="button">下一对</button></div>
<p class="small" aria-live="polite" id="edgeStatus"></p>
<div class="scroll" tabindex="0"><table><thead><tr><th>开火条件</th><th>结果</th><th>首发 / 首击 / 首杀（秒）</th><th>前 3 关逐关实扣</th><th>提前发射 / 总发</th><th>每发主风命中</th><th>首领弱点命中</th><th>卡位</th></tr></thead><tbody id="edgeCases"></tbody></table></div>
</details></section>
"""


PAGE = """<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="pressure-rounds" content="@@OLD@@,@@NEW@@">
<meta name="pressure-prior" content="@@PRIOR@@">
<meta name="pressure-earlier" content="@@EARLIER@@">
<title>@@TITLE@@ · 夜班退货</title><link rel="stylesheet" href="../site.css">
<style>
main{font-variant-numeric:tabular-nums}
.intro{display:grid;grid-template-columns:1.2fr 1fr;gap:1.5em;padding:1.1em 0;border-top:1px solid var(--rule)}
.intro p{margin:0}.intro strong{display:block;color:var(--teal);margin-bottom:.25em}
.scroll table{display:table;white-space:nowrap;width:100%;margin:0}
.scroll{margin:1em 0 1.4em}.scroll td,.scroll th,.scroll td:first-child,.scroll td:last-child,.scroll th:first-child{
 min-width:auto;padding:.68em .8em;text-align:right}
.scroll td:first-child,.scroll th:first-child{text-align:left}
.scroll button{padding:4px 9px;font-size:.88rem;color:var(--teal);font-weight:650}
#summary button{width:100%;text-align:left}#summary tr:nth-child(odd) td{border-top:1px solid #b5cccb}
.panel{background:var(--dark);color:#f1faf7;padding:clamp(15px,2.5vw,28px);margin:1.25em 0;box-shadow:0 4px 0 #b9d2d2}
.panel label{font-size:.86rem;display:block;color:#c4dce7}.panel p{max-width:none;margin:0}
.panel select,.panel button{background:#18364c;color:#fff;border:1px solid #6c8ca0;border-radius:4px;line-height:1.5}
.panel select{font-size:.94rem;width:100%;margin-top:.32em;padding:10px}
.panel button{padding:5px 10px}.panel button:hover{background:#295672}.panel button:disabled{opacity:.4;cursor:default}
.panel select:disabled{opacity:.75}.filters{display:grid;grid-template-columns:1.55fr 1.18fr 1fr .8fr;gap:12px}
.panel .small,.panel small{color:#c2d7e5}.panel .actions{gap:8px 15px}
#legend{display:flex;flex-wrap:wrap;justify-content:space-between;gap:6px;margin:1.6em 0 .45em}
#legend b{display:inline-flex;align-items:center;gap:8px}#legend b:before{content:"";display:inline-block;width:24px;border-top:3px solid #94f8c0}
#legend .old:before{border-top:3px dashed #ffb27c}
#plot{width:100%;display:block;margin:0 0 .9em;cursor:crosshair}
.stage{display:grid;grid-template-columns:auto minmax(0,1fr) auto;gap:15px;align-items:center;margin-bottom:1em}
.stage input{accent-color:#a3efbf}
.readouts{display:grid;grid-template-columns:1fr 1fr;gap:14px;margin:.6em 0}
.readouts div{padding:.8em 0;border-top:1px solid #3b5665}.readouts b{display:block;font-size:1.12em}
.panel h3{margin:.4em 0;color:#f9f3d9}.readouts div:first-child b{color:#ffbf91}.readouts div:last-child b{color:#94f8c0}
table .meter{display:inline-block;width:clamp(48px,8vw,104px);background:#d5e2de;height:.55em;margin-right:8px}
.meter i{display:block;height:100%;background:var(--teal)}
.lab-control{display:flex;flex-wrap:wrap;align-items:center;gap:10px 20px;margin-bottom:.8em}
.lab-control select{margin-left:6px;padding:7px 10px;max-width:100%}
.facts{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));padding:1em 0;gap:12px;border-block:1px solid var(--rule);margin:.9em 0}
.facts strong{display:block;font-size:clamp(1rem,2.1vw,1.45rem);color:var(--teal);line-height:1.5}
details .scroll{margin-bottom:0}summary{line-height:1.6}
code{overflow-wrap:anywhere}#proof code{white-space:normal;word-break:break-all}
#proof td:last-child{min-width:12em;text-align:left}
@media(max-width:860px){.filters{grid-template-columns:1fr 1fr}.intro{grid-template-columns:1fr;gap:.7em}}
@media(max-width:650px){
 .scroll:after{content:"左右滑动查看各列";display:block;position:sticky;left:0;color:var(--grey);font-size:.8rem;margin-top:5px}
 .facts{grid-template-columns:1fr}.facts>div{display:flex;flex-wrap:wrap;justify-content:space-between;gap:6px}
 .readouts{gap:9px}.readouts b{font-size:.97em}.panel select{font-size:.89rem;padding:8px 4px}
 .scroll td:first-child,.scroll th:first-child{position:sticky;left:0;box-shadow:1px 0 #c6d3d5}
 .scroll tr:nth-child(odd) td:first-child{background:var(--white)}
 .scroll td,.scroll th{font-size:.85rem}.scroll button{white-space:normal;max-width:9em}
 .filters{grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}.filters label:first-child,.filters label:nth-child(2){grid-column:1/-1}
 .stage{gap:9px}.lab-control select{margin-left:0}.panel .actions{font-size:.84rem}
}
@media print{
 .panel{print-color-adjust:exact;-webkit-print-color-adjust:exact}.scroll{overflow:visible}
 .scroll td,.scroll th,.scroll td:first-child,.scroll th:first-child,.scroll td:last-child{padding:4px;font-size:8pt}
 #summary button{display:inline;color:black;border:none;font-size:8pt;padding:0}.stage{display:none}
}
</style></head><body><main>
<nav><a href="./index.html">实机验收</a><a href="./play.html">试玩指南</a><a href="./build.html">构建记录</a>
<a href="#lab">生存曲线</a>@@FIFTH_LINK@@<a href="#timing">命中与强化</a>@@PERK_LINK@@<a href="#enemy">各类敌人</a><a href="#stuck">卡位复测</a>@@EDGE_LINK@@<a href="#source">数据来源</a></nav>
<header><p class="eyebrow">05　/　规则模拟　·　<span data-old>@@OLD@@</span> → <span data-new>@@NEW@@</span></p>
<h1 id="reportTitle">@@TITLE@@</h1>
<div id="periods" hidden class="lab-control"><label>主表对照<select id="period"></select></label><span class="small">保留当前打法与开局。专项试验另选档案。</span></div>
<p class="lead" id="verdict" aria-live="polite">@@VERDICT@@</p></header>
<div class="intro"><p><strong>同一批开局</strong><span id="evidence">@@EVIDENCE@@</span></p>
<p><strong>投递鲸的落圈有多危险</strong><span id="danger">@@DANGER@@</span></p></div>
<p class="muted">主表取赤隼瞄准弱点、双曜常规和潮汐近身控场。每把使用相同的 96 个局号和三种开局。脚本每秒更新 30 次，按固定规则移动、瞄准和选牌。统计仅覆盖主线 15 关，不能推算真人通关率或判断视听反馈。</p>
<h2>哪把武器容易在哪一关停下？</h2>
<p>只看 <span data-new>@@NEW@@</span> 常规选牌。开局列按分叉、大号、追踪排列，每个数字是 96 局中的通关数。关卡列按「阵亡 / 到达」显示。最后两列另取 48 个局号，对照两种移动速度下的通关局数。</p>
<div class="scroll" tabindex="0"><table><thead><tr><th>武器</th><th>分叉 / 大号 / 追踪</th><th>第 3 关</th><th>第 5 关</th><th>第 6 关</th><th>第 15 关</th><th>中速通关</th><th>快移通关</th></tr></thead><tbody id="stageProfile">@@PROFILE@@</tbody></table></div>
<aside class="note" id="advice">@@ADVICE@@</aside>
<h2>分开看三把武器和专属强化</h2>
<p>每行 288 局。箭头从 <span data-old>@@OLD@@</span> 指向 <span data-new>@@NEW@@</span>，最后一列只列新一轮。点击打法查看具体关卡和受击来源。</p>
<div class="scroll" tabindex="0"><table id="summary"><thead><tr><th>武器与路线</th><th>前三关阵亡</th><th>通过第 5 关</th><th>通关</th>
<th>受击 / 分</th><th>实扣点 / 分</th><th>卡位局</th></tr></thead><tbody id="summaryRows">@@SUMMARY@@</tbody></table></div>
<p class="muted">打法名称以 <span data-new>@@NEW@@</span> 为准。常规选择普通强化，专属计划在第 2 关后换取本武器专属，未走到选牌时的败局仍计入。两条路线在选专属前共用相同条件，请勿把它们当成独立样本相加。</p>
<h2 id="lab">从第一关追到最后一关</h2>
<p>曲线显示通过各关的局数占全部开局的比例。点击曲线或拖动滑块，查看到达该关的样本中有多少在本关阵亡。下方实扣、敌人和卡位统计随打法切换。</p>
<noscript><p class="note">打开浏览器的 JavaScript 后可离线筛选全部样本。上表和本轮结论可直接阅读。</p></noscript>
<section class="panel" aria-label="战役生存曲线">
<div class="filters"><label>样本组<select id="suite"></select></label>
<label>武器与打法<select id="profile"></select></label>
<label>选牌路线<select id="route"><option value="plain">常规</option><option value="special">专属</option></select></label>
<label>第一波强化<select id="opening"><option value="0">全部</option><option value="5">分叉弹</option><option value="6">大号弹</option><option value="7">追踪弹</option></select></label></div>
<div id="legend"><div class="actions"><b class="old" data-old>@@OLD@@</b><b data-new>@@NEW@@</b></div><span id="sample" class="small"></span></div>
<svg id="plot" role="img" aria-label="各关通过的局数占所有开局的比例"></svg>
<div class="stage"><button id="prev" aria-label="上一关">−</button><input id="room" type="range" min="1" max="15" value="3" aria-label="查看关卡"><button id="next" aria-label="下一关">＋</button></div>
<div aria-live="polite"><h3 id="stageTitle"></h3><div class="readouts" id="roomRead"></div>
<p id="swing" class="small"></p></div>
</section>
<details><summary>逐关到达、阵亡和累计通过比例</summary>
<div class="scroll" tabindex="0"><table><thead><tr><th>关卡</th><th>旧 · 阵亡 / 到达</th><th>新 · 阵亡 / 到达</th><th>旧 · 累计通过</th><th>新 · 累计通过</th><th>通过率变化</th></tr></thead><tbody id="rooms"></tbody></table></div></details>
@@FIFTH_PANEL@@
<h3 id="openingTitle">前三关实扣</h3>
<p class="small" id="openingNote"></p>
<div class="scroll" tabindex="0"><table><thead id="openingHead"></thead><tbody id="openingRows"></tbody></table></div>
<h2 id="timing">多久打中第一下？专属有没有打出伤害？</h2>
<p id="timingInfo"></p>
<div class="scroll" tabindex="0"><table><thead><tr><th>武器</th><th>样本</th><th>首次命中</th><th>首次击败</th><th>首击到击败</th><th>首击时间 P90</th></tr></thead><tbody id="timingRows"></tbody></table></div>
<p class="muted">从战斗计时开始，首击指第一次对敌人造成伤害，首杀指第一次击败敌人。三列时间取中位数，间隔先逐局相减再取中位数。末列给出首击时间的第 90 百分位。未发生的事件不计入相应时间。首波强化在第一波结束后选择，开局时间不能说明它何时生效。</p>
<div id="specialPanel">
<p id="specialInfo"></p>
<div class="scroll" tabindex="0"><table><thead><tr><th>专属</th><th>拿到</th><th>触发局</th><th>有伤害局</th><th>仅常规通关</th><th>仅专属通关</th><th>两者都通关</th></tr></thead><tbody id="specialRows"></tbody></table></div>
<p class="muted">贯穿弹和弹跳金币按第二次实际命中计触发。持久风暴按主水龙卷停驻计触发，只有延长的时间里命中才计专属伤害。表中能看出专属是否造成过伤害，无法判断第一次触发时的画面和声音是否够清楚。</p>
</div>
@@MAIN_EFFECTS@@
<h2 id="enemy">哪些敌人真正打掉了生命或护盾？</h2>
<div class="lab-control"><label>统计范围<select id="span"><option value="all">全部对局 · 全程</option>
<option value="early">本轮前三关内阵亡 · 全程</option><option value="both">两轮都在前三关内阵亡</option></select></label>
<a href="#lab" id="current"></a></div>
<p class="small" id="scope"></p>
<div class="facts" id="facts"></div>
<p id="hurtInfo"></p><div class="scroll" tabindex="0"><table><thead><tr><th>敌人</th><th>出手</th><th>实扣次数</th><th>实扣 / 出手</th><th>实扣点数</th><th>每分钟实扣</th><th>点数占比</th></tr></thead><tbody id="kinds"></tbody></table></div>
<p class="muted">一次扑击、一次冲锋、每枚光块和每个落点各算一次出手。扇形攻击会记多次。只有生命或护盾真的减少才算实扣，屏障挡住的次数另记。每分钟数值用合计除以总战斗分钟，含波次间隔。抵达后期的局数不同，接触的敌人构成也不同。</p>
<p class="note" id="water"></p>
<h2 id="stuck">敌人绕箱追击时有没有卡住？</h2>
<p id="stallInfo"></p><p class="muted">追击时，敌人在 1.5 秒的检查时间内移出起点不足 32 厘米，就记录一次卡位。连续卡住可能多次计数。表中没有障碍类型、位置和敌人编号。零次也不能排除绕远路、短时堵住或贴墙来回走。</p>
<p>复测时先保留黄箱，引敌人绕过箱角。再打破黄箱走同一路线，对照它能否重新追上来。集装箱两侧都要走一次，尤其注意多只敌人挤在拐角时的表现。</p>
<div class="lab-control"><label>挑选复测局号<select id="focus"><option value="stalls">本轮有卡位</option><option value="drop">原先过前三关，本轮未过</option><option value="recover">原先未过，本轮通过前三关</option>
@@FIFTH_OPTIONS@@
<option value="loss">上轮通关，本轮阵亡</option><option value="gain">上轮阵亡，本轮通关</option>
<option value="late">上轮通关，本轮止步最后三关</option><option id="contrast" value="contrast">一把通关，另两把止步前三关</option><option value="all">全部</option></select></label>
<label>查局号 <input id="seed" type="search" inputmode="numeric" maxlength="10" size="9" placeholder="输入数字"></label><a href="#lab">更换打法 ↑</a></div>
<p class="small" id="casesInfo"></p><div class="scroll" tabindex="0"><table><thead><tr><th>局号</th><th>武器</th><th>开局</th><th>旧结果</th><th>新结果</th><th>第 2 关选牌 · 旧 → 新</th><th>生效弹道 · 旧 → 新</th><th>前 3 关逐关实扣</th><th>落圈实扣</th><th>用时</th><th>实扣次数</th><th>实扣点数</th><th>卡位次数</th></tr></thead><tbody id="cases"></tbody></table></div>
<div class="actions"><button id="back">上一页</button><span class="small" id="page"></span><button id="more">下一页</button></div>
@@PERK_PANEL@@
@@EDGE_PANEL@@
<h2 id="source">怎样复算</h2>
<p>每轮 5 张主表，共 3,696 条记录。按表名、策略、武器、局号、第一波强化和计划专属逐条配对。另核对 192 条重复对照，避免混用不同轮次的数据。不同组不跨组累计。角色操作、选牌和遭遇都可能变化，不能由两轮差值断定某一处改动的独立效果。</p>
<p><code>taken</code> 和 <code>hurt</code> 记录整局受击次数。<code>damage_taken</code> 记录实扣点数，包含护盾并扣除超出剩余生命的部分。@@LIMITS@@</p>
<details><summary>输入表校验值与生成命令</summary>
<p class="small">在项目目录运行。档案位于 <code>Saved/PixelShift/</code> 下，检查命令只复算，不写文件。</p>
<pre>python -B -X utf8 Tools/PixelShift/pressure_lab.py @@PRIOR_ARG@@--base @@OLD@@ --round @@NEW@@
python -B -X utf8 Tools/PixelShift/pressure_lab.py --check</pre>
<div class="scroll" tabindex="0"><table id="proof"><thead><tr><th>档案</th><th>文件</th><th>行数</th><th>SHA-256</th></tr></thead><tbody>@@MANIFEST@@</tbody></table></div></details>
<footer><a href="./index.html">实机验收</a><a href="./play.html">试玩指南</a><a href="./build.html">构建记录</a><a href="../02-fun/risk-gap.html">强化与打法</a><a href="#">回到页首 ↑</a><span>夜班退货　/　压力复盘</span></footer></main>
<script id="model" type="application/json">@@DATA@@</script>
<script>@@SCRIPT@@</script></body></html>
"""


SCRIPT = r"""
'use strict';
const $ = id => document.getElementById(id);
const data = JSON.parse($('model').textContent);
const sum = (rows, read) => rows.reduce((s, x) => s + read(x), 0);
const pct = (n, d) => d ? (100*n/d).toFixed(1)+'%' : '—';
const dec = (n, places=1) => n.toLocaleString('zh-CN',{minimumFractionDigits:places,maximumFractionDigits:places});
const integer = n => n.toLocaleString('zh-CN');
const cells = cols => '<tr>'+cols.map(c=>'<td>'+c+'</td>').join('')+'</tr>';
let names = data.labels;
let matches = [], curves = [], index = 0;

function options(id, map) {
  $(id).replaceChildren(...Object.entries(map).map(([value,name])=>new Option(name,value)));
}
function profileName(){
  return $('profile').selectedOptions[0].textContent+' · '+$('route').selectedOptions[0].textContent
    +' · '+($('opening').value==='0'?'三种开局':$('opening').selectedOptions[0].textContent);
}
function loadProfiles(prefer){
  const suite=$('suite').value;
  const labels=suite==='Dispatch'?data.challenge:data.profiles;
  const available=data.groups[suite];
  const profiles=Object.fromEntries(Object.keys(available).map(p=>[p,labels[p]]));
  if(suite==='Lineup') profiles.combined='三把武器 · 各取一组';
  options('profile',profiles);
  if(profiles[prefer]) $('profile').value=prefer;
  const paired=!!Object.values(available)[0].special.length;
  $('route').disabled=!paired;
  if(!paired) $('route').value='plain';
}
function refresh(){
  const suite=$('suite').value, profile=$('profile').value;
  const profiles=profile==='combined'?data.main:[profile];
  const group=profiles.flatMap(p=>data.groups[suite][p][$('route').value].map(row=>
    [...row, suite==='Dispatch'?'赤隼':data.profiles[p].split(' · ')[0]]));
  const opening=+$('opening').value;
  matches=group.filter(r=>!opening || opening===r[1]);
  const n=matches.length;
  $('sample').textContent=n+' 对 · '+new Set(matches.map(r=>r[0])).size+' 个局号';
  $('current').textContent=profileName()+' ↑';
  curves=[2,3].map(i=>Array.from({length:16},(_,k)=>sum(matches,r=>+(r[i].clear>=k))));
  const [a,b]=curves;
  const deaths=(c,k)=>c[k-1]?(c[k-1]-c[k])+' / '+c[k-1]+' · '+pct(c[k-1]-c[k],c[k-1]):'未到达';
  $('rooms').innerHTML=data.rooms.map((room,idx)=>{
    const k=idx+1, diff=100*(b[k]-a[k])/n;
    return cells([k+' · '+room,deaths(a,k),deaths(b,k),pct(a[k],n),pct(b[k],n),
      (diff>0?'+':'')+diff.toFixed(1)+' 个百分点']);
  }).join('');
  document.querySelectorAll('#summary button').forEach(btn=>btn.setAttribute('aria-pressed',
    $('suite').value==='Lineup' && $('profile').value===btn.dataset.profile &&
    $('route').value===btn.dataset.path && opening===0));
  showStage();
  showOpening();
  showTiming(profiles,opening);
  if(data.perkRoutes) showMainPerks();
  if(data.hasFifth) showFifth();
  showDamage();
  showStalls();
}
function plot(){
  if(!matches.length) return;
  const svg=$('plot'), width=Math.max(270,svg.clientWidth), height=width<500?185:234;
  const x=k=>42+(width-56)*k/15, y=v=>10+(height-38)*(1-v/matches.length);
  const current=+$('room').value;
  let out='';
  for(const p of [0,25,50,75,100]){
    const h=y(matches.length*p/100);
    out+='<path d="M42 '+h+' H'+(width-14)+'" stroke="#374e61"/>';
    out+='<text x="33" y="'+(h+4)+'" text-anchor="end">'+p+'%</text>';
  }
  for(let k=0;k<=15;k++){
    if(k%5===0 && k>0) out+='<path d="M'+x(k)+' 10 V'+(height-28)+'" stroke="#5d6672" stroke-dasharray="3 4"/>';
    if(width>=520||[0,3,5,10,15].includes(k))
      out+='<text x="'+x(k)+'" y="'+(height-6)+'" text-anchor="middle">'+(k||'开始')+'</text>';
  }
  out+='<path d="M'+x(current)+' 6 V'+(height-25)+'" stroke="#f4f6f8"/>';
  for(const i of [1,0]){
    const color=i?'#94f8c0':'#ffb27c';
    const line=curves[i].map((v,k)=>x(k)+','+y(v)).join(' ');
    out+='<polyline points="'+line+'" fill="none" stroke="'+color+'" stroke-width="3" '+(i?'':'stroke-dasharray="6 5"')+'/>';
    out+='<circle cx="'+x(current)+'" cy="'+y(curves[i][current])+'" r="'+(i?6:3.6)+'" fill="'+color+'" stroke="#142637"/>';
  }
  svg.setAttribute('viewBox','0 0 '+width+' '+height);
  svg.innerHTML='<g font-family="inherit" font-size="12" fill="#c2d7e5">'+out+'</g>';
}
function showStage(){
  const k=+$('room').value;
  $('prev').disabled=k===1;
  $('next').disabled=k===15;
  $('stageTitle').textContent='第 '+k+' 关 · '+data.rooms[k-1]+(k%5?'':' · 首领');
  $('room').setAttribute('aria-valuetext',$('stageTitle').textContent);
  $('roomRead').innerHTML=curves.map((c,i)=>{
    const enter=c[k-1], passed=c[k], lost=enter-passed;
    return '<div><small>'+names[i]+'</small><b>'+passed+' 局通过 · '+pct(passed,matches.length)+'</b><small>'+
      (enter?'到达 '+enter+' 局 · 阵亡 '+lost+' 局（'+pct(lost,enter)+'）':'无样本到达本关')+'</small></div>';
  }).join('');
  const lost=sum(matches,r=>+(r[2].clear>=k && r[3].clear<k));
  const gained=sum(matches,r=>+(r[2].clear<k && r[3].clear>=k));
  $('swing').textContent='配对比较截至本关的进度。仅旧版通过 '+lost+' 局，仅新版通过 '+gained+' 局，两轮都通过 '+(curves[1][k]-gained)+' 局。';
  plot();
}

function showOpening(){
  $('openingTitle').textContent='前三关 · 每关实际扣掉多少？';
  $('openingNote').textContent='按实际进入该关的局数计算，包含在本关阵亡的样本。受击、扣量和卡位只算这一关。'+
    (data.roomDetail[0]?'':names[0]+' 未记录分关数据。');
  const heads=['档案与关卡','到达','阵亡','受击局占比','每局受击','每局实扣点数','卡位次数'];
  $('openingHead').innerHTML='<tr>'+heads.map(x=>'<th>'+x+'</th>').join('')+'</tr>';
  let rows='';
  for(let i=0;i<3;i++){
    for(const version of [0,1]){
      if(!data.roomDetail[version]) continue;
      const entrants=matches.map(r=>r[version+2]).filter(r=>r.clear>=i);
      const n=entrants.length, hits=sum(entrants,r=>r.start[i][0]), damage=sum(entrants,r=>r.start[i][1]);
      rows+=cells([names[version]+' · 第 '+(i+1)+' 关',n,sum(entrants,r=>+(r.clear===i)),
        pct(sum(entrants,r=>+(r.start[i][0]>0)),n),
        n?dec(hits/n,2):'—',n?dec(damage/n):'—',n?sum(entrants,r=>r.start[i][2]):'—']);
    }
  }
  $('openingRows').innerHTML=rows;
}
function showTiming(profiles,opening){
  const suite=$('suite').value, source=data.groups[suite];
  const paired=!$('route').disabled;
  $('specialPanel').hidden=!paired;
  const timing=[], special=[];
  const time=(values,n,tail=false)=>{
    if(!values.length) return '无记录';
    values.sort((a,b)=>a-b);
    const size=values.length, mid=Math.floor(size/2);
    const seconds=tail?values[Math.ceil(size*.9)-1]:
      (size%2?values[mid]:(values[mid-1]+values[mid])/2);
    return dec(seconds,3)+' 秒'+(n===size?'':'（'+size+' 局）');
  };
  for(const profile of profiles){
    const tool=suite==='Dispatch'?'赤隼':data.profiles[profile].split(' · ')[0];
    const keep=r=>!opening||r[1]===opening;
    const routes=source[profile][$('route').value].filter(keep);
    const versions=data.oldTiming?[2,3]:[3];
    const clock=(read,tail=false)=>versions.map(i=>{
      const values=routes.map(row=>read(row[i].first)).filter(t=>t>=0);
      return time(values,routes.length,tail);
    }).join(' → ');
    timing.push(cells([tool,routes.length,clock(t=>t[0]),clock(t=>t[1]),
      clock(t=>t[1]<0?-1:t[1]-t[0]),clock(t=>t[0],true)]));
    if(!paired) continue;
    const key=r=>r[0]+'-'+r[1];
    const ordinary=new Map(source[profile].plain.filter(keep).map(r=>[key(r),r[3]]));
    const selected=source[profile].special.filter(keep);
    const effects=selected.map(r=>r[3].effect).filter(Boolean);
    const cleared=(plain,spec)=>sum(selected,r=>+((ordinary.get(key(r)).clear===15)===plain &&
                                                   (r[3].clear===15)===spec));
    special.push(cells([data.specials[tool],effects.length+' / '+selected.length,
      sum(effects,e=>+(e[0]>0)),sum(effects,e=>+(e[1]>0)),cleared(true,false),cleared(false,true),cleared(true,true)]));
  }
  $('timingRows').innerHTML=timing.join('');
  $('timingInfo').textContent=(data.oldTiming?names.join(' → '):names[1])+' · '+profileName()+'。';
  $('specialRows').innerHTML=special.join('');
  $('specialInfo').textContent='在 '+names[1]+' 同一批局号中，对照第 '+(suite==='Lineup'?2:1)+
    ' 关后拿普通强化和拿专属的结果。两种路线都计入，单局只按是否触发、是否造成伤害各计一次。';
}
function showDamage(){
  const scope=$('span').value;
  const list=matches.filter(r=>scope==='all'||(r[3].clear<3 && (scope==='early'||r[2].clear<3)));
  const a=list.map(r=>r[2]), b=list.map(r=>r[3]);
  const minutes=rows=>sum(rows,r=>r.sec)/60;
  const per=(rows,key)=>sum(rows,r=>r[key])/minutes(rows);
  const n=b.length, min=minutes(b);
  const comparable=scope!=='early';
  const explanation=scope==='all'?'全部对局从开局到结束，包含后期敌人。':
    (comparable?'只比较两轮都没过前三关的同一批样本，阵亡关卡和用时可能不同。':'只看新一轮没过前三关的败局。');
  $('scope').textContent=explanation+' '+n+' / '+matches.length+' 局，'+names[1]+' 合计 '+dec(min)+' 分钟。'+
    (scope!=='all'?'这些败局无法代表通过前三关的样本。':'');
  $('water').hidden=!n||!sum(b,r=>r.water[0])||$('profile').value==='combined';
  if(!n){
    $('facts').textContent='当前条件下没有样本。';
    $('hurtInfo').textContent='';
    $('kinds').innerHTML='<tr><td colspan="7">请选择其他统计范围。</td></tr>';
    return;
  }
  const metric=(label,value)=>'<div>'+label+'<strong>'+value+'</strong></div>';
  const side=(key,places,withBaseline)=> (withBaseline?dec(per(a,key),places)+' → ':'')+dec(per(b,key),places);
  const attempts=sum(b,r=>sum(data.kinds.map((_,i)=>r.enemies[3*i]),n=>n));
  const points=sum(b,r=>r.damage), hits=sum(b,r=>r.hits), blocked=sum(b,r=>r.blocked);
  $('facts').innerHTML=metric('每分钟受击次数',side('hits',2,comparable))+
    metric('每分钟实扣点数',side('damage',1,comparable))+
    metric('本轮实扣占出手比例',pct(hits,attempts));
  $('hurtInfo').textContent=names[1]+' 出手 '+integer(attempts)+' 次，其中 '+integer(hits)+' 次造成实扣，共 '+dec(points)+
    ' 点。屏障另挡住 '+integer(blocked)+' 次。'+(comparable?'箭头从旧到新。':'');
  const ledger=rows=>data.kinds.map((_,i)=>[0,1,2].map(k=>sum(rows,r=>r.enemies[3*i+k])));
  const current=ledger(b), old=comparable?ledger(a):null;
  function stats(t,elapsed,total){
    const [att,h,d]=t;
    return [integer(att),integer(h),pct(h,att),dec(d),dec(d/elapsed,2),pct(d,total)];
  }
  $('kinds').innerHTML=data.kinds.map((name,i)=>{
    const fields=stats(current[i],min,points);
    if(comparable){
      const prev=stats(old[i],minutes(a),sum(a,r=>r.damage));
      fields.forEach((f,j)=>fields[j]=prev[j]+' → '+f);
    }else{
      const width=points?Math.min(100,current[i][2]/points*100):0;
      fields[5]='<span class="meter"><i style="width:'+width+'%"></i></span>'+fields[5];
    }
    return cells([name,...fields]);
  }).join('');
  if(!$('water').hidden){
    const ratio=(rows,i)=>dec(sum(rows,r=>r.water[i])/sum(rows,r=>r.water[0]),2);
    const value=i=>(comparable?ratio(a,i)+' → ':'')+ratio(b,i);
    $('water').textContent='潮汐每发主水龙卷平均造成 '+value(2)+' 次持续伤害，减速触发 '+value(3)+
      ' 次。计数包含分叉效果及重复刷新。只有潮汐对仍存活的普通敌人减速。水龙卷接触敌人后减速停驻，表中没有停驻耗时。';
  }
}
function showStalls(){
  const describe=i=>{
    const stuck=sum(matches,r=>+(r[i].stalls>0)), stalls=sum(matches,r=>r[i].stalls);
    const rate=stalls*6000/sum(matches,r=>r[i].sec);
    return names[i-2]+' 有 '+stuck+' / '+matches.length+' 局卡位，共 '+stalls+' 次，每 100 分钟 '+dec(rate,2)+' 次。';
  };
  $('stallInfo').textContent=profileName()+'，按全部对局统计。'+describe(2)+describe(3);
  $('contrast').hidden=$('profile').value!=='combined';
  $('focus').value=matches.some(r=>r[3].stalls>0)?'stalls':
    matches.some(r=>r[2].clear>=3&&r[3].clear<3)?'drop':'all';
  $('seed').value='';
  showCases(0);
}
function showCases(target){
  const focus=$('focus').value, word=$('seed').value.trim();
  const compare=focus==='contrast', perPage=compare?6:8;
  const key=r=>r[0]+'-'+r[1], groups=new Map();
  if(compare) for(const row of matches){
    const k=key(row);
    if(!groups.has(k)) groups.set(k,[]);
    groups.get(k).push(row[3].clear);
  }
  const list=matches.filter(r=>{
    if(word&&!String(r[0]).includes(word)) return false;
    if(focus.startsWith('fifth')) return inFifth(r)&&(focus==='fifth'||
      (focus==='fifthLoss'&&r[2].clear===15&&r[3].clear<15)||
      (focus==='fifthGain'&&r[2].clear<15&&r[3].clear===15));
    if(compare){
      const group=groups.get(key(r));
      return group.includes(15)&&group.filter(k=>k<3).length===2;
    }
    return focus==='all'||(focus==='stalls'&&r[3].stalls>0)||
      (focus==='loss'&&r[2].clear===15&&r[3].clear<15)||
      (focus==='gain'&&r[2].clear<15&&r[3].clear===15)||
      (focus==='late'&&r[2].clear===15&&r[3].clear>=12&&r[3].clear<15)||
      (focus==='drop'&&r[2].clear>=3&&r[3].clear<3)||
      (focus==='recover'&&r[2].clear<3&&r[3].clear>=3);
  });
  if(focus==='stalls') list.sort((a,b)=>b[3].stalls-a[3].stalls||a[0]-b[0]);
  else list.sort((a,b)=>a[0]-b[0]||a[1]-b[1]);
  const count=Math.ceil(list.length/perPage);
  index=Math.max(0,Math.min(count-1,target));
  const sample=compare?(list.length/3)+' 组，每组同一局号与开局，共 '+list.length+' 局':list.length+' 局';
  const fifth=focus.startsWith('fifth')?' · '+fifthLabel():'';
  $('casesInfo').textContent=profileName()+fifth+'，符合条件 '+sample+'。逐关实扣按第 1、2、3 关排列，未到达显示横线。弹道按整局触发统计，候选按局号推算。落圈实扣包含在总实扣点数中。';
  $('back').disabled=!index;
  $('more').disabled=index+1>=count;
  $('page').textContent=count?'第 '+(index+1)+' / '+count+' 页':'没有匹配记录';
  const outcome=r=>r.clear===15?'通关':'第 '+(r.clear+1)+' 关败';
  const pick=r=>r.clear<2?'—':r.draft2===null?'未记录':data.cards[r.draft2];
  const flights=r=>r.projectiles?r.projectiles.map(card=>data.cards[card]).join('、'):'未记录';
  const offer=r=>r.fifth?'<br>候选'+data.cards[r.fifth[0]]+' · '+(r.fifth[1]?'优先效果':'优先火力'):'';
  const early=r=>r.start.map((room,k)=>r.clear>=k?dec(room[1]):'—').join(' / ');
  $('cases').innerHTML=list.slice(index*perPage,(index+1)*perPage).map(([seed,opening,a,b,tool])=>
    cells([seed,tool,data.openings[opening],outcome(a),outcome(b),pick(a)+' → '+pick(b),flights(a)+' → '+flights(b)+offer(b),
      early(b),dec(b.enemies[data.whaleOffset]),
      dec(b.sec,2)+' 秒',b.hits,dec(b.damage),b.stalls])
  ).join('') || '<tr><td colspan="13">当前条件未找到对局。可更换筛选或清空局号。</td></tr>';
}
options('suite',data.suites);
loadProfiles('combined');
$('suite').onchange=()=>{loadProfiles($('profile').value);refresh()};
for(const id of ['profile','route','opening']) $(id).onchange=refresh;
$('room').oninput=showStage;
$('plot').onclick=event=>{
  const rect=$('plot').getBoundingClientRect();
  const width=$('plot').viewBox.baseVal.width;
  const pixel=(event.clientX-rect.left)*width/rect.width;
  $('room').value=Math.round(15*(pixel-42)/(width-56));
  showStage();
};
for(const [id,step] of [['prev',-1],['next',1]]) $(id).onclick=()=>{
  $('room').value=+$('room').value+step;
  showStage();
};
$('span').onchange=showDamage;
$('focus').onchange=$('seed').oninput=()=>showCases(0);
$('back').onclick=()=>showCases(index-1);
$('more').onclick=()=>showCases(index+1);
$('summary').onclick=event=>{
  const btn=event.target.closest('button');
  if(!btn) return;
  $('suite').value='Lineup';
  loadProfiles(btn.dataset.profile);
  $('route').value=btn.dataset.path;
  $('opening').value='0';
  $('span').value='all';
  $('room').value=3;
  refresh();
  $('profile').focus({preventScroll:true});
  $('lab').scrollIntoView();
};
if(data.history){
  const latest={labels:data.labels,groups:data.groups,oldTiming:data.oldTiming,roomDetail:data.roomDetail,
    sections:Object.fromEntries(Object.keys(data.history.sections).map(k=>[k,$(k).innerHTML]))};
  const periods={latest,previous:data.history};
  if(data.earlier) periods.earlier=data.earlier;
  options('period',Object.fromEntries(Object.entries(periods).map(([k,v])=>[k,v.labels.join(' → ')])));
  $('periods').hidden=false;
  $('period').onchange=()=>{
    const active=periods[$('period').value];
    names=active.labels;
    data.groups=active.groups;
    data.oldTiming=active.oldTiming;
    data.roomDetail=active.roomDetail;
    document.querySelectorAll('[data-old]').forEach(el=>el.textContent=names[0]);
    document.querySelectorAll('[data-new]').forEach(el=>el.textContent=names[1]);
    for(const [id,html] of Object.entries(active.sections)) $(id).innerHTML=html;
    document.title=$('reportTitle').textContent+' · 夜班退货';
    refresh();
  };
}
window.addEventListener('resize',plot);
refresh();
"""


FIFTH_SCRIPT = r"""
function inFifth(row){
  const choice=row[3].fifth, plan=$('fifthPlan').value, pick=+$('fifthPick').value;
  return choice && row[2].clear>=5 && (!pick||choice[0]===pick)
    &&(plan==='all'||choice[1]===(plan==='take'));
}
function fifthLabel(){
  return $('fifthPlan').selectedOptions[0].textContent+' · 候选'+$('fifthPick').selectedOptions[0].textContent;
}
function showFifth(){
  const active=names[0]==='DirectI'&&names[1]==='DirectJ';
  $('fifthLink').hidden=$('fifthPanel').hidden=!active;
  for(const opt of document.querySelectorAll('#focus option[value^=fifth]')) opt.hidden=!active;
  if(!active) return;
  const selected=matches.filter(inFifth);
  const eligible=sum(matches,r=>+(r[2].clear>=5&&r[3].clear>=5));
  const swing=(group,i,k)=>sum(group,r=>+(r[i].clear>=k&&r[5-i].clear<k));
  const gained=swing(selected,3,15),lost=swing(selected,2,15);
  const both=(group,measure)=>[2,3].map(i=>measure(group.map(r=>r[i]))).join(' → ');
  const clear=(group,k)=>both(group,arm=>sum(arm,r=>+(r.clear>=k)));
  const fired=(group,n)=>both(group,arm=>sum(arm,r=>+(r.projectiles.length>=n)));
  const took=group=>sum(group,r=>+r[3].fifth[1]);
  const ledgers=new Map(), seeds=new Map();
  for(const r of selected){
    const combo=r[1]+'-'+r[3].fifth[0];
    if(!ledgers.has(combo)) ledgers.set(combo,[]);
    ledgers.get(combo).push(r);
    seeds.set(r[0],(seeds.get(r[0])||0)+(r[3].clear===15)-(r[2].clear===15));
  }
  const showRow=(label,group)=>cells([label,group.length,took(group),fired(group,2),fired(group,3),
    clear(group,10),clear(group,15),swing(group,3,15),swing(group,2,15)]);
  const n=selected.length;
  $('fifthCases').disabled=!n;
  $('fifthLoss').disabled=!lost;
  $('fifthGain').disabled=!gained;
  $('fifthInfo').textContent=profileName()+'，通过第 5 关 '+eligible+' / '+matches.length+' 对。'+
    (n?fifthLabel()+'，共 '+n+' 对。按脚本推算，其中 '+took(selected)+' 对选弹道，'+
       (n-took(selected))+' 对选火力。通关 '+clear(selected,15)+' 局。':
     '当前条件下没有配对，可更换候选弹道或重置筛选。');
  const left=sum([...seeds.values()],v=>+(v<0)),right=sum([...seeds.values()],v=>+(v>0));
  $('fifthSeeds').textContent=n?'同一局号可能覆盖多种开局和武器。合并后，'+seeds.size+' 个局号中有 '+
    right+' 个胜场增加，'+left+' 个减少，'+(seeds.size-left-right)+' 个持平。':'';
  $('fifthRows').innerHTML=n?showRow('合计',selected)+[...ledgers.keys()].sort().map(key=>{
    const [o,p]=key.split('-');
    return showRow(data.openings[o]+' → '+data.openings[p],ledgers.get(key));
  }).join(''):'<tr><td colspan="9">没有匹配的组合。</td></tr>';
  $('fifthRoomRows').innerHTML=n?Array.from({length:10},(_,i)=>{
    const k=i+6;
    const drops=arm=>sum(arm,r=>+(r.clear===k-1));
    return cells(['第 '+k+' 关 · '+data.rooms[k-1],clear(selected,k-1),both(selected,drops),
      both(selected,arm=>pct(drops(arm),sum(arm,r=>+(r.clear>=k-1)))),clear(selected,k),
      swing(selected,2,k),swing(selected,3,k)]);
  }).join(''):'<tr><td colspan="7">没有匹配的关卡记录。</td></tr>';
}
function applyFifth(){
  showFifth();
  if($('focus').value.startsWith('fifth')) showCases(0);
}
$('fifthPlan').onchange=$('fifthPick').onchange=applyFifth;
$('fifthReset').onclick=()=>{$('fifthPlan').value='all';$('fifthPick').value='0';applyFifth()};
for(const id of ['fifthCases','fifthGain','fifthLoss']) $(id).onclick=()=>{
  $('focus').value=id==='fifthCases'?'fifth':id;
  $('seed').value='';
  showCases(0);
  $('focus').focus({preventScroll:true});
  $('focus').scrollIntoView({block:'center'});
};
"""


EDGE_SCRIPT = r"""
function setupEdge(){
  const versions=Object.keys(data.edge);
  const version=$('edgeVersion'), opening=$('edgeOpening'), outcome=$('edgeOutcome'), pick=$('edgePick');
  version.replaceChildren(...versions.map(v=>new Option(v,v)));
  version.value=versions[versions.length-1];
  version.disabled=versions.length===1;
  options('edgeOpening',{0:'全部',...data.openings});
  let pairs=[];
  function showCase(){
    const i=pick.selectedIndex;
    $('edgePrev').disabled=i<=0;
    $('edgeNext').disabled=i<0||i>=pairs.length-1;
    $('edgeStatus').textContent=i<0?'没有匹配的对局。':version.value+' · 第 '+(i+1)+' / '+pairs.length+' 对。';
    const stamp=t=>t<0?'—':dec(t,3);
    $('edgeCases').innerHTML=i<0?'<tr><td colspan="8">请更换筛选条件。</td></tr>':
      pairs[i].map((r,k)=>cells([k?'边缘可达即开火':'距离内开火',
        r.won?'通关':'第 '+r.zone+' 关败',
        [r.first_fire_time,r.first_hit_time,r.first_kill_time].map(stamp).join(' / '),
        [1,2,3].map(n=>r.zone>=n?dec(r['taken_damage'+n]):'—').join(' / '),
        r.early_shots+' / '+r.vortex_shots,r.vortex_shots?dec(r.hits_per_main_vortex,3):'—',
        r.boss_core_hits,r.stalls])).join('');
  }
  function filter(){
    const last=pick.value, all=data.edge[version.value];
    const gains=new Set(all.filter(([a,b])=>b.won>a.won).map(([a])=>a.seed));
    const losses=new Set(all.filter(([a,b])=>b.won<a.won).map(([a])=>a.seed));
    pairs=all.filter(([a,b])=>{
      if(+opening.value && a.opening!==+opening.value) return false;
      switch(outcome.value){
        case 'gain':return !a.won&&b.won;
        case 'loss':return a.won&&!b.won;
        case 'both':return a.won&&b.won;
        case 'neither':return !a.won&&!b.won;
        case 'third':return (a.zone>3)!==(b.zone>3);
        case 'mixed':return gains.has(a.seed)&&losses.has(a.seed);
        default:return true;
      }
    });
    if(outcome.value==='mixed') pairs.sort(([a],[b])=>a.seed-b.seed||a.opening-b.opening);
    pick.replaceChildren(...pairs.map(([a])=>new Option(a.seed+' · '+data.openings[a.opening],a.seed+'-'+a.opening)));
    if([...pick.options].some(opt=>opt.value===last)) pick.value=last;
    pick.disabled=!pairs.length;
    showCase();
  }
  for(const element of [version,opening,outcome]) element.onchange=filter;
  pick.onchange=showCase;
  $('edgePrev').onclick=()=>{pick.selectedIndex--;showCase()};
  $('edgeNext').onclick=()=>{pick.selectedIndex++;showCase()};
  filter();
}
setupEdge();
"""


PERK_SCRIPT = r"""
function showMainPerks(){
  const rows=[], labels=[];
  for(const v of [2,3]){
    const runs=matches.map(pair=>pair[v]);
    if(!runs.length||!runs[0].perks) continue;
    labels.push(names[v-2]);
    Object.values(data.perkNames).forEach((title,i)=>{
      const triggered=sum(runs,r=>+(r.perks[2*i]>0));
      const hits=sum(runs,r=>r.perks[2*i]), damage=sum(runs,r=>r.perks[2*i+1]);
      rows.push(cells([names[v-2]+' · '+title,triggered+' / '+runs.length,integer(hits),
                       dec(damage),dec(damage/runs.length)]));
    });
  }
  $('mainPerks').hidden=!rows.length;
  $('mainPerkRows').innerHTML=rows.join('');
  $('mainPerkNote').textContent=labels.join('、')+' · '+profileName()+'。只列有四张新卡统计的档案。';
  const groups=new Map();
  let entered=0, changed=0;
  if(rows.length) for(const [, ,a,b] of matches){
    if(a.draft2===null||b.draft2===null) continue;
    entered++;
    const same=a.draft2===b.draft2;
    if(!same) changed++;
    const title=same?'同牌':data.cards[a.draft2]+' → '+data.cards[b.draft2];
    if(!groups.has(title)) groups.set(title,[]);
    groups.get(title).push([a,b]);
  }
  $('draftNote').textContent=names.join(' → ')+' · '+profileName()+'。共 '+entered+' 对进入第 3 关，'+changed+' 对选择不同。';
  $('draftRows').innerHTML=[...groups].sort((a,b)=>b[1].length-a[1].length).map(([title,pairs])=>{
    const compare=metric=>[0,1].map(v=>metric(pairs.map(pair=>pair[v]))).join(' → ');
    return cells([title,pairs.length,compare(arm=>sum(arm,r=>+(r.clear===2))),
      compare(arm=>dec(sum(arm,r=>r.start[2][1])/arm.length)),
      compare(arm=>sum(arm,r=>+(r.clear===15))),
      sum(pairs,([a,b])=>+(b.clear===15&&a.clear<15)),sum(pairs,([a,b])=>+(a.clear===15&&b.clear<15))]);
  }).join('') || '<tr><td colspan="7">没有同时到达第 3 关的配对。</td></tr>';
}
function setupPerks(){
  const names=Object.keys(data.perkRoutes);
  const version=$('perkVersion'), weapon=$('perkTool'), opening=$('perkOpening');
  const strategy=$('perkStrategy'), outcome=$('perkOutcome'), pick=$('perkPick');
  const cards=Object.keys(data.perkNames);
  const key=r=>r.seed+'-'+r.weapon;
  const perWeapon=['全部武器',...data.tools].map((title,i)=>new Option(title,String(i-1)));
  weapon.replaceChildren(...perWeapon);
  version.replaceChildren(...names.map(v=>new Option(v,v)));
  version.value=names[names.length-1];
  version.disabled=names.length===1;
  options('perkOpening',{0:'全部开局',...data.openings});
  options('perkStrategy',data.perkNames);
  let records=[], available=[];
  const middle=(values,places)=>{
    if(!values.length) return '—';
    values.sort((a,b)=>a-b);
    const i=values.length>>1;
    const n=values.length%2?values[i]:(values[i-1]+values[i])/2;
    return places?dec(n,places):String(n);
  };
  function show(){
    const i=pick.selectedIndex;
    $('perkPrev').disabled=i<=0;
    $('perkNext').disabled=i<0||i>=available.length-1;
    $('perkStatus').textContent=i<0?'没有匹配的对局。':
      version.value+' · '+data.perkNames[strategy.value]+' · 第 '+(i+1)+' / '+available.length+' 组。';
    if(i<0){
      $('perkCases').innerHTML='<tr><td colspan="10">请更换筛选条件。</td></tr>';
      return;
    }
    const row=available[i], selected=records.filter(r=>key(r)===key(row));
    const result=r=>r.timed_out?'超时':r.won?'通关':'第 '+r.zone+' 关败';
    $('perkCases').innerHTML=selected.map(r=>{
      const target=r.strategy!=='baseline';
      const title=data.perkNames[r.strategy]||'常规';
      const room=n=>n?'第 '+n+' 关末':target?'无':'—';
      const effects=cards.map(c=>integer(r[c+'_hits'])+' / '+dec(r[c+'_damage']));
      return cells([r.strategy===strategy.value?'<strong>'+title+'</strong>':title,
        room(r.first_offered_room),room(r.acquired_room),result(r),dec(r.seconds,2),dec(r.hp,6),...effects]);
    }).join('');
  }
  function filter(){
    const last=pick.value;
    const base=new Map(records.filter(r=>r.strategy==='baseline').map(r=>[key(r),r]));
    available=records.filter(r=>{
      if(r.strategy!==strategy.value) return false;
      const a=base.get(key(r));
      switch(outcome.value){
        case 'gain':return a.lost&&r.won;
        case 'loss':return a.won&&r.lost;
        case 'active':return r.target_hits>0;
        case 'quiet':return r.acquired&&!r.target_hits;
        case 'absent':return !r.acquired;
        case 'timeout':return r.timed_out;
        default:return true;
      }
    });
    pick.replaceChildren(...available.map(r=>new Option(r.seed+' · '+data.tools[r.weapon]+' · '+
      data.openings[r.opening],key(r))));
    if(available.some(r=>key(r)===last)) pick.value=last;
    pick.disabled=!available.length;
    show();
  }
  function update(){
    records=data.perkRoutes[version.value].filter(r=>(+weapon.value<0||r.weapon===+weapon.value)&&
      (!+opening.value||r.opening===+opening.value));
    const base=new Map(records.filter(r=>r.strategy==='baseline').map(r=>[key(r),r]));
    const wins=sum([...base.values()],r=>r.won), seeds=new Set(records.map(r=>r.seed)).size;
    $('perkGroup').textContent=version.value+' · '+seeds+' 个局号，每条路线 '+base.size+
      ' 局，常规通关 '+wins+' 局。';
    const totals=[], effects=[];
    $('perkRows').innerHTML=cards.map(c=>{
      const runs=records.filter(r=>r.strategy===c);
      const got=runs.filter(r=>r.acquired), active=sum(got,r=>+(r.target_hits>0));
      const gain=sum(runs,r=>+(r.won&&base.get(key(r)).lost));
      const loss=sum(runs,r=>+(r.lost&&base.get(key(r)).won));
      totals.push(data.perkNames[c]+' '+got.length);
      const measure=arm=>{
        const points=sum(arm,r=>r[c+'_damage']);
        return [sum(arm,r=>+(r[c+'_hits']>0)),integer(sum(arm,r=>r[c+'_hits'])),dec(points),dec(points/arm.length)];
      };
      const old=measure([...base.values()]), current=measure(runs);
      effects.push(cells([data.perkNames[c],...old.map((v,i)=>v+' → '+current[i])]));
      return cells([data.perkNames[c],got.length+' / '+runs.length,active,got.length-active,
        middle(got.map(r=>r.acquired_room)),middle(got.map(r=>r.target_damage),1),
        wins+' → '+sum(runs,r=>r.won),gain,loss,sum(runs,r=>r.timed_out)]);
    }).join('');
    $('perkDamageRows').innerHTML=effects.join('');
    $('perkIntro').textContent=version.value+' 每条优先路线各跑 '+base.size+' 局，实际拿到的局数为'+totals.join('，')+'。';
    filter();
  }
  for(const el of [version,weapon,opening]) el.onchange=update;
  for(const el of [strategy,outcome]) el.onchange=filter;
  pick.onchange=show;
  $('perkPrev').onclick=()=>{pick.selectedIndex--;show()};
  $('perkNext').onclick=()=>{pick.selectedIndex++;show()};
  $('perkReset').onclick=()=>{
    version.value=names[names.length-1];weapon.value='-1';opening.value='0';
    strategy.value=cards[0];outcome.value='all';pick.selectedIndex=-1;update();
  };
  update();
}
setupPerks();
"""


def history_period(older, newer):
    previous = compare(older, newer)
    verdict, evidence, danger = assessment(previous)
    return {
        "labels": [older.label, newer.label], "groups": previous, "oldTiming": older.direct,
        "roomDetail": [older.room_detail, newer.room_detail],
        "sections": {"reportTitle": "前三关，哪一关最难过？", "verdict": verdict,
                     "evidence": evidence, "danger": danger, "stageProfile": stage_profile(previous),
                     "advice": advice(previous), "summaryRows": summary(previous)},
    }


def render(base, current, prior=None, earlier=None):
    groups = compare(base, current)
    verdict, evidence, danger = assessment(groups)
    check(not earlier or prior, "An earlier archive requires its following period")
    archives = [archive for archive in (earlier, prior, base, current) if archive]
    check(len({a.label for a in archives}) == len(archives), "Use distinct comparison periods")
    history = history_period(prior, base) if prior else None
    first = history_period(earlier, prior) if earlier else None
    title = "前三关，哪一关最难过？"
    fifth_panel = fifth_link = fifth_options = ""
    audits = []
    if (base.label, current.label) == ("DirectI", "DirectJ"):
        audit, table, tradeoff = audit_fifth(base, current)
        audits.extend((audit, tradeoff))
        title = "第五关能再选一种弹道，后面几关有何变化？"
        verdict, evidence = fifth_headline(groups)
        fifth_panel = (FIFTH_PANEL.replace("@@AUDIT@@", audit).replace("@@AUDIT_ROWS@@", table)
                       .replace("@@TRADEOFF@@", tradeoff))
        fifth_link = '<a href="#fifth" id="fifthLink">第五关弹道</a>'
        fifth_options = ('<option value="fifth">第五关筛选组</option>'
                         '<option value="fifthGain">第五关筛选组 · 转胜</option>'
                         '<option value="fifthLoss">第五关筛选组 · 转败</option>')
    label = "两轮" if base.room_detail else current.label + " "
    limits = f"{label}提供前三关逐关计数，未到达的记录不参与均值。分敌人的出手与实扣仍为整局累计。"
    if not base.direct:
        limits += (f"{base.label} 的开局和专属编号各减 10，与新版编号对齐。"
                   "沿用原表的策略排列次序配对，新版直接按策略名匹配。")
    for archive, other in ((base, current), (current, base)):
        for table, n, key in archive.rounded_wins:
            limits += (f'{archive.label} {table} 第 {n} 行（局号 {key[1]}）的剩余生命显示为 0.0。'
                       '按胜利字段、到达第 15 关和击败三名首领计为通关。')
            counterpart = other.tables[table][key]
            if counterpart.clear == 15 and 0 < counterpart.hp < .05:
                limits += f'{other.label} 同局号、同开局和打法的记录为 {counterpart.hp:.6f}，两版保留各自的导出值。'
    edge = {archive.label: archive.edge for archive in archives if archive.edge}
    routes = {archive.label: archive.perk_routes for archive in archives if archive.perk_routes}
    perk_panel, perk_reports = "", []
    if routes:
        for name, records in routes.items():
            report, table, damage_table = route_summary(name, records)
            perk_reports.append(report)
        perk_panel = (PERK_PANEL.replace("@@PERK_INTRO@@", report).replace("@@PERK_ROWS@@", table)
                      .replace("@@PERK_DAMAGE@@", damage_table))
    extra = [edge_summary(name, pairs) for name, pairs in edge.items()]
    panel = EDGE_PANEL.replace("@@EDGE_SUMMARIES@@", "\n".join(h for _, h in extra)) if edge else ""
    script = SCRIPT + (FIFTH_SCRIPT if fifth_panel else "") + (EDGE_SCRIPT if edge else "") + (PERK_SCRIPT if routes else "")
    model = {
        "labels": [base.label, current.label], "kinds": list(KINDS.values()), "history": history,
        "earlier": first, "hasFifth": bool(fifth_panel),
        "whaleOffset": LEDGER.index("whale_attack_damage"),
        "roomDetail": [base.room_detail, current.room_detail], "oldTiming": base.direct, "main": MAIN,
        "profiles": PROFILES, "challenge": CHALLENGE, "rooms": ROOMS, "suites": SUITES,
        "openings": OPENINGS, "specials": dict(zip(TOOLS, SPECIALS)), "groups": groups, "edge": edge, "cards": CARDS,
    }
    if routes:
        model.update(perkRoutes=routes, perkNames=PERK_NAMES, tools=TOOLS)
    entries = {
        "OLD": base.label, "NEW": current.label, "VERDICT": verdict, "EVIDENCE": evidence,
        "DANGER": danger, "SUMMARY": summary(groups), "ADVICE": advice(groups), "PROFILE": stage_profile(groups),
        "PRIOR": prior.label if prior else "", "EARLIER": earlier.label if earlier else "",
        "PRIOR_ARG": (f"--earlier {earlier.label} " if earlier else "") + (f"--prior {prior.label} " if prior else ""),
        "TITLE": title, "FIFTH_PANEL": fifth_panel, "FIFTH_LINK": fifth_link, "FIFTH_OPTIONS": fifth_options,
        "MANIFEST": manifest(*archives), "SCRIPT": script,
        "EDGE_LINK": '<a href="#edge">潮汐提前开火</a>' if edge else "", "EDGE_PANEL": panel,
        "PERK_LINK": '<a href="#perks">四条新卡路线</a>' if routes else "", "PERK_PANEL": perk_panel,
        "MAIN_EFFECTS": MAIN_EFFECTS if routes else "",
        "LIMITS": limits,
        "DATA": json.dumps(model, ensure_ascii=False, separators=(",", ":")).replace("<", r"\u003c"),
    }
    page = PAGE
    for key, value in entries.items():
        token = f"@@{key}@@"
        check(token in page, f"Unknown template field {key}")
        page = page.replace(token, value)
    check("@@" not in page, "Missing template fields")
    ids = re.findall(r'\bid="([-\w]+)"', page)
    check(len(ids) == len(set(ids)), "Duplicate HTML id")
    check(set(re.findall(r"\$\('([-\w]+)'\)", script)).issubset(ids), "Missing element referenced in JS")
    return page, (verdict, evidence, danger, *audits, *perk_reports, *(message for message, _ in extra))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--round", dest="current", help="Current directory under Saved/PixelShift")
    parser.add_argument("--base", help="Comparison directory under Saved/PixelShift")
    parser.add_argument("--prior", help="Also include prior → base as a selectable earlier comparison")
    parser.add_argument("--earlier", help="Also include earlier → prior as a third comparison")
    parser.add_argument("--check", action="store_true", help="Verify the saved snapshot without writing")
    args = parser.parse_args()
    if args.check:
        html = REPORT.read_text("utf-8")
        labels = re.search(r'<meta name="pressure-rounds" content="([-\w]+),([-\w]+)">', html)
        check(labels, "No archived experiment names found")
        args.base = args.base or labels[1]
        args.current = args.current or labels[2]
        prior = re.search(r'<meta name="pressure-prior" content="([-\w]*)">', html)
        earlier = re.search(r'<meta name="pressure-earlier" content="([-\w]*)">', html)
        args.prior = args.prior or (prior[1] if prior else None)
        args.earlier = args.earlier or (earlier[1] if earlier else None)
    a, b = read_archive(args.base or "DirectI"), read_archive(args.current or "DirectJ")
    if (a.label, b.label) == ("DirectI", "DirectJ"):
        args.prior = args.prior or "DirectH"
        if args.prior == "DirectH":
            args.earlier = args.earlier or "DirectG"
    if not args.prior and (a.label, b.label) == ("DirectH", "DirectI"):
        args.prior = "DirectG"
    page, results = render(a, b, read_archive(args.prior) if args.prior else None,
                           read_archive(args.earlier) if args.earlier else None)
    if args.check:
        check(html == page, "CSV or report changed. Regenerate pressure.html")
    else:
        REPORT.write_text(page, encoding="utf-8", newline="\n")
    print("Verified" if args.check else "Wrote", REPORT.relative_to(ROOT), a.label, "->", b.label)
    print(*results, sep="\n")


if __name__ == "__main__":
    main()
