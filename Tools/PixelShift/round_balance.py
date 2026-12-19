"""Build a Lineup comparison with embedded data for the offline Pixel Shift site.

python -B -X utf8 Tools/PixelShift/round_balance.py --base DirectL --round DirectM --out Docs/PixelShift/05-qa/rounds.html

Uses only the standard library. Validate every CSV row before writing any HTML.
The extra Falcon retarget script is audited but excluded from all chart samples.
BuildRoutes.csv, SupplyPairs.csv and MovementPairs.csv are independent experiments.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import math
import os
import re
from dataclasses import dataclass
from html import escape
from pathlib import Path
from urllib.parse import quote


ROOT = Path(__file__).resolve().parents[2]
SAVED = ROOT / "Saved/PixelShift"
SITE = ROOT / "Docs/PixelShift"

# FShiftTrials with -PixelLineup. Each seed repeats all opening choices.
SEEDS = tuple(710001 + i * 37 for i in range(96))
PROFILES = {"falcon_weakpoints": 0, "gemini": 1, "tide": 2, "retarget": 0}
SHOTS = ("falcon", "gemini", "tide")
OPENINGS = (5, 6, 7)
SPECIALS = (8, 9, 10)
ROOMS = range(1, 16)
# FWaveBudgets::Original in ShiftContinuityTests.cpp. The first phase of a
# boss encounter used to consist of the boss alone. Excludes optional challenges.
ORIGINAL_GROUPS = ((4, 5), (6, 6), (6, 8), (7, 8), (1, 3, 3),
                   (8, 9), (8, 9), (9, 10), (9, 10), (1, 4, 5),
                   (10, 11), (11, 12), (11, 12), (12, 13), (1, 6, 7))
EARLY = range(1, 4)
PORTS = tuple(f"port{i}" for i in ROOMS)
FIRST_CARDS = ("first_card", "second_card", "third_card")
EARLY_FIELDS = tuple(f"{k}{i}" for i in EARLY for k in ("hurt", "taken_damage", "stalls"))
BEFORE_PICK = ("first_card", "port1", "port2", *EARLY_FIELDS[:6])
CLOCKS = ("first_hit_time", "first_kill_time")
ATTACK_SUFFIXES = ("_attacks", "_attack_hits", "_attack_damage")
LEVEL_CAPS = {"drone": 5, "arc": 5, "turret": 4}
BUILD_TARGETS = {"baseline": (-1, None), "swarm": (20, "drone"), "lightning": (11, "arc"),
                 "engineer": (21, "turret")}
# In ChooseTrialBuild, the default slot is the seed modulo three. Only the
# three priority BuildRoutes profiles trade that offer for a different starter.
STARTERS = {20: "drone", 11: "arc", 21: "turret"}
STARTER_IDS = tuple(STARTERS)
WALK_POLICIES = ("baseline", "dodge", "pickup", "both")
BUILD_SEEDS = tuple(16237 + i * 101 for i in range(12)) + tuple(510109 + i * 293 for i in range(36))
LEVEL_FIELDS = tuple(f"{k}_count" for k in LEVEL_CAPS)
WAVE_FIELDS = ("waves_started", "wave_budget", "spawned", "peak_live", "group_charges")
SUPPLY_FIELDS = ("supply_drops", "supply_landed", "supply_taken", "supply_heal", "supply_shield")
WHALE_FIELDS = tuple(f"whale_damage{i}" for i in EARLY)
NEW_FIELDS = {*LEVEL_FIELDS, *WAVE_FIELDS, *SUPPLY_FIELDS, *WHALE_FIELDS, "deployments", "planned_opening"}
ROUND_FIELDS = {*NEW_FIELDS, "turret_hits", "turret_damage",
                *(k + suffix for k in ("skater", "fork", "ram") for suffix in ATTACK_SUFFIXES)}
PARTS = ("intro", "rest", "wave2")
PART_FIELDS = {f"{k}_{v}" for k in PARTS for v in ("hurt", "damage")}
EARLY_SOURCES = ("runner_damage1", "bee_damage1", "skater_damage1",
                 "runner_damage2", "bee_damage2", "skater_damage2", "fork_damage2")
BREAKDOWN = {"build", "intro_time", "build_time", *PART_FIELDS, *EARLY_SOURCES}
MATCH_FIELDS = {"seed", "weapon", "opening", "won", "lost", "timed_out", "zone", "failed_room",
                "seconds", "hp", "kills", "boss_kills", "damage", "planned_opening"}
EXPOSURE = {"shield", "damage_taken", "hurt", *(f"{k}{i}" for i in EARLY for k in ("hurt", "taken_damage"))}
WALK_FIELDS = {"dodge_moves", "pickup_moves", "pickup_shots", "group_charges", "stalls",
               "peak_live", "spawned", "wave_budget", "whale_damage2", *SUPPLY_FIELDS, *PORTS[:3]}
CORE = {"seed", "won", "lost", "zone", "hp", "seconds", "kills", "boss_kills", "damage",
        "damage_taken", "taken", "stalls", "opening", "requested_special", "slow_hits",
        "blocked_hits", *SHOTS, *FIRST_CARDS, *PORTS, *CLOCKS, *EARLY_FIELDS}
SIGNED = {*FIRST_CARDS, "requested_special", *CLOCKS, "opening", "opening_taken", "target_perk",
          "build", "intro_time", "build_time"}
REAL = {"hp", "shield", "seconds", "damage", "damage_taken", *PORTS, *CLOCKS, *WHALE_FIELDS,
        "supply_heal", "supply_shield", "turret_damage", "intro_time", "build_time", *EARLY_SOURCES,
        *(f"{k}_damage" for k in PARTS),
        *(f"taken_damage{i}" for i in EARLY)}
NAMES = {
    "runner": "跑单仔", "bee": "扫码蜂", "whale": "投递鲸", "crab": "推车蟹",
    "skater": "滑轮仔", "fork": "双管鸥", "ram": "破门牛",
    "boss": "首领", "rush": "红蜂", "arc": "连锁闪电", "burst": "击杀爆炸",
    "orbit": "旋转护刃", "trail": "火焰脚印", "thunder": "弱点落雷", "drone": "无人机",
    "pierce": "贯穿弹", "bounce": "弹跳金币", "storm": "持久风暴",
    "turret": "炮台", "turrets": "炮台", "swarm": "无人机群", "lightning": "闪电",
    "elite": "精英", "elite_kills": "击败精英", "peak_enemies": "同场敌人峰值",
    "peak_alive": "存活敌人峰值", "spawned": "入场敌人",
}
EFFECTS = ("arc", "burst", "orbit", "trail", "thunder", "drone", "pierce", "bounce")


def require(ok: bool, message: str):
    if not ok:
        raise ValueError(message)


def check_extended(row: dict, where: str):
    """The counters follow the battle that actually occurred, including short runs."""
    if "wave_budget" in row:
        require(0 < row["peak_live"] <= row["spawned"] <= row["wave_budget"],
                f"{where} 同场峰值、生成或应出总数不符")
        require(row.get("kills", 0) <= row["spawned"], f"{where} 击败数超过生成数")
    if "waves_started" in row:
        if row.get("zone") in ROOMS:
            before = sum(map(len, ORIGINAL_GROUPS[:row["zone"] - 1]))
            through = before + len(ORIGINAL_GROUPS[row["zone"] - 1])
            require(before < row["waves_started"] <= through, f"{where} 已开波数与到达关卡不符")
    if "supply_drops" in row:
        picked = row["supply_taken"]
        require(picked <= row["supply_landed"] <= row["supply_drops"], f"{where} 补给领取、落地或投放数量不符")
        require(picked or not (row["supply_heal"] or row["supply_shield"]), f"{where} 未拾取却记录了补给恢复")
    for k, limit in LEVEL_CAPS.items():
        key = k + "_count"
        if key in row:
            require(row[key] <= limit, f"{where} {key} 超过上限 {limit}")
    if "whale_damage1" in row and "whale_attack_damage" in row:
        for i, key in enumerate(WHALE_FIELDS, 1):
            require(row[key] <= row[f"taken_damage{i}"] + .100001 and (i <= row["zone"] or not row[key]),
                    f"{where} 第 {i} 关投递鲸实扣超过当关总实扣或未到达该关")
        delta = sum(row[key] for key in WHALE_FIELDS) - row["whale_attack_damage"]
        require(delta <= .200001 and (row["zone"] > 3 or abs(delta) <= .200001),
                f"{where} 前三关投递鲸实扣与整局不符")
    if "intro_time" in row:
        first, second = row["intro_time"], row["build_time"]
        require(first <= row["seconds"] and (second == -1 or 0 <= first <= second <= row["seconds"]),
                f"{where} 首关拿牌时间不符")
        require((row.get("opening_taken", row["opening"]) >= 0) == (first >= 0),
                f"{where} 首波弹道与实际拿牌时间不符")
        starter = row.get("target_perk", -1)
        if starter == -1:
            starter = STARTER_IDS[row["seed"] % 3]
        require(row["build"] == (starter if second >= 0 else -1)
                and (row["zone"] == 1 or second >= 0), f"{where} 初始流派与分配方案或获得时间不符")
        if "build_rank" in row:
            level = row.get(STARTERS.get(starter, "") + "_count", 0)
            require(row["build_rank"] == (level if second >= 0 else 0)
                    and (second < 0 or level > 0), f"{where} 起始流派与结局等级不符")
        require((first >= 0 or not row["rest_hurt"]) and (second >= 0 or not row["wave2_hurt"]),
                f"{where} 未到达阶段发生受击")
        for part in PARTS:
            require(bool(row[part + "_hurt"]) == bool(row[part + "_damage"]), f"{where} {part} 受击与实扣不符")
        if "hurt1" in row:
            require(sum(row[p + "_hurt"] for p in PARTS) == row["hurt1"]
                    and abs(sum(row[p + "_damage"] for p in PARTS) - row["taken_damage1"]) <= .200001,
                    f"{where} 首关分段实扣与受击次数不符")
            for i in (1, 2):
                subtotal = sum(row[k] for k in EARLY_SOURCES if k.endswith(str(i)))
                subtotal += row.get(f"whale_damage{i}", 0)
                require(subtotal <= row[f"taken_damage{i}"] + .300001, f"{where} 第 {i} 关伤害来源小计超额")


def audit_run(row: dict, sources: list[str], where: str):
    def check(ok, reason):
        require(ok, f"{where} {reason}")

    profile = row["strategy"]
    check(profile in PROFILES, f"策略不在 Lineup 测试组内 {profile!r}")
    tool = PROFILES[profile]
    zone, win = row["zone"], row["won"]
    check(1 <= zone <= 15 and win in (0, 1) and row["lost"] == 1 - win, "结局不完整")
    cleared = 15 if win else zone - 1
    # With reinforcements still pending, defeating the boss need not end the encounter.
    max_boss = zone // 5 if "waves_started" in row else cleared // 5
    check((zone == 15 if win else row["hp"] == 0) and cleared // 5 <= row["boss_kills"] <= max_boss,
          "结局、终点或首领击败数不符")
    plan = row.get("planned_opening", row["opening"])
    check(plan in OPENINGS and row["seed"] in SEEDS, "局号或首波开局不符，无法配对")
    check(row["opening"] == plan or (row["opening"] == -1 and zone == 1), "实际首波强化与计划不符")
    special = row["requested_special"]
    check(special in (-1, SPECIALS[tool]), "请求了其他武器的专属")
    for i, field in enumerate(FIRST_CARDS, 1):
        card = row[field]
        check((card >= 0) == (cleared >= i), f"{field} 与过关数不符")
        if special >= 0 and i == 2 and cleared >= i:
            check(card == special, "专属路线未在第 2 关后选到指定专属")
        else:
            check(card not in SPECIALS, f"{field} 意外出现专属")
    check(all((row[field] > 0) == (i == tool) for i, field in enumerate(SHOTS)), "开火与所选武器不符")
    check(tool == 2 or not row["slow_hits"], "非潮汐出现减速")
    sec = row["seconds"]
    check(sec > 0 and all((row[field] > 0) == (i <= zone) for i, field in enumerate(PORTS, 1)),
          "逐关用时与实际到达关不符")
    # Per-room timers are rounded to 0.01s, the single-precision total accumulates drift.
    check(abs(sum(row[k] for k in PORTS) - sec) <= .09 + sec * .00045, "逐关用时之和与总时长不符")
    hit, kill = (row[k] for k in CLOCKS)
    check((hit >= 0) == bool(row["damage"]) and (kill >= 0) == bool(row["kills"])
          and max(hit, kill) <= sec and (kill < 0 or 0 <= hit <= kill), "首次命中或击败时间不符")
    for kind in sources:
        attempts, hits, loss = (row[kind + s] for s in ATTACK_SUFFIXES)
        check(hits <= attempts and (hits > 0) == (loss > 0), f"{kind} 出手、命中、实扣不符")
    check(sum(row[k + "_attack_hits"] for k in sources) == row["taken"], "各来源命中次数之和不符")
    # The CSV rounds each subtotal and the total independently to tenths.
    check(abs(sum(row[k + "_attack_damage"] for k in sources) - row["damage_taken"])
          <= .05 * (1 + len(sources)) + 1e-6, "各来源实扣之和不符")
    for i in EARLY:
        h, d, s = (row[f"{key}{i}"] for key in ("hurt", "taken_damage", "stalls"))
        check(bool(h) == bool(d) and (zone >= i or not (h or d or s)), f"第 {i} 关受伤或卡位不符")
    for key, total, tol in (("hurt", "taken", 0), ("taken_damage", "damage_taken", .200001),
                            ("stalls", "stalls", 0)):
        delta = sum(row[f"{key}{i}"] for i in EARLY) - row[total]
        check(delta <= tol and (zone > 3 or abs(delta) <= tol), f"前三关 {key} 与整局不符")
    check_extended(row, where)
    return profile, row["seed"], plan, special


@dataclass
class Archive:
    name: str
    sha256: str
    fields: list[str]
    sources: list[str]
    rows: dict
    builds: dict | None = None
    supply: dict | None = None
    triple_test: dict | None = None
    movement: dict | None = None


def read_archive(name: str, raw: bytes) -> Archive:
    reader = csv.DictReader(io.StringIO(raw.decode("utf-8-sig"), newline=""), strict=True)
    fields = reader.fieldnames or []
    require(len(set(fields)) == len(fields) and all(fields), f"{name} 表头重复或为空")
    sources = [k.removesuffix("_attack_damage") for k in fields if k.endswith("_attack_damage")]
    require(sources and all(sources), f"{name} 缺少敌人攻击来源")
    # *_attacks on its own can be the player's new perk firing counter.
    for suffix in ("_attack_hits", "_attack_damage"):
        require({k.removesuffix(suffix) for k in fields if k.endswith(suffix)} == set(sources),
                f"{name} 攻击来源的出手、命中、实扣列未成组 {suffix}")
    ledger = {k + end for k in sources for end in ATTACK_SUFFIXES}
    required = CORE | ledger | NEW_FIELDS.intersection(fields)
    if "planned_opening" in fields:
        required.update(ROUND_FIELDS)
    if BREAKDOWN.intersection(fields):
        required.update({*BREAKDOWN, "build_rank"})
    for group in (WAVE_FIELDS, WHALE_FIELDS, SUPPLY_FIELDS, LEVEL_FIELDS):
        if set(group).intersection(fields):
            required.update(group)
    if "whale_damage1" in required:
        required.add("whale_attack_damage")
    missing = sorted((required | {"strategy"}) - set(fields))
    require(not missing, f"{name} 缺少字段 {missing}")
    rows = {}
    for row in reader:
        line = reader.line_num
        where = f"{name}/Lineup.csv 第 {line} 行"
        require(None not in row and None not in row.values(), f"{where} 列数不符")
        for field, value in row.items():
            if field == "strategy":
                continue
            try:
                number = float(value)
            except ValueError:
                # Future exports may contain non-numeric metadata. It remains available in the case view.
                require(field not in required, f"{where} {field} 缺少数值")
                continue
            require(math.isfinite(number), f"{where} {field} 不是有限数值")
            if field in required:
                require(number >= 0 or (field in SIGNED and number == -1), f"{where} {field} 非法负值")
                if field not in REAL and not field.endswith("_attack_damage"):
                    require(number.is_integer(), f"{where} {field} 应为整数")
            row[field] = int(number) if number.is_integer() else number
        key = audit_run(row, sources, where)
        require(key not in rows, f"{where} 重复样本 {key}")
        rows[key] = (line, row)
    for strategy, tool in PROFILES.items():
        for seed in SEEDS:
            for opening in OPENINGS:
                key = strategy, seed, opening
                a, b = (*key, -1), (*key, SPECIALS[tool])
                require(a in rows and b in rows, f"{name} 缺少常规或专属样本 {key}")
                staged = sorted(BREAKDOWN.intersection(fields))
                for k in ("opening", *BEFORE_PICK, *staged, *(n for n in WHALE_FIELDS[:2] if n in fields)):
                    require(rows[a][1][k] == rows[b][1][k], f"{name} 选专属前 {k} 已分歧 {key}")
    return Archive(name, hashlib.sha256(raw).hexdigest(), fields, sources, rows)


def read_experiment(name: str, table: str, raw: bytes, policies, columns):
    """48 distinct seeds x three weapons, independent of the main Lineup cohorts."""
    reader = csv.DictReader(io.StringIO(raw.decode("utf-8-sig"), newline=""), strict=True)
    fields = reader.fieldnames or []
    site = f"{name}/{table}.csv"
    movement = table == "MovementPairs"
    required = MATCH_FIELDS | columns
    if not movement:
        required.update({*ROUND_FIELDS, "opening_taken"})
    if movement or BREAKDOWN.intersection(fields):
        required.update(BREAKDOWN)
        if not movement:
            required.add("build_rank")
    require(len(set(fields)) == len(fields) and all(fields), f"{site} 表头重复或为空")
    missing = sorted((required | {"strategy"}) - set(fields))
    require(not missing, f"{site} 缺少字段 {missing}")
    rows = {}
    for record in reader:
        line = reader.line_num
        where = f"{site} 第 {line} 行"
        require(None not in record and None not in record.values(), f"{where} 列数不符")
        r = {}
        for field in required:
            try:
                value = float(record[field])
            except ValueError:
                raise ValueError(f"{where} {field} 数值无效") from None
            absent = field in SIGNED and value == -1
            require(math.isfinite(value) and (value >= 0 or absent), f"{where} {field} 数值越界")
            if field not in REAL and not field.endswith("_damage"):
                require(value.is_integer(), f"{where} {field} 应为整数")
                value = int(value)
            r[field] = value
        seed, index, policy = r["seed"], r["weapon"], record["strategy"]
        require(seed in BUILD_SEEDS and index in range(3) and policy in policies, f"{where} 局号、武器或策略不符")
        key = seed, index, policy
        require(key not in rows, f"{where} 重复记录 {key}")
        win, zone = r["won"], r["zone"]
        require(win in (0, 1) and 1 <= zone <= 15 and (not win or zone == 15)
                and r["lost"] == 1 - win and not r["timed_out"] and r["failed_room"] == (0 if win else zone),
                f"{where} 结局不符或超时")
        chosen = r["opening"] if movement else r["opening_taken"]
        require(r["planned_opening"] == OPENINGS[BUILD_SEEDS.index(seed) % 3]
                and (movement or r["opening"] == r["planned_opening"])
                and (chosen == r["planned_opening"] or (chosen == -1 and zone == 1)),
                f"{where} 首波计划与实际选择不符")
        require(r["seconds"] > 0 and (win or not r["hp"]), f"{where} 战斗时长或结局生命不符")
        require(index == 2 or not r.get("slow_hits", 0), f"{where} 非潮汐出现减速")
        check_extended(r, where)
        for i, whale in enumerate(WHALE_FIELDS, 1):
            require(zone >= i or not r.get(whale), f"{where} 未到达关卡已有投递鲸实扣")
        for enemy in ("skater", "fork", "ram"):
            if movement:
                continue
            fired, hits, loss = (r[enemy + suffix] for suffix in ATTACK_SUFFIXES)
            require(fired >= hits and bool(hits) == bool(loss), f"{where} {enemy} 攻击统计不符")
        rows[key] = r, line
        if "hurt" in r:
            for i in EARLY:
                hits, loss = r[f"hurt{i}"], r[f"taken_damage{i}"]
                require((i <= zone or not hits) and bool(hits) == bool(loss)
                        and r.get(f"whale_damage{i}", 0) <= loss + .100001, f"{where} 第 {i} 关实扣不符")
            for metric, total, tolerance in (("hurt", "hurt", 0), ("taken_damage", "damage_taken", .200001)):
                delta = sum(r[f"{metric}{i}"] for i in EARLY) - r[total]
                require(delta <= tolerance and (zone > 3 or abs(delta) <= tolerance),
                        f"{where} 前三关与整局 {total} 不符")
    expected = len(BUILD_SEEDS) * 3 * len(policies)
    require(len(rows) == expected, f"{site} 应有 48 局号 × 3 武器 × {len(policies)} 策略，实际 {len(rows)} 行")
    return fields, rows


def read_builds(name: str, raw: bytes) -> dict:
    """Pair four live draft strategies within the independent 48-seed export."""
    columns = {"target_perk", "first_offered_room", "acquired_room", "acquired", "rank", "target_hits",
               "target_damage", "slow_hits", *(k + suffix for k in LEVEL_CAPS for suffix in ("_hits", "_damage"))}
    fields, samples = read_experiment(name, "BuildRoutes", raw, BUILD_TARGETS, columns)
    rows = {}
    for key, (r, line) in samples.items():
        seed, index, policy = key
        win, zone = r["won"], r["zone"]
        where = f"{name}/BuildRoutes.csv 第 {line} 行"
        target, path = BUILD_TARGETS[policy]
        levels = {k: r[k + "_count"] for k in LEVEL_CAPS}
        offered, picked, rank = r["first_offered_room"], r["acquired_room"], r["rank"]
        require(target == r["target_perk"] and rank == (levels[path] if path else 0)
                and r["acquired"] == int(rank > 0) == int(picked > 0),
                f"{where} 目标、获得记录或等级不符")
        latest = zone if "build_time" in fields else zone - 1
        require((not offered or offered <= latest) and (not picked or 0 < offered <= picked <= latest),
                f"{where} 首次出现或获取关越界")
        if "build_time" in fields:
            base = samples[seed, index, "baseline"][0]
            require(all(r[k] == base[k] for k in ("opening_taken", "intro_time", "build_time")),
                    f"{where} 流派选择前的拿牌时刻或弹道不一致")
            require(offered == picked == int(path is not None and r["build_time"] >= 0),
                    f"{where} 优先目标的首次提供和获取记录与起始流派不符")
        require(r["target_hits"] == (r[path + "_hits"] if path else 0)
                and abs(r["target_damage"] - (r[path + "_damage"] if path else 0)) < .100001,
                f"{where} 目标流派与对应命中、伤害不符")
        rows[key] = dict(seed=seed, weapon=index, route=policy, opening=r["opening"], won=win, zone=zone,
                         levels=levels, line=line, rank=rank, offered=offered, picked=picked,
                         hits=r["target_hits"], loss=r["target_damage"], damage=r["damage"])
    return dict(hash=hashlib.sha256(raw).hexdigest(), routes=list(BUILD_TARGETS), fields=fields,
                rows=[rows[key] for key in sorted(rows)])


def read_supplies(name: str, raw: bytes) -> dict:
    """Use treatment assignment, never pickup, to define the paired cohort."""
    policies = ("no_supply", "natural")
    fields, runs = read_experiment(name, "SupplyPairs", raw, policies, EXPOSURE)
    paired = []
    for seed in BUILD_SEEDS:
        for tool in range(3):
            pair = []
            for policy in policies:
                r, line = runs[seed, tool, policy]
                where = f"{name}/SupplyPairs.csv 第 {line} 行"
                if policy == "no_supply":
                    require(not any(r[k] for k in SUPPLY_FIELDS), f"{where} 关闭投放后出现补给记录")
                pair.append(dict(r, line=line))
            off, natural = pair
            if not natural["supply_drops"]:
                require(all(off[k] == natural[k] for k in ("zone", "seconds", "hp", "damage")),
                        f"{name}/SupplyPairs.csv 局号 {seed} 武器 {tool} 零投放对照不一致")
            paired.append(dict(seed=seed, tool=tool, first=off["opening"], v=pair))
    return dict(hash=hashlib.sha256(raw).hexdigest(), fields=fields, pairs=paired)


def read_movement(name: str, raw: bytes) -> dict:
    fields, runs = read_experiment(name, "MovementPairs", raw, WALK_POLICIES, EXPOSURE | WALK_FIELDS)
    groups = []
    for seed in BUILD_SEEDS:
        for tool in range(3):
            trials = []
            for policy in WALK_POLICIES:
                r, line = runs[seed, tool, policy]
                require(all((i <= r["zone"]) == (r[f"port{i}"] > 0) for i in EARLY),
                        f"{name}/MovementPairs.csv 第 {line} 行 逐关时间不符")
                collecting = r["pickup_moves"] or r["pickup_shots"]
                require((not r["dodge_moves"] or policy in ("dodge", "both")) and
                        (not collecting or (policy in ("pickup", "both") and r["supply_landed"])),
                        f"{name}/MovementPairs.csv 第 {line} 行 避险或取件动作与策略、落地记录不符")
                trials.append(dict(r, line=line))
            chosen = {r["build"] for r in trials if r["build"] >= 0}
            require(len(chosen) <= 1, f"{name}/MovementPairs.csv 局号 {seed} 武器 {tool} 初始流派未对齐")
            groups.append(dict(seed=seed, tool=tool, first=trials[0]["planned_opening"], v=trials))
    return dict(hash=hashlib.sha256(raw).hexdigest(), policies=WALK_POLICIES, fields=fields, groups=groups)


def read_triple_test(raw: bytes):
    """Only report the budget automation as run when this archive supplies the evidence."""
    tests = json.loads(raw.decode("utf-8-sig")).get("tests", [])
    match = next((t for t in tests if t.get("fullTestPath") == "PixelShift.Pressure.TripleWaveBudgets"), None)
    return dict(hash=hashlib.sha256(raw).hexdigest(), state=match.get("state")) if match else None


def dataset(base: Archive, current: Archive):
    require(base.rows.keys() == current.rows.keys(), "两版的策略、局号、开局或专属路线不一致")
    archives = (base, current)
    fields = list(dict.fromkeys(base.fields + current.fields))
    sources = list(dict.fromkeys(base.sources + current.sources))
    # Player damage channels can overlap. Only display per-channel figures, never add them together.
    effects = [*EFFECTS, "storm"]
    original = {"vortex", "boss_core", "boss", "split", "secondary", "vortex_first"}
    for field in fields:
        if not field.endswith("_damage") or field.endswith("_attack_damage"):
            continue
        prefix = field.removesuffix("_damage")
        if prefix not in original and prefix not in effects and prefix + "_hits" in fields:
            effects.append(prefix)
    # "storms" counts stationary vortex extensions, not hits during the extra time.
    effects = [e for e in effects if any((e == "storm" or e + "_hits" in a.fields)
                                          and e + "_damage" in a.fields for a in archives)]
    for a in archives:
        for prefix in effects:
            hits, damage = prefix + "_hits", prefix + "_damage"
            if damage not in a.fields:
                continue
            for line, row in a.rows.values():
                require(isinstance(row[damage], (int, float)) and row[damage] >= 0,
                        f"{a.name}/Lineup.csv 第 {line} 行 {damage} 伤害无效")
                if hits in a.fields:
                    require(isinstance(row[hits], int) and row[hits] >= 0 and (row[hits] or not row[damage]),
                            f"{a.name}/Lineup.csv 第 {line} 行 {hits} 命中次数与伤害不符")
    # Keep source line numbers to allow checking any matched example in the unmodified exports.
    pairs = []
    for key in sorted(base.rows):
        profile, seed, opening, special = key
        if profile == "retarget":
            continue
        pair = [seed, PROFILES[profile], opening, int(special >= 0)]
        for a in archives:
            line, row = a.rows[key]
            pair.append([line, *(row[k] for k in a.fields)])
        pairs.append(pair)
    info = [dict(label=a.name, hash=a.sha256, count=len(a.rows), fields=a.fields, sources=a.sources,
                 builds=a.builds, supply=a.supply, triple=a.triple_test, movement=a.movement)
            for a in archives]
    return dict(versions=info, fields=fields, sources=sources, effects=effects, names=NAMES, pairs=pairs,
                caps=LEVEL_CAPS, extended=sorted(NEW_FIELDS | BREAKDOWN | {"build_rank"}), original=ORIGINAL_GROUPS)


PAGE = """<!doctype html>
<html lang="zh-CN"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>怪群压力与通关对照 · 夜班退货</title>
<link rel="stylesheet" href="@@site.css@@">
<style>
body{font-variant-numeric:tabular-nums;--prior:#485e83;--next:#00766c;--tint:#e2f3eb}
nav{margin-bottom:15px;padding:15px 0}header{padding:0}header .eyebrow{margin-bottom:5px}
h1{font-size:clamp(2rem,3.4vw,2.7rem);margin:.16em 0}
h2{margin-top:1.55em;padding-top:.9em}h3{margin-top:1.15em}header .lead{font-size:1rem;max-width:100%}
.tools,.filter{display:flex;align-items:end;flex-wrap:wrap;gap:12px;max-width:100%}
.tools{background:var(--white);border:1px solid var(--rule);padding:10px 16px;border-radius:8px}
label{display:grid;gap:3px;min-width:0;color:var(--grey);font-size:.84rem;font-weight:650}
.tools label{flex:1 1 140px}.filter label{flex:1 1 160px}
select,input,button{min-width:0;min-height:44px;padding:7px 11px;font-weight:500}
label select,label input{width:100%;font-size:.96rem}
button:disabled{opacity:.5;cursor:default}.actions{margin:16px 0}
#sample{margin:8px 0;color:var(--grey);font-size:.9rem}
.results{display:grid;grid-template-columns:1.2fr 1fr 1fr 1fr;background:var(--dark);color:white;border-radius:8px;overflow:hidden}
.results>div{padding:12px 20px;border-right:1px solid #335069}
.results b{display:block;font:700 clamp(1.35rem,2.2vw,2rem)/1.45 var(--mono);color:var(--lime);margin:.2rem 0}
.results small{color:#c1d9e6;display:block}.results span{display:block;font-size:.91rem}
.compare{display:inline-flex;gap:7px;align-items:center}.compare:before{content:"";background:currentColor;width:.72em;height:.72em}
.a{color:var(--prior)}.b{color:var(--next);font-weight:700}.legend{display:flex;align-items:center;gap:8px 18px;flex-wrap:wrap;margin:16px 0 10px;font-size:.92rem}
.legend label{margin-left:auto;display:flex;align-items:center;gap:8px}.legend select{width:auto}
.chart{display:grid;grid-template-columns:repeat(15,minmax(0,1fr));background:var(--white);border:1px solid var(--rule);padding:12px 1% 6px;border-radius:6px}
.slot{display:block;border:1px solid transparent;border-radius:3px;background:transparent;padding:0;width:100%;font-size:.86rem}
.slot .sticks{display:flex;align-items:flex-end;gap:6%;height:145px;justify-content:center;border-bottom:1px solid #95b4b4;
background:repeating-linear-gradient(to bottom,#cbdcdf 0 1px,transparent 1px 25%)}
.sticks i{display:block;width:28%;max-width:22px;background:var(--prior)}
.sticks i+i{background:var(--next)}.slot span{display:block;padding:6px 0 1px}.gate span{color:var(--orange);font-weight:800}
.slot:focus-visible{position:relative;z-index:1;outline-offset:0}
#detail{padding:12px 16px;background:var(--tint);border-radius:0 0 6px 6px;line-height:1.7}
#detail>span{display:block}#detail strong{color:var(--teal)}.band{margin:14px 0;padding:12px 0;border-bottom:1px solid var(--rule)}
.scroll{margin:12px 0 17px;border-radius:5px;max-width:100%}
.scroll:focus-visible{outline:2px solid var(--orange)}
table{margin:0;display:table;width:100%;font-size:.92rem;line-height:1.52}
th,td,td:first-child,th:first-child,td:last-child{padding:10px 13px;min-width:0;vertical-align:middle;text-align:right;white-space:nowrap}
td:first-child,th:first-child{text-align:left;position:sticky;left:0;z-index:1}
tr:nth-child(odd) td:first-child{background:var(--white)}
tr.selected td{background:#daf2e8!important}
td:first-child small{display:block;font:normal .79rem/1.55 var(--mono);white-space:normal;max-width:13em}
td .a,td .b{display:block}td b{color:var(--teal)}
.inline{display:inline-flex;gap:8px;align-items:center}
.inline i{font-style:normal;color:var(--grey);font-weight:400}
.at{display:flex;flex-wrap:wrap;justify-content:space-between;gap:8px;align-items:center}
.at h3,.at p{margin:0}#position{margin-right:auto}code{word-break:break-all}
.fields{display:flex;flex-wrap:wrap;gap:6px}.fields code{font-size:.82rem}
.trace{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,260px),1fr));gap:10px}
.trace article{background:var(--white);padding:12px 16px;border-left:3px solid var(--teal);border-radius:3px}
.trace article b{display:block;font-size:1.15rem}.trace article p{margin:.1em 0}
.meter{position:relative;display:block;width:100%;height:6px;margin-top:6px;background:#e2e9e9;border-radius:3px}
.meter i{display:block;height:100%;background:var(--teal);border-radius:3px}
.capacity{height:13px;background:#e49964;margin:.65em 0}.capacity:after{content:"";position:absolute;left:var(--ref);height:21px;top:-4px;width:2px;background:var(--dark)}
.capacity-key{display:flex;gap:1em;flex-wrap:wrap;align-items:center;margin:8px 0;color:var(--grey);font-size:.87rem}
.capacity-key i{display:inline-block;width:1em;height:.8em;margin-right:.35em;background:var(--teal)}
.capacity-key span:nth-child(2) i{background:#e49964}.capacity-key span:last-child i{background:var(--dark);width:2px;height:1em}
.trace article>strong{display:block;font:700 1.37rem/1.55 var(--mono);color:var(--teal)}
#budgetNote,#experimentFoot{margin-top:.75em}#experimentNote .inline{display:inline-flex}
#explain{border-left:3px solid var(--orange);padding-left:.8em;margin:12px 0 0}
#experiments .tools label{flex-basis:155px}.light{color:var(--grey)}
#experiments .at{margin:1.1em 0}.routeChoice{max-width:22em}
#experiments .caseTrace td:first-child small{white-space:nowrap}
#builds td:first-child small{white-space:nowrap}#builds details{padding:13px 14px}
@media(min-width:841px){
 #curve{position:relative}#curve h2{margin-top:.9em;margin-bottom:.6em;padding-top:.68em}
 .legend{position:absolute;top:16px;right:0;margin:0}.legend label{margin-left:18px}
 #detail>span{margin-left:6rem}#detail strong{float:left}
}
@media(max-width:840px){
 .results{grid-template-columns:1fr 1fr}.results>div{padding:13px 16px;border-bottom:1px solid #335069}
 .tools{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));padding:12px;gap:9px}
 .tools button{min-height:45px}.legend label{margin-left:0}
 td,th,td:first-child,th:first-child,td:last-child{padding:9px 10px;font-size:.86rem}
 td:first-child small{max-width:9em}.slot{font-size:.75rem}.slot .sticks{height:120px}
 .scroll{border-right:1px solid var(--rule)}.slot .sticks i{width:36%}
}
@media(max-width:620px){
 .results>div{padding:12px}.results small{font-size:.8rem}
 td .inline{display:grid;gap:1px}td .inline i{display:none}.filter label{flex-basis:130px}
 #detail{padding:9px 10px;font-size:.88rem}#detail .inline{gap:3px}
 .legend select{font-size:.87rem}.legend{gap:8px 13px}.legend label{flex:1;justify-content:end}
 .legend label span{display:none}
 .legend label>select{min-width:8.3em;max-width:11.7em}
 #curve h2{margin-top:1em}.small{font-size:.84rem}.actions{gap:6px 12px}
 .scroll:not(.narrow)::after{display:block;position:sticky;left:0;content:"左右滑动查看整表 →";font-size:.78rem;padding:.25em 0;color:var(--grey)}
}
@media print{.chart,.legend,.filter,.tools,nav,.actions{display:none}.results>div{background:white;color:var(--ink)}
 .results small,.results b{color:var(--ink)}.scroll{overflow:visible}th,td,td:first-child,th:first-child,td:last-child{font-size:8pt;padding:3px}}
</style></head>
<body><main id="top">
<nav><a href="@@index.html@@">PIXEL SHIFT</a><a href="@@05-qa/index.html@@">实机验收</a>
<a href="@@03-design/level.html@@">关卡设计</a><a href="@@03-design/balance.html@@">战斗预算</a>
<a href="@@05-qa/pressure.html@@">多种打法对照</a></nav>
<header><p class="eyebrow" id="rounds">05　/　规则模拟　·　Lineup</p>
<h1>怪群压力与通关对照</h1>
<p class="lead">用相同的局号、打法与首波强化重跑 15 关。这里统计程序控制角色的结果，不能推算真人通关率或判断打击感。</p></header>
<noscript>请启用浏览器脚本查看离线数据。此页无需联网。</noscript>
<div class="tools" id="controls">
<label>选牌路线<select id="route"><option value="0">常规</option><option value="1">第 2 关后选专属</option></select></label>
<label>武器<select id="weapon"><option value="">全部三把</option><option value="0">赤隼 · 弱点</option><option value="1">双曜</option><option value="2">潮汐</option></select></label>
<label>首波计划<select id="opening"><option value="">全部三种</option><option value="5">分叉弹</option><option value="6">大号弹</option><option value="7">追踪弹</option></select></label>
<button id="reset" type="button">重置筛选</button>
</div>
<p id="sample" role="status"></p><div id="facts" class="results"></div>
<p class="small" id="explain" hidden></p>
<div class="actions"><a href="#curve">逐关对照</a><a href="#early">前三关</a><a href="#replay">通关变化</a>
<a href="#pressure">敌人出手</a><a href="#density" data-section="density" hidden>敌群与补给</a><a href="#growth">强化命中</a>
<a href="#experiments" data-section="experiments" hidden>同局补给与走位</a>
<a href="#builds" data-section="builds" hidden>流派成长</a><a href="#cases">查局号</a><a href="#audit">校验记录</a></div>

<section id="curve"><h2>在哪一关倒下？</h2>
<div class="legend"><span class="compare a" data-version="0"></span><span class="compare b" data-version="1"></span>
<label><span>对照项</span><select id="metric" aria-label="对照项"><option value="loss">到达后的阵亡率</option><option value="reach">到达率</option>
<option value="time">两版都过关的用时</option></select></label></div>
<div id="bars" class="chart" role="group" aria-label="选择第 1 至 15 关"></div>
<div id="detail" role="status"></div>
<p id="chartNote" class="small"></p>
<p>阵亡率用当关阵亡局数除以实际到达局数。看“其中阵亡”时，只比较两版都到达的样本。用时仅对两版都通过这一关的样本取战斗秒数的平均值。</p>
<div class="scroll" tabindex="0" role="region" aria-label="逐关到达与通过"><table>
<thead><tr><th>关卡</th><th>阵亡 / 到达</th><th>阵亡率</th><th>都到达</th>
<th>其中阵亡</th><th>都过关</th><th>过关用时 · 秒</th></tr></thead><tbody id="rooms"></tbody></table></div>
<div class="at"><a href="#controls">更换武器或开局 ↑</a><a id="viewDeaths" href="#cases">查看所选关的阵亡记录</a></div>
</section>

<section id="early"><h2>前三关实际扣了多少？</h2>
<p>实扣包括生命和护盾，屏障完全挡下的不计。左侧保留各版实际到达的局均值。右侧只比较两版都进了这一关的记录，阵亡前的战斗也计入。</p>
<div class="scroll" tabindex="0" role="region" aria-label="前三关实扣">
<table><thead><tr><th>关卡</th><th>到达局数</th><th>局均实扣</th><th>都到达</th><th>配对局均实扣</th>
<th>配对局均受击</th><th>配对卡位总次</th></tr></thead><tbody id="starts"></tbody></table></div>
<p id="earlyNote" class="small"></p>
<div id="firstChoices" hidden>
<h3>第一关分三段比较</h3>
<p>前四只结束后选弹道，后八只结束后选流派，第二波十五只清完才到关末选牌。按每段实际开始的局数计算，中途阵亡的局也计入。后两段以拿到前一段的牌为开始依据。时间从开局累计，取实际拿到该牌的局的中位数。只记录前两次拿牌时间。</p>
<div class="scroll" tabindex="0" role="region" aria-label="首关三个阶段">
<table><thead><tr><th>阶段</th><th>版本</th><th>开始</th><th>阵亡</th><th>局均受击</th><th>局均实扣</th><th>实扣中位数</th><th>拿牌时间 · 秒</th></tr></thead>
<tbody id="firstParts"></tbody></table></div>
<p id="firstRanks" class="small"></p>
<details><summary>第一关、第二关的伤害来源明细</summary>
<p>各项列本关全部实扣中的占比。只列文件直接记录的来源，缺列或无实扣时显示“—”。</p>
<div class="scroll" tabindex="0" role="region" aria-label="前两关的敌人伤害占比"><table>
<thead><tr><th>关卡</th><th>版本</th><th>跑单仔</th><th>扫码蜂</th><th>滑轮仔</th><th>双管鸥</th><th>投递鲸</th></tr></thead>
<tbody id="firstSources"></tbody></table></div></details>
</div>
<details><summary>各版实际到达后的实扣中位数与 P90</summary>
<p class="small">包含本关阵亡的局。P90 将实扣从低到高排序，取到达局数的 90% 向上取整所对应的那一项。首击到首杀的间隔只统计两者都有记录的局，按每局的差值取中位数。</p>
<div class="scroll" tabindex="0" role="region" aria-label="前三关受伤分布"><table>
<thead><tr><th>关卡</th><th>实际到达</th><th>实扣中位数</th><th>实扣 P90</th><th>零受伤局数</th></tr></thead>
<tbody id="distribution"></tbody></table></div><p class="small" id="firstInterval"></p></details>
<div id="whales" hidden><h3>投递鲸在前三关造成多少实扣？</h3>
<p>按两版都到达该关的局计算。占比用投递鲸实扣总和除以这批局当关的全部实扣。没有分关记录的版本无法回推。</p>
<div class="scroll" tabindex="0" role="region" aria-label="投递鲸造成的分关实扣">
<table><thead><tr><th>关卡</th><th>都到达</th><th>受鲸伤害局数</th><th>鲸的局均实扣</th><th>当关实扣占比</th></tr></thead>
<tbody id="whaleRows"></tbody></table></div></div></section>

<section id="replay"><h2>通关数变化来自哪些局？</h2>
<p>两版都通关的用时按同一批完整战斗求均值。点选上方武器或开局，可展开对应的单项对照。</p>
<div class="scroll" tabindex="0" role="region" aria-label="通关与翻转">
<table><thead><tr><th>选择</th><th>配对数</th><th>通关数</th><th>败转胜</th><th>胜转败</th><th>都通关</th><th>通关用时 · 秒</th></tr></thead>
<tbody id="results"></tbody></table></div>
<p id="progressNote" class="small"></p>
<p id="stable" class="small"></p></section>

<section id="pressure"><h2>敌人出手与实扣来源</h2>
<div class="filter"><label>以下整局统计的比较范围<select id="scope">
<option value="all">全部配对</option><option value="both">两版都通关</option>
<option value="same">通过关数相同</option></select></label></div>
<p id="cohort" class="band" role="status"></p>
<div id="density" hidden>
<h3>三倍编成，实际入场多少只？</h3>
<p>按每局已开始的波次，累加原编成的数量作为比较基数。柱长代表这批波次的应出总数。局内分批入场，结束时可能还有敌人排队。这里的倍率不等于同场数量的倍率。</p>
<div class="capacity-key"><span><i></i>实际入场</span><span><i></i>尚未入场</span><span><i></i>相同波次的原编成</span></div>
<div class="trace" id="densityCards"></div>
<p id="budgetNote" class="small"></p>
<details><summary>核对原编成、各版波次与证据</summary>
<p>原编成取自 ShiftContinuityTests.cpp 的 FWaveBudgets::Original，包括首领本身。下方列出每关各波原始数量。主表脚本不接挑战，额外红蜂不在原编成内。旧版没有入场统计列时不估算其实际生成数。各版独立按自己开到的最后一波取数。</p>
<div class="scroll" tabindex="0" role="region" aria-label="原编成和各阶段应出、实出"><table>
<thead><tr><th>关卡</th><th>原编成各波只数</th><th>累计波数</th><th>累计原编成</th><th>累计三倍预算</th></tr></thead>
<tbody id="originalRows"></tbody></table></div>
<p id="budgetTest" class="small"></p></details>
<div class="scroll" tabindex="0" role="region" aria-label="开始波次、应出数量与实际生成">
<table><thead><tr><th>敌群</th><th data-version="0"></th><th data-version="1"></th><th>变化</th></tr></thead>
<tbody id="counts"></tbody></table></div>
<p class="small">每波生成数按总生成数除以已开始波数。集体冲锋只计至少两只敌人同时锁定路线的次数。对比完整战役时，可在上方选择“两版都通关”。</p></div>
<div id="supplies" hidden><h3>投放的补给有多少被拾取？</h3>
<div class="scroll" tabindex="0" role="region" aria-label="投放与领取补给">
<table><thead><tr><th>版本</th><th>投放</th><th>落地</th><th>领取</th><th>领取 / 落地</th>
<th>生命实增</th><th>护盾实增</th><th>未领取的局</th></tr></thead><tbody id="supplyRows"></tbody></table></div>
<p class="small" id="supplyNote"></p></div>
<h3 id="paceTitle" hidden>每分钟出手、受击与击败</h3>
<div class="scroll narrow" tabindex="0" role="region" aria-label="战斗节奏"><table>
<thead><tr><th>战斗节奏</th><th data-version="0"></th><th data-version="1"></th><th>变化</th></tr></thead>
<tbody id="pace"></tbody></table></div>
<p class="small">每分钟数据按总量除以总战斗分钟计算。首击和首杀取有记录的局的中位数。追击卡位按模拟器记录的停滞次数统计。击败与出手的频率只反映战斗节奏，不能反推出刷新总数或同时在场的敌人数。</p>
<div class="scroll" tabindex="0" role="region" aria-label="各敌人攻击明细">
<table><thead><tr><th>敌人</th><th>出手</th><th>命中</th><th>命中率</th><th>实扣</th><th>实扣占比</th><th>每分钟实扣</th></tr></thead>
<tbody id="enemies"></tbody></table></div>
<p class="small">出手按实际发出的攻击计数，命中只计造成实扣的攻击。占比用该来源实扣除以全部实扣。各来源分别保留一位小数，相加可能略有误差。来源记录覆盖整局，不能据此判断某关的具体死因。</p>
</section>

<section id="growth"><h2>哪些强化实际命中过？</h2>
<div id="levelsSummary" hidden>
<p>沿用整局范围，按结局时的等级统计。未获得计为 0 级。炮台部署是整局累计次数，不能当作同时在场的炮台数。</p>
<div class="scroll" tabindex="0" role="region" aria-label="主表三类流派的等级">
<table><thead><tr><th>流派</th><th>上限</th><th>获得局数</th><th>局均等级</th>
<th>满级局数</th><th>获得后有命中</th></tr></thead><tbody id="levelRows"></tbody></table></div>
<p class="small" id="deployNote"></p></div>
<p>沿用上方整局筛选。每项分别列出有命中的局数和实际造成的伤害。未见命中可能是没选到，也可能是拿到后没触发。不同效果可以同时发生，表内占比不能直接相加。</p>
<div class="scroll" tabindex="0" role="region" aria-label="强化命中与伤害">
<table><thead><tr><th>效果</th><th>有命中的局数</th><th>命中次数</th><th>实际伤害</th><th>占总伤害</th><th>每分钟伤害</th></tr></thead>
<tbody id="effects"></tbody></table></div>
<p id="extension" class="small"></p>
<div id="extra" hidden><h3>新增数值记录</h3>
<p class="small">两版字段不同时，仅列出有数值记录的一侧。下表对当前范围的原始数值取局均值。</p>
<div class="scroll" tabindex="0" role="region" aria-label="新增指标"><table>
<thead><tr><th>字段</th><th data-version="0"></th><th data-version="1"></th><th>变化</th></tr></thead><tbody id="extras"></tbody></table></div></div>
</section>

<section id="builds" hidden><h2>优先拿一种强化，最后能升到几级？</h2>
<p>这里单独读取 BuildRoutes.csv。48 个局号各用三把武器，分别走常规、无人机群、闪电、工程师四条路线。优先路线遇到目标就拿或升级，没遇到沿用常规策略。此处有独立筛选，不并入页首的 96 个局号。</p>
<div class="tools"><label>独立测试版本<select id="buildVersion"></select></label>
<label>武器<select id="buildWeapon"><option value="">全部三把</option><option value="0">赤隼</option><option value="1">双曜</option><option value="2">潮汐</option></select></label>
<label>首波计划<select id="buildOpening"><option value="">全部三种</option><option value="5">分叉弹</option><option value="6">大号弹</option><option value="7">追踪弹</option></select></label>
<label>统计的强化<select id="buildType"><option value="drone">无人机群</option><option value="arc">连锁闪电</option><option value="turret">工程师炮台</option></select></label></div>
<p id="buildNote" role="status" class="band"></p>
<p id="buildPolicy" class="small" hidden>首关清完前十二只即可选流派。常规路线按局号选一张，三条优先路线各拿自己的目标牌。后续遇到该牌时优先升级。比较结果同时受起始选择和后续升级影响。</p>
<p id="buildLimit" class="small"></p>
<div class="scroll" tabindex="0" role="region" aria-label="不同选牌策略下的流派等级分布">
<table><thead id="rankHead"></thead><tbody id="rankRows"></tbody></table></div>
<p class="small">等级分布包括阵亡局。0 级表示本局未持有这一种强化。柱长按该行局数计算。优先选某条路线时仍可能拿到其他流派的强化。</p>
<h3>同局号改选优先路线</h3>
<p>下表将每条优先路线与同局号、同武器、同开局的常规路线逐对比较。获取和命中记录针对各行自己的目标。结果包含没见到目标牌的局。</p>
<div class="scroll" tabindex="0" role="region" aria-label="指定策略与常规路线对照">
<table><thead><tr><th>优先目标</th><th>见到 / 获得</th><th>首获关中位</th><th>有命中</th><th>目标伤害占比</th>
<th>通关数</th><th>败转胜</th><th>胜转败</th></tr></thead><tbody id="routeRows"></tbody></table></div>
<p class="small">首获关只统计拿到目标的局。伤害占比按该路线所有局的目标伤害合计除以总伤害合计。通关数从常规到优先排列，可能同时受生存时长和其他选牌影响。</p>
<details><summary>按局号查看四条选牌记录</summary>
<div class="filter"><label>局号<select id="buildSeed"></select></label></div>
<div class="scroll" tabindex="0" role="region" aria-label="单局优先路线明细"><table>
<thead><tr><th>路线</th><th>武器</th><th>首波计划</th><th>结局</th><th>无人机群</th><th>闪电</th><th>炮台</th><th>原表行号</th></tr></thead>
<tbody id="buildExample"></tbody></table></div></details>
</section>

<section id="experiments" hidden>
<h2 id="experimentTitle">同局号改变补给和走位</h2>
<p>每张表单独跑 48 个局号和三把武器，同局号、同武器、同一首波计划逐对比较。关数增加指箭头右侧的策略通过了更多关卡。下方筛选独立于主表。所有结果只描述模拟脚本，不能推算真人收益。</p>
<div class="tools">
<label>对照试验<select id="experiment"></select></label>
<label>武器<select id="experimentWeapon"><option value="">全部三把</option><option value="0">赤隼</option><option value="1">双曜</option><option value="2">潮汐</option></select></label>
<label>首波计划<select id="experimentOpening"><option value="">全部三种</option><option value="5">分叉弹</option><option value="6">大号弹</option><option value="7">追踪弹</option></select></label>
<label id="experimentActionLabel" hidden>对照方式<select id="experimentAction">
<option value="1">常规 → 主动避险</option><option value="2">常规 → 主动取补给</option><option value="3">常规 → 两者都做</option>
<option value="4">主动避险 → 两者都做</option><option value="5">主动取补给 → 两者都做</option></select></label>
</div>
<p class="band" id="experimentNote" role="status"></p>
<div id="experimentFacts" class="results"></div>
<p class="small" id="experimentFoot"></p>
<div class="scroll" tabindex="0" role="region" aria-label="同局策略的出局与补给">
<table><thead><tr><th>脚本条件</th><th>通关 / 总局</th><th>局均战斗秒</th><th>局均实扣</th><th>领取的局</th><th>领取次数</th><th>生命实增</th><th>护盾实增</th></tr></thead>
<tbody id="experimentRows"></tbody></table></div>
<div id="movementDetails" hidden>
<h3>四种脚本实际采取的动作</h3>
<p class="small">同一批初始流派、移动速度和瞄准误差。动作按原始计数求和，取补给的动作和射击不保证成功领取。</p>
<div class="scroll" tabindex="0" role="region" aria-label="四种脚本实际操作"><table>
<thead><tr><th>策略</th><th>通关 / 总局</th><th>到第 3 关</th><th>避险移动</th><th>取补给移动</th><th>取补给射击</th><th>卡位</th></tr></thead>
<tbody id="actionRows"></tbody></table></div></div>
<div class="at"><h3>同一关，谁走得更远？</h3><label class="routeChoice">显示关卡<select id="experimentRooms">
<option value="reached">至少有一局到达</option><option value="all">全部十五关</option></select></label></div>
<p>阵亡率按每组实际到达局数计算。“都到达”只留下两个条件都打到这一关的同局对照，前三关可比较这些局的实扣。数字沿上方对照顺序排列。</p>
<div class="scroll" tabindex="0" role="region" aria-label="同局逐关阵亡与实扣"><table>
<thead><tr><th>关卡</th><th>阵亡 / 到达</th><th>阵亡率</th><th>都到达</th><th>其中阵亡</th><th>配对局均实扣</th></tr></thead>
<tbody id="pairedLevels"></tbody></table></div>
<details><summary>查看同局原始记录和行号</summary>
<div class="filter"><label>比较结果<select id="experimentResult">
<option value="all">全部</option><option value="plus">多过关</option><option value="minus">少过关</option><option value="equal">过关数相同</option>
<option value="empty">后一组未投放</option><option value="claimed">后一组有领取</option></select></label>
<label>局号与武器<select id="experimentSeed"></select></label></div>
<div class="scroll" tabindex="0" role="region" aria-label="同局配对原始记录">
<table class="caseTrace"><thead><tr><th>策略</th><th>结局</th><th>战斗秒</th><th>总实扣</th><th>投放 / 落地 / 领取</th><th>生命实增</th><th>护盾实增</th><th>原表行号</th></tr></thead>
<tbody id="experimentCases"></tbody></table></div><p id="experimentCaseNote" class="small"></p></details>
</section>

<section id="cases"><h2>按局号复核</h2>
<p class="small">使用页首的武器、开局和路线，另选下方结局与原始字段。行号含表头，可直接回查两份 Lineup.csv。一个局号可对应多个开局与武器。输入局号前几位即可筛选。</p>
<div class="filter">
<label>结局<select id="outcome"><option value="all">全部记录</option><option value="up">败转胜</option>
<option value="down">胜转败</option><option value="both">都通关</option><option value="same">通过关数相同</option>
<option value="farther">复测多过关</option><option value="earlier">复测少过关</option>
<option value="waiting">复测有敌人未入场</option>
<option value="dead">所选关任一版阵亡</option><option value="passed">所选关都过关</option></select></label>
<label>局号<input id="seed" inputmode="numeric" type="search" maxlength="12" placeholder="如 710001"></label>
<label>原表字段<select id="column"></select></label></div>
<div class="scroll" tabindex="0" role="region" aria-label="局号明细"><table>
<thead><tr><th>局号</th><th>武器 · 开局</th><th>结局</th><th>总实扣</th><th id="field"></th><th>原表行号</th></tr></thead><tbody id="records"></tbody></table></div>
<div class="actions"><span id="position" role="status"></span><button id="back" type="button">上一页</button>
<button id="more" type="button">下一页</button><a href="#controls">更换范围 ↑</a></div>
</section>

<section id="audit"><h2>样本与校验记录</h2>
<p id="receipt"></p>
<p>每个局号各试三种首波强化。赤隼采用瞄准弱点的脚本，另一个优先转火的脚本只做校验。常规与专属分开统计，未活到第 2 关结算的记录仍归原计划路线。对齐的是选牌策略，后续可选的牌和实际选择可能改变。</p>
<p id="plannedNote" hidden>新表按 planned_opening 对齐首波计划。opening 是实际选择，-1 表示拿到首波强化前已结束。旧表没有计划列时使用实际选择配对。</p>
<p id="buildAudit" hidden></p>
<details open><summary>数据来源与文件指纹</summary><div id="files"></div></details>
<details><summary>生成前检查了什么？</summary>
<ul><li>每版逐项核对 96 个局号、4 套脚本、3 种开局、2 条路线。跨版本按策略、局号、开局和专属请求配对，不依赖行序。每版内部复查选专属前两关的用时、受击、实扣、卡位和第一关后的选择。</li>
<li>复查胜负、到达关、首领击败数、逐关时间和首次命中、击败时刻。武器与开火记录一致，非潮汐路线无减速命中。</li>
<li>各来源命中次数之和须等于实扣次数。实扣按各项与总计各自最多 0.05 点的舍入差核对。前三关明细不得超过整局合计，前三关内结束的记录须与整局相符。</li>
<li>图表中“—”代表没有分母或该版没有记录相应字段。颜色与排列始终按页首版本顺序，窄屏的配对数据上行是基准版，下行是复测版。相同局号经过不同开局会重复出现，配对数不能当作独立玩家数。</li></ul></details>
</section><footer><a href="@@05-qa/index.html@@">实机验收</a><a href="#top">回到页首 ↑</a><span>夜班退货　/　Lineup</span></footer>
</main><script id="data" type="application/json">@@data@@</script><script>@@js@@</script></body></html>
"""


SCRIPT = r"""
"use strict";
const $ = id => document.getElementById(id);
const {versions, fields, sources, effects, names, pairs, caps, extended, original} = JSON.parse($("data").textContent);
const originalWaves=original.flat(), cumulative=[0];
for(const n of originalWaves)cumulative.push(cumulative.at(-1)+n);
const weapons = ["赤隼","双曜","潮汐"], openings = {5:"分叉弹",6:"大号弹",7:"追踪弹"};
const side = f => [f(0), f(1)];
const [prior,next] = versions.map(v=>v.label);
const show = (id,html) => $(id).innerHTML=html;
const write = (id,text) => $(id).textContent=text;
const esc = v => String(v).replaceAll("&","&amp;").replaceAll("<","&lt;").replaceAll(">","&gt;");
const fmt = (v,d=0) => Number.isFinite(v) ? v.toLocaleString("zh-CN",{minimumFractionDigits:d,maximumFractionDigits:d}) : "—";
const pct = (n,d) => d ? fmt(100*n/d,1)+"%" : "—";
const row = (...cells) => "<tr>"+cells.map(c=>"<td>"+c+"</td>").join("")+"</tr>";
const duo = (a,b) => `<span class="inline"><span class="a">${a}</span><i>→</i><span class="b">${b}</span></span>`;
const compare = f => duo(...side(f));
const has = (s,k) => versions[s].fields.includes(k);
const available = (arr,s,k) => arr.length && has(s,k);
const meter = (n,total) => `<span class="meter" aria-hidden="true"><i style="width:${total?100*n/total:0}%"></i></span>`;
const paths = {drone:"无人机群",arc:"连锁闪电",turret:"工程师炮台"};
const buildIDs = {20:"无人机群",11:"连锁闪电",21:"工程师炮台"};
const plans = {baseline:"常规",swarm:"无人机群",lightning:"闪电",engineer:"工程师"};
const label = k => names[k] ? `${esc(names[k])}<small>${esc(k)}</small>` : `<code>${esc(k)}</code>`;
const sum = (arr,s,k) => arr.reduce((a,p)=>a+p.v[s][k],0);
const mean = (arr,s,k) => arr.length ? sum(arr,s,k)/arr.length : null;
const count = (arr,s,test) => arr.reduce((n,p)=>n+Number(test(p.v[s])),0);
const cleared = r => r.won ? 15 : r.zone-1;
const wins = (arr,s) => sum(arr,s,"won");
const sameWin = p => p.v.every(r=>r.won);
const sameEnd = p => cleared(p.v[0])===cleared(p.v[1]);
const flipped = (p,s) => p.v[s].won===1 && !p.v[1-s].won;
const fallen = (r,i) => r.zone===i && !r.won;
const together = (arr,i) => arr.filter(p=>p.v.every(r=>r.zone>=i));
const complete = (arr,i) => arr.filter(p=>p.v.every(r=>cleared(r)>=i));
const ending = r => r.won ? "通关" : "第 "+r.zone+" 关阵亡";
const stat=(title,main,note)=>`<div><span>${title}</span><b>${main}</b><small>${note}</small></div>`;
const all = pairs.map(([seed,tool,first,special,a,b])=>{
  const v=side(s=>Object.fromEntries(versions[s].fields.map((k,i)=>[k,(s?b:a)[i+1]])));
  return {seed,tool,first,special,v,lines:[a[0],b[0]]};
});
let selection=[], levels=[], room=3, page=0;

function summary(arr) {
  const [old,now]=side(s=>wins(arr,s));
  const [down,up]=side(s=>arr.filter(p=>flipped(p,s)).length);
  const both=arr.filter(sameWin);
  return {old,now,down,up,both};
}
function renderWins() {
  const a=selection, {old,now,down,up,both}=summary(a);
  const route=$("route").selectedOptions[0].text;
  const acquired=side(s=>count(a,s,r=>r.zone>=3));
  const early=side(s=>count(a,s,r=>r.opening<0));
  const note=($("route").value==="1" ? "，两版实际选到专属 "+acquired.join(" → ")+" 局" : "")+
      (early.some(Boolean)?"，首波选牌前结束 "+early.join(" → ")+" 局":"");
  write("sample",`${a.length} 对 · ${new Set(a.map(p=>p.seed)).size} 个局号 · ${route}${note}。数字按 ${prior} → ${next} 排列。`);
  const reach=Math.max(...a.map(p=>p.v[1].zone));
  $("explain").hidden=now>0;
  write("explain",`${next} 当前筛选最远到第 ${reach} 关（${count(a,1,r=>r.zone===reach)} 局），没有通关记录。`+
    (reach<15?"后续关卡没有战斗记录，不能据此判断这些关卡的难度。":""));
  show("facts",stat("通关局数",old+" → "+now,pct(old,a.length)+" → "+pct(now,a.length))+
    stat("败转胜 / 胜转败",up+" / "+down,"净变化 "+(now>old?"+":"")+(now-old)+" 局")+
    stat("两版都通关",both.length,"两版都失败 "+(a.length-both.length-up-down)+" 局")+
    stat("卡位次数",comparePlain(s=>sum(a,s,"stalls")),"涉及 "+comparePlain(s=>count(a,s,r=>r.stalls>0))+" 局"));
  const groups=[["合计",a]];
  for(const [i,name] of weapons.entries()){
    const w=a.filter(p=>p.tool===i);
    if(!w.length)continue;
    if(w.length<a.length)groups.push([name,w]);
    if($("opening").value==="")for(const [op,title] of Object.entries(openings)){
      groups.push([name+" · "+title,w.filter(p=>p.first===+op)]);
    }
  }
  show("results",groups.map(([title,g])=>{
    const t=summary(g);
    return row(title,g.length,duo(t.old,t.now),t.up,t.down,t.both.length,compare(s=>fmt(mean(t.both,s,"seconds"),1)));
  }).join(""));
  const keys=["first_card","second_card","third_card"];
  const four=together(a,4);
  const better=a.filter(p=>cleared(p.v[1])>cleared(p.v[0])).length;
  const worse=a.filter(p=>cleared(p.v[1])<cleared(p.v[0])).length;
  const matched=a.filter(p=>p.v.every(r=>r.build>=0));
  const samePath=matched.filter(p=>p.v[0].build===p.v[1].build);
  write("progressNote",`复测多过关 ${better} 对，少过关 ${worse} 对。`+
    (has(0,"build")&&has(1,"build")?`两版都拿到流派的 ${matched.length} 对中，初始流派相同 ${samePath.length} 对。`:""));
  write("stable",`两版通过关数相同的有 ${a.filter(sameEnd).length} 对。两版都进第 4 关的 ${four.length} 对中，前三次关末选牌编号全部相同的有 ${four.filter(p=>keys.every(k=>p.v[0][k]===p.v[1][k])).length} 对。编号相同不保证卡牌数值相同。`);
}
function comparePlain(f){return side(f).join(" → ")}

function renderRooms(){
  const a=selection;
  levels=Array.from({length:15},(_,j)=>{
    const i=j+1, joint=together(a,i), passed=complete(a,i);
    const n=side(s=>count(a,s,r=>r.zone>=i));
    const d=side(s=>count(a,s,r=>fallen(r,i)));
    const sameDeaths=side(s=>count(joint,s,r=>fallen(r,i)));
    const time=side(s=>mean(passed,s,"port"+i));
    return {i,n,d,joint:joint.length,passed:passed.length,sameDeaths,time};
  });
  show("rooms",levels.map(({i,n,d,joint,passed,sameDeaths,time})=>row(i+(i%5?"":" · 首领"),
    compare(s=>d[s]+" / "+n[s]),compare(s=>pct(d[s],n[s])),joint,duo(...sameDeaths),passed,compare(s=>fmt(time[s],2)))).join(""));
  renderChart();
  show("starts",levels.slice(0,3).map(({i,n})=>{
    const joint=together(a,i);
    return row("第 "+i+" 关",duo(...n),compare(s=>fmt(n[s]?sum(a,s,"taken_damage"+i)/n[s]:null,2)),
      joint.length, compare(s=>fmt(mean(joint,s,"taken_damage"+i),2)),compare(s=>fmt(mean(joint,s,"hurt"+i),2)),
      compare(s=>joint.length?sum(joint,s,"stalls"+i):"—"));
  }).join(""));
  const third=together(a,3);
  const loss=(p,s)=>[1,2,3].reduce((d,i)=>d+p.v[s]["taken_damage"+i],0);
  const avg=comparePlain(s=>fmt(third.length?third.reduce((d,p)=>d+loss(p,s),0)/third.length:null,2));
  const same=third.filter(p=>Math.abs(loss(p,0)-loss(p,1))<.00001).length;
  write("earlyNote",`两版都进第 3 关的 ${third.length} 对，前三关合计局均实扣 ${avg}，其中 ${same} 对的合计实扣相同。`);
  show("distribution",levels.slice(0,3).map(({i,n})=>{
    const data=side(s=>a.filter(p=>p.v[s].zone>=i).map(p=>p.v[s]["taken_damage"+i]).sort((x,y)=>x-y));
    return row("第 "+i+" 关",duo(...n),compare(s=>fmt(median(data[s]),2)),
      compare(s=>fmt(data[s][Math.ceil(n[s]*.9)-1],2)),compare(s=>data[s].filter(d=>!d).length));
  }).join(""));
  const gaps=side(s=>a.filter(p=>p.v[s].first_kill_time>=0).map(p=>p.v[s].first_kill_time-p.v[s].first_hit_time));
  if(!$("firstChoices").hidden)renderParts(a);
  show("firstInterval","首击到首杀的间隔中位数 "+compare(s=>fmt(median(gaps[s]),3))+" 秒，计入 "+compare(s=>gaps[s].length)+" 局。");
  if(!$("whales").hidden){
    show("whaleRows",levels.slice(0,3).map(({i})=>{
      const joint=together(a,i), key="whale_damage"+i;
      const both=f=>compare(s=>available(joint,s,key)?f(s):"—");
      return row("第 "+i+" 关",joint.length,both(s=>count(joint,s,r=>r[key]>0)),
        both(s=>fmt(mean(joint,s,key),2)),both(s=>pct(sum(joint,s,key),sum(joint,s,"taken_damage"+i))));
    }).join(""));
  }
}
function renderParts(a){
  const starts=[()=>true,r=>r.intro_time>=0,r=>r.build_time>=0];
  const headings=["前 4 只","后 8 只","第二波 15 只"];
  const supported=versions.map((_,s)=>s).filter(s=>has(s,"intro_time"));
  show("firstParts",["intro","rest","wave2"].flatMap((key,i)=>supported.map(s=>{
    const entered=a.filter(p=>starts[i](p.v[s]));
    const timings=i===2?[]:entered.map(p=>p.v[s][i===0?"intro_time":"build_time"]).filter(v=>v>=0);
    const dead=entered.length-(i===2?count(a,s,r=>r.zone>1):timings.length);
    return row(headings[i],esc(versions[s].label),entered.length,dead,
        fmt(mean(entered,s,key+"_hurt"),2),fmt(mean(entered,s,key+"_damage"),2),
        fmt(median(entered.map(p=>p.v[s][key+"_damage"])),2),fmt(median(timings),2));
  })).join(""));
  write("firstRanks",supported.map(s=>{
    const taken=count(a,s,r=>r.build>=0);
    const breakdown=Object.entries(buildIDs).map(([id,title])=>title+" "+count(a,s,r=>r.build===+id)+" 局").join("、");
    const ranks=a.filter(p=>p.v[s].build>=0);
    return `${versions[s].label} 有 ${taken} 局选到流派，${breakdown}。拿到流派后，结局时该流派平均等级 ${fmt(mean(ranks,s,"build_rank"),2)}。`;
  }).join(" "));
  show("firstSources",[1,2].flatMap(i=>supported.map(s=>{
    const d=sum(a,s,"taken_damage"+i);
    const share=k=>has(s,k+"_damage"+i)?pct(sum(a,s,k+"_damage"+i),d):"—";
    return row("第 "+i+" 关",esc(versions[s].label),...["runner","bee","skater","fork","whale"].map(share));
  })).join(""));
}
function renderChart(){
  const k=$("metric").value, seconds=k==="time";
  const vals=levels.map(z=>side(s=>seconds?z.time[s]:k==="reach"?100*z.n[s]/selection.length:
      z.n[s]?100*z.d[s]/z.n[s]:null));
  const ceiling=Math.max(10,Math.ceil(Math.max(...vals.flat().filter(Number.isFinite))/10)*10);
  const value=v=>v==null?"无样本":fmt(v,seconds?2:1)+(seconds?" 秒":"%");
  show("bars",levels.map(({i},j)=>{
    const text=esc("第 "+i+" 关 · "+comparePlain(s=>value(vals[j][s])));
    return `<button class="slot ${i%5?"":"gate"}" type="button" aria-label="${text}" title="${text}" data-room="${i}">
        <span class="sticks" aria-hidden="true">${vals[j].map(v=>`<i style="height:${100*(v||0)/ceiling}%"></i>`).join("")}</span><span>${i}</span></button>`;
  }).join(""));
  write("chartNote",`点击关号查看明细。橙色关号为首领关。纵轴从 0 到 ${ceiling}${seconds?" 秒":"%"}，无样本时不绘柱。`);
  selectRoom(room);
}
function selectRoom(i){
  room=i;
  const z=levels[i-1];
  for(const b of $("bars").children)b.setAttribute("aria-pressed",b.dataset.room===String(i));
  for(const tr of $("rooms").children)tr.classList.toggle("selected",tr.rowIndex===i);
  show("detail",`<strong>第 ${i} 关${i%5?"":" · 首领"}</strong>
    <span>到达 ${duo(...z.n)} 局　阵亡 ${duo(...z.d)} 局　阵亡率 ${compare(s=>pct(z.d[s],z.n[s]))}</span>
    <span>都到达 ${z.joint} 对，其中阵亡 ${duo(...z.sameDeaths)} 局。都过关 ${z.passed} 对，均用时 ${compare(s=>fmt(z.time[s],2))} 秒。</span>`);
  write("viewDeaths","查看第 "+i+" 关阵亡记录 ↓");
  $("outcome").querySelector('[value="dead"]').textContent="第 "+i+" 关任一版阵亡";
  $("outcome").querySelector('[value="passed"]').textContent="第 "+i+" 关都过关";
  if(["dead","passed"].includes($("outcome").value)){page=0;renderCases()}
}

function median(values){
  if(!values.length)return null;
  values.sort((a,b)=>a-b);
  const h=Math.floor(values.length/2);
  return values.length%2?values[h]:(values[h-1]+values[h])/2;
}
function renderExtended(a,metric){
  const con=(key,f)=>compare(s=>available(a,s,key)?f(s):"—");
  if(!$("density").hidden){
    show("densityCards",side(s=>{
      if(!available(a,s,"wave_budget"))return "";
      const budget=sum(a,s,"wave_budget"), made=sum(a,s,"spawned"), gap=budget-made;
      const base=a.reduce((t,p)=>t+cumulative[p.v[s].waves_started],0);
      const reached=Math.max(...a.map(p=>p.v[s].waves_started));
      const matches=count(a,s,r=>r.wave_budget===3*cumulative[r.waves_started]);
      return `<article><b>${esc(versions[s].label)} · 最远开到第 ${reached} / 33 波</b>
        <strong>预算 ${fmt(budget/base,3)} 倍　入场 ${fmt(made/base,3)} 倍</strong>
        <p>原编成 ${fmt(base)} 只　应出 ${fmt(budget)} 只　入场 ${fmt(made)} 只</p>
        <span class="meter capacity" style="--ref:${Math.min(100,100*base/budget)}%" aria-hidden="true"><i style="width:${100*made/budget}%"></i></span>
        <p>实际入场 ${pct(made,budget)}，${count(a,s,r=>r.wave_budget>r.spawned)} 局仍有 ${fmt(gap)} 只未入场。</p>
        <small>逐局核对，${matches} / ${a.length} 局的应出数等于相同波次原编成的 3 倍。</small></article>`;
    }).join(""));
    write("budgetNote",a.length?"黑线是相同波次的原编成数量。以上倍率均以它为基数，未用旧版实际打到的关数换算。":"当前范围没有共同样本，无法计算入场数。");
    const stat=(title,f,d=2)=>metric(title,s=>has(s,"waves_started")?f(s):null,d);
    show("counts",[
      stat("已开始波数",s=>sum(a,s,"waves_started"),0),
      stat("每波应出",s=>sum(a,s,"wave_budget")/sum(a,s,"waves_started")),
      stat("每波实际生成",s=>sum(a,s,"spawned")/sum(a,s,"waves_started")),
      stat("每局实际生成",s=>mean(a,s,"spawned")),
      stat("通关仍有差额的局数",s=>count(a,s,r=>r.won&&r.wave_budget!==r.spawned),0),
      stat("同场峰值的中位数",s=>median(a.map(p=>p.v[s].peak_live)),1),
      stat("最高同场数",s=>Math.max(...a.map(p=>p.v[s].peak_live)),0),
      stat("集体冲锋总次",s=>sum(a,s,"group_charges"),0),
      stat("出现集体冲锋的局数",s=>count(a,s,r=>r.group_charges>0),0)
    ].join(""));
  }
  if(!$("supplies").hidden){
    show("supplyRows",side(s=>{
      const total=k=>sum(a,s,"supply_"+k), title=esc(versions[s].label);
      if(!available(a,s,"supply_drops"))return row(title,...Array(7).fill("—"));
      return row(title,fmt(total("drops")),fmt(total("landed")),fmt(total("taken")),
        pct(total("taken"),total("landed")),fmt(total("heal"),1),fmt(total("shield"),1),count(a,s,r=>!r.supply_taken));
    }).join(""));
    show("supplyNote","未领取的局包括完全没有投放的局。未投放 "+
        con("supply_drops",s=>count(a,s,r=>!r.supply_drops))+" 局。领取但生命和护盾都没有增加的整局共有 "+
        con("supply_taken",s=>count(a,s,r=>r.supply_taken>0&&!r.supply_heal&&!r.supply_shield))+" 局。");
  }
  if(!$("levelsSummary").hidden){
    show("levelRows",Object.entries(caps).map(([k,limit])=>{
      const key=k+"_count", both=f=>con(key,f);
      return row(paths[k],limit,both(s=>count(a,s,r=>r[key]>0)),both(s=>fmt(mean(a,s,key),2)),
        both(s=>count(a,s,r=>r[key]===limit)),both(s=>has(s,k+"_hits")?count(a,s,r=>r[key]>0&&r[k+"_hits"]>0):"—"));
    }).join(""));
    show("deployNote","整局累计部署炮台 "+con("deployments",s=>fmt(sum(a,s,"deployments")))+" 次。");
  }
}
function renderPressure(){
  const scope=$("scope").value;
  const a=selection.filter(scope==="both"?sameWin:scope==="same"?sameEnd:()=>true);
  const minutes=side(s=>sum(a,s,"seconds")/60);
  const rate=(v,s)=>minutes[s]?v/minutes[s]:null;
  const attacks=side(s=>versions[s].sources.reduce((n,k)=>n+sum(a,s,k+"_attacks"),0));
  const time=(s,k)=>median(a.map(p=>p.v[s][k]).filter(t=>t>=0));
  const metric=(name,f,d=2)=>{
    const [x,y]=side(s=>a.length?f(s):null);
    const delta=Number.isFinite(x)&&Number.isFinite(y)?y-x:null;
    return row(name,fmt(x,d),fmt(y,d),(delta!=null&&delta>=.5*10**-d?"+":"")+fmt(delta,d));
  };
  renderExtended(a,metric);
  write("cohort",a.length?`共 ${a.length} 对 · 累计战斗 ${comparePlain(s=>fmt(minutes[s],1))} 分钟。这里只统计整局，选择某一关不会改变本区。`:
        "当前条件没有配对记录。可改选全部配对。");
  show("pace",[
    metric("敌人出手 / 分",s=>rate(attacks[s],s)),
    metric("敌人命中 / 分",s=>rate(sum(a,s,"taken"),s)),
    metric("角色实扣 / 分",s=>rate(sum(a,s,"damage_taken"),s)),
    metric("角色开火 / 分",s=>rate(["falcon","gemini","tide"].reduce((n,k)=>n+sum(a,s,k),0),s)),
    metric("击败敌人 / 分",s=>rate(sum(a,s,"kills"),s)),
    metric("每局击败敌人",s=>mean(a,s,"kills")),
    metric("首次命中 · 秒",s=>time(s,"first_hit_time"),3),
    metric("首次击败 · 秒",s=>time(s,"first_kill_time"),3),
    metric("屏障挡下次数",s=>sum(a,s,"blocked_hits"),0),
    metric("追击卡位次数",s=>sum(a,s,"stalls"),0)
  ].join(""));
  const unavailable="—";
  show("enemies",sources.map(k=>{
    const entry=f=>compare(s=>a.length&&versions[s].sources.includes(k)?f(s):unavailable);
    const damage=s=>sum(a,s,k+"_attack_damage");
    const fired=s=>sum(a,s,k+"_attacks");
    const hits=s=>sum(a,s,k+"_attack_hits");
    return row(label(k),entry(s=>fmt(fired(s))),entry(s=>fmt(hits(s))),
        entry(s=>pct(hits(s),fired(s))),entry(s=>fmt(damage(s),1)),
        entry(s=>pct(damage(s),sum(a,s,"damage_taken"))),entry(s=>fmt(rate(damage(s),s),2)));
  }).join(""));
  show("effects",effects.map(k=>{
    const hits=k+"_hits",damage=k+"_damage";
    const entry=f=>compare(s=>a.length&&has(s,damage)?f(s):unavailable);
    return row(label(k),entry(s=>count(a,s,r=>r[has(s,hits)?hits:damage]>0)+" / "+a.length),
      entry(s=>has(s,hits)?fmt(sum(a,s,hits)):unavailable),
      entry(s=>fmt(sum(a,s,damage),1)),entry(s=>pct(sum(a,s,damage),sum(a,s,"damage"))),
      entry(s=>fmt(rate(sum(a,s,damage),s),2)));
  }).join(""));
  write("extension",effects.includes("storm")? "持久风暴只列延长时间内造成伤害的局数和伤害。原表的 storms 统计延长次数，不能当作命中次数。":"");
  const extraKeys=fields.filter(k=>!extended.includes(k)&&!sources.some(p=>[p+"_attacks",p+"_attack_hits",p+"_attack_damage"].includes(k))
      && !effects.some(p=>[p+"_hits",p+"_damage"].includes(k))
      && (has(0,k)!==has(1,k) || /spawn|peak|elite|density|concurrent|crowd|wave_size|alive|turret|swarm/.test(k))
      && !/(^|_)(id|seed|code|strategy|card|name|variant)($|_)/.test(k)
      && versions.every((_,s)=>!has(s,k)||all.every(p=>Number.isFinite(p.v[s][k])&&p.v[s][k]>=0)));
  $("extra").hidden=!extraKeys.length;
  show("extras",extraKeys.map(k=>metric(label(k),s=>has(s,k)?mean(a,s,k):null)).join(""));
}

function renderCases(){
  const filters={
    all:()=>true,up:p=>flipped(p,1),down:p=>flipped(p,0),both:sameWin,same:sameEnd,
    farther:p=>cleared(p.v[1])>cleared(p.v[0]),earlier:p=>cleared(p.v[1])<cleared(p.v[0]),
    waiting:p=>p.v[1].wave_budget>p.v[1].spawned,
    dead:p=>p.v.some(r=>fallen(r,room)),passed:p=>p.v.every(r=>cleared(r)>=room)
  };
  const field=$("column").value, seed=$("seed").value.trim();
  const rows=selection.filter(filters[$("outcome").value]).filter(p=>String(p.seed).startsWith(seed));
  const size=8, pages=Math.ceil(rows.length/size);
  page=Math.max(0,Math.min(page,pages-1));
  write("field",field);
  show("records",rows.slice(page*size,(page+1)*size).map(p=>row(p.seed,weapons[p.tool]+" · "+openings[p.first],
      compare(s=>ending(p.v[s])),compare(s=>fmt(p.v[s].damage_taken,1)),
      compare(s=>esc(p.v[s][field]??"—")),duo(...p.lines))).join(""));
  $("back").disabled=!page;
  $("more").disabled=page+1>=pages;
  write("position",pages?`${rows.length} 对 · 第 ${page+1} / ${pages} 页`:"没有匹配记录");
}

function renderBuilds(){
  const v=versions[+$("buildVersion").value], experiment=v.builds;
  $("buildPolicy").hidden=!experiment.fields.includes("build_time");
  const match=(id,value)=>$(id).value===""||+$(id).value===value;
  const runs=experiment.rows.filter(r=>match("buildWeapon",r.weapon)&&match("buildOpening",r.opening));
  const samples=Object.fromEntries(experiment.routes.map(k=>[k,runs.filter(r=>r.route===k)]));
  const key=r=>r.seed+"_"+r.weapon;
  const controls=new Map(samples.baseline.map(r=>[key(r),r]));
  const chosen=$("buildType").value, cap=caps[chosen];
  const shortLabel=(policy)=>plans[policy]+"<small>"+esc(policy)+"</small>";
  const seeds=Array.from(new Set(runs.map(r=>r.seed)));
  write("buildNote",`${v.label} · ${seeds.length} 个局号，每条路线 ${controls.size} 局。下表按结局时的${paths[chosen]}等级统计，上限 ${cap} 级。`);
  const ranks=Array.from({length:cap+1},(_,i)=>i);
  const high=Math.max(...runs.map(r=>r.levels[chosen]));
  const got=runs.filter(r=>r.levels[chosen]>0).length;
  write("buildLimit",`${paths[chosen]}在四条路线共 ${runs.length} 条记录中有 ${got} 条获得，最高 ${high} 级。`+
        (high<cap?`${high+1} 级及以上没有战斗样本，不能据此判断高等级表现。`:""));
  show("rankHead","<tr><th>选牌策略</th>"+ranks.map(i=>"<th>"+i+" 级</th>").join("")+
      "<th>局均等级</th><th>满级占比</th></tr>");
  show("rankRows",experiment.routes.map(policy=>{
    const group=samples[policy], n=group.length;
    const counts=ranks.map(i=>group.filter(r=>r.levels[chosen]===i).length);
    return row(shortLabel(policy),...counts.map(c=>c+meter(c,n)),
        fmt(group.reduce((t,r)=>t+r.levels[chosen],0)/n,2),pct(counts[cap],n));
  }).join(""));
  show("routeRows",experiment.routes.filter(k=>k!=="baseline").map(policy=>{
    const group=samples[policy], taken=group.filter(r=>r.picked>0);
    const total=k=>group.reduce((t,r)=>t+r[k],0);
    const change=won=>group.filter(r=>r.won===won && controls.get(key(r)).won!==won).length;
    return row(shortLabel(policy),group.filter(r=>r.offered>0).length+" / "+taken.length,
      fmt(median(taken.map(r=>r.picked)),1),group.filter(r=>r.hits>0).length,pct(total("loss"),total("damage")),
      duo(samples.baseline.filter(r=>r.won).length,total("won")),change(1),change(0));
  }).join(""));
  const current=+$("buildSeed").value;
  $("buildSeed").replaceChildren(...seeds.map(id=>new Option(id,id)));
  if(seeds.includes(current))$("buildSeed").value=current;
  const example=()=>show("buildExample",experiment.routes.flatMap(policy=>samples[policy]
    .filter(r=>r.seed===+$("buildSeed").value).map(r=>row(plans[policy],weapons[r.weapon],
      openings[r.opening],ending(r),r.levels.drone,r.levels.arc,r.levels.turret,r.line))).join(""));
  $("buildSeed").onchange=example;
  example();
}
function initExperiments(){
  const trials=[];
  for(const v of versions){
    for(const [key,file,title] of [["supply","SupplyPairs","补给"],["movement","MovementPairs","走位"]]){
      if(!v[key])continue;
      $("experiment").add(new Option(v.label+" · "+title,trials.length));
      trials.push({version:v.label,walking:key==="movement",data:v[key],file});
      $("files").insertAdjacentHTML("beforeend",`<p><b>Saved/PixelShift/${esc(v.label)}/${file}.csv</b><br>SHA-256 <code>${v[key].hash}</code></p>`);
    }
    if(v.triple)$("files").insertAdjacentHTML("beforeend",`<p><b>Saved/PixelShift/${esc(v.label)}/Tests.json</b> · 波次规则测试记录<br>SHA-256 <code>${v.triple.hash}</code></p>`);
  }
  $("experiments").hidden=!trials.length;
  if(!trials.length)return;
  if(!trials.some(t=>t.walking)){
    write("experimentTitle","打开补给后，同一局走到哪里？");
    document.querySelector('a[href="#experiments"]').textContent="同局补给对照";
  }
  $("experiment").value=trials.findLastIndex(t=>t.version===next&&!t.walking);
  if($("experiment").selectedIndex<0)$("experiment").selectedIndex=trials.length-1;
  const redraw=()=>renderTrial(trials[+$("experiment").value]);
  for(const id of ["experiment","experimentWeapon","experimentOpening","experimentAction","experimentRooms"])
    $(id).onchange=redraw;
  redraw();
}
function renderTrial({version,walking,data,file}){
  $("movementDetails").hidden=$("experimentActionLabel").hidden=!walking;
  const match=(id,v)=>$(id).value===""||+$(id).value===v;
  const groups=(walking?data.groups:data.pairs).filter(g=>match("experimentWeapon",g.tool)&&match("experimentOpening",g.first));
  const strategies=walking?["常规","主动避险","主动取补给","两者都做"]:["关闭补给","自然投放"];
  const span=walking?[[0,1],[0,2],[0,3],[1,3],[2,3]][+$("experimentAction").value-1]:[0,1];
  const labels=span.map(s=>strategies[s]);
  const a=groups.map(g=>({...g,v:span.map(s=>g.v[s])}));
  const n=a.length, distance=p=>cleared(p.v[1])-cleared(p.v[0]);
  const plus=a.filter(p=>distance(p)>0).length,minus=a.filter(p=>distance(p)<0).length;
  const {old,now,up,down}=summary(a);
  show("experimentNote",`${esc(version)} · ${file}.csv　${n} 对　${duo(...labels)}`);
  show("experimentFacts",stat("通过关数增加",plus+" 对","通过关数减少 "+minus+" 对")+
    stat("通过关数相同",(n-plus-minus)+" 对","含同关阵亡与都通关")+
    stat("通关局数",old+" → "+now,"败转胜 "+up+"，胜转败 "+down)+
    stat("到达第 3 关",comparePlain(s=>count(a,s,r=>r.zone>=3)),"两组均到达 "+together(a,3).length+" 对"));
  const none=count(a,1,r=>!r.supply_drops);
  const unseen=count(a,1,r=>r.supply_drops>0&&!r.supply_taken);
  const outcomes=(!old&&!now)?"两组均未通关。":"";
  write("experimentFoot",outcomes+(walking?
    "对比的是脚本策略，走位和战斗进程都可能随之改变。":
    `自然投放条件中，${none} 局没有投放，${unseen} 局有投放但未领取，${n-none-unseen} 局实际领取。未投放的局与关闭补给的同局在到达关、用时、剩余生命和总输出上均一致。`)+
    "全程实扣包含额外存活时间内受到的伤害，不能把实扣差直接解释为恢复量。");
  show("experimentRows",side(s=>row(labels[s],wins(a,s)+" / "+n,fmt(mean(a,s,"seconds"),2),fmt(mean(a,s,"damage_taken"),2),
      count(a,s,r=>r.supply_taken>0),sum(a,s,"supply_taken"),fmt(sum(a,s,"supply_heal"),1),fmt(sum(a,s,"supply_shield"),1))).join(""));
  if(walking)show("actionRows",strategies.map((name,s)=>row(name,wins(groups,s)+" / "+n,
    count(groups,s,r=>r.zone>=3),...["dodge_moves","pickup_moves","pickup_shots","stalls"].map(k=>fmt(sum(groups,s,k))))).join(""));
  const last=$("experimentRooms").value==="all"?15:Math.max(...a.flatMap(p=>p.v.map(r=>r.zone)));
  show("pairedLevels",Array.from({length:last},(_,j)=>{
    const i=j+1, togetherHere=together(a,i), arrivals=side(s=>count(a,s,r=>r.zone>=i));
    const failures=side(s=>count(a,s,r=>fallen(r,i)));
    return row("第 "+i+" 关",compare(s=>failures[s]+" / "+arrivals[s]),compare(s=>pct(failures[s],arrivals[s])),
      togetherHere.length,togetherHere.length?compare(s=>count(togetherHere,s,r=>fallen(r,i))):"—",
      i<=3&&togetherHere.length?compare(s=>fmt(mean(togetherHere,s,"taken_damage"+i),2)):"—");
  }).join(""));
  const examples=()=>{
    const filter={all:()=>true,plus:p=>distance(p)>0,minus:p=>distance(p)<0,equal:p=>!distance(p),
      empty:p=>!p.v[1].supply_drops,claimed:p=>p.v[1].supply_taken>0}[$("experimentResult").value];
    const cases=a.filter(filter);
    const select=$("experimentSeed"), before=select.value;
    const key=p=>p.seed+"-"+p.tool;
    select.replaceChildren(...cases.map(p=>new Option(p.seed+" · "+weapons[p.tool]+" · "+openings[p.first],key(p))));
    select.disabled=!cases.length;
    if(cases.some(p=>key(p)===before))select.value=before;
    const display=()=>{
      const p=cases[select.selectedIndex];
      show("experimentCases",p?side(s=>{
        const r=p.v[s];
        return row(labels[s]+"<small>"+esc(walking?data.policies[span[s]]:["no_supply","natural"][s])+"</small>",
          ending(r),fmt(r.seconds,3),fmt(r.damage_taken,2),[r.supply_drops,r.supply_landed,r.supply_taken].join(" / "),
          fmt(r.supply_heal,1),fmt(r.supply_shield,1),r.line);
      }).join(""):"");
      write("experimentCaseNote",cases.length?`共 ${cases.length} 对。行号含表头，见 ${version}/${file}.csv。`:"当前条件没有匹配记录。");
    };
    select.onchange=display;
    display();
  };
  $("experimentResult").onchange=examples;
  examples();
}
function initExtensions(){
  $("outcome").querySelector('[value="waiting"]').hidden=!has(1,"wave_budget");
  for(const [section,key] of Object.entries({density:"waves_started",whales:"whale_damage1",firstChoices:"intro_time",
      supplies:"supply_drops",levelsSummary:"drone_count",plannedNote:"planned_opening"})){
    $(section).hidden=!fields.includes(key);
  }
  $("paceTitle").hidden=$("density").hidden&&$("supplies").hidden;
  if(!$("density").hidden){
    let phases=0;
    show("originalRows",original.map((group,i)=>{
      phases+=group.length;
      return row("第 "+(i+1)+" 关",group.join(" + "),phases,cumulative[phases],cumulative[phases]*3);
    }).join(""));
    write("budgetTest",versions.filter(v=>v.fields.includes("wave_budget")).map(v=>{
      const state=v.triple?.state;
      return v.label+" 的 PixelShift.Pressure.TripleWaveBudgets "+
        (state==="Success"?"测试通过，核对全部 33 个阶段的应出数量。":state?"记录为 "+state+"。":"未提供测试记录。");
    }).join(" ")+"规则测试与模拟局实际入场分开统计。");
  }
  initExperiments();
  const cohorts=versions.filter(v=>v.builds);
  $("builds").hidden=$("buildAudit").hidden=!cohorts.length;
  for(const anchor of document.querySelectorAll("[data-section]"))anchor.hidden=$(anchor.dataset.section).hidden;
  if(!cohorts.length)return;
  write("buildAudit",cohorts.map(v=>v.label).join("、")+" 的独立成长表分别核对 576 行。按局号和武器核对每组四条策略、计划开局、目标编号、等级、选牌记录和结局。");
  versions.forEach((v,s)=>{
    if(!v.builds)return;
    $("buildVersion").add(new Option(v.label,s));
    $("buildVersion").value=s;
    $("files").insertAdjacentHTML("beforeend",`<p><b>Saved/PixelShift/${esc(v.label)}/BuildRoutes.csv</b> · ${v.builds.rows.length} 条记录<br>SHA-256 <code>${v.builds.hash}</code></p>`);
  });
  for(const id of ["buildVersion","buildWeapon","buildOpening","buildType"])$(id).onchange=renderBuilds;
  renderBuilds();
}
function report(){
  const match=(id,value)=>$(id).value===""||+$(id).value===value;
  selection=all.filter(p=>match("route",p.special)&&match("weapon",p.tool)&&match("opening",p.first));
  page=0;
  renderWins();renderRooms();renderPressure();renderCases();
}
write("rounds","05　/　规则模拟　·　"+prior+" → "+next);
for(const e of document.querySelectorAll("[data-version]"))e.textContent=versions[+e.dataset.version].label;
const equal=versions[0].hash===versions[1].hash;
write("receipt",`每版核对 ${versions[0].count} 条原始记录，排除 ${versions[0].count-all.length} 条转火记录，剩余 ${all.length} 对。常规与专属各 ${all.length/2} 对。${equal?"两个原始文件逐字节一致。":"两版原始文件的 SHA-256 不同。"}`);
show("files",versions.map((v,s)=>{
  const extra=v.fields.filter(k=>!versions[1-s].fields.includes(k));
  return `<p><b>Saved/PixelShift/${esc(v.label)}/Lineup.csv</b> · ${v.fields.length} 列 · ${v.sources.length} 类来源<br>
    SHA-256 <code>${v.hash}</code></p>`+(extra.length?`<p>仅这一版记录的字段</p><div class="fields">${extra.map(k=>"<code>"+esc(k)+"</code>").join("")}</div>`:"");
}).join(""));
for(const k of fields)$("column").add(new Option(k,k));
initExtensions();
$("column").value="taken_damage3";
for(const id of ["route","weapon","opening"])$(id).onchange=report;
$("scope").onchange=renderPressure;
$("metric").onchange=renderChart;
$("bars").onclick=e=>{const b=e.target.closest("button");if(b)selectRoom(+b.dataset.room)};
$("viewDeaths").onclick=()=>{$("outcome").value="dead";$("seed").value="";$("column").value="port"+room;page=0;renderCases()};
$("seed").oninput=$("outcome").onchange=()=>{page=0;renderCases()};
$("column").onchange=renderCases;
$("back").onclick=()=>{page--;renderCases()};
$("more").onclick=()=>{page++;renderCases()};
$("reset").onclick=()=>{
  for(const id of ["route","weapon","opening","scope","outcome","metric"])$(id).selectedIndex=0;
  $("seed").value="";$("column").value="taken_damage3";room=3;report();
};
report();
"""


def build_html(data: dict, out: Path) -> str:
    def link(match):
        target = SITE / match[1]
        require(target.is_file(), f"手册缺少页面 {target}")
        path = Path(os.path.relpath(target, out.parent)).as_posix()
        return escape(quote(path, safe="/."), quote=True)

    html = re.sub(r"@@([\w./-]+\.(?:html|css))@@", link, PAGE)
    # Embedded JSON must stay a text node even for future string-valued fields.
    payload = json.dumps(data, ensure_ascii=False, separators=(",", ":"), allow_nan=False)
    return html.replace("@@js@@", SCRIPT).replace("@@data@@", payload.replace("<", r"\u003c"))


def main():
    parser = argparse.ArgumentParser(description="按相同局号、策略、开局和专属路线核对两版 Lineup.csv。")
    parser.add_argument("--base", required=True, help="Saved/PixelShift 下的基准目录名")
    parser.add_argument("--round", required=True, help="Saved/PixelShift 下的复测目录名")
    parser.add_argument("--out", type=Path, required=True, help="生成的 HTML 路径")
    args = parser.parse_args()
    try:
        out = args.out.resolve()
        require(out.suffix.lower() == ".html", "输出路径必须以 .html 结尾")
        runs = []
        for name in (args.base, args.round):
            require(re.fullmatch(r"[\w.-]+", name) and name not in (".", ".."), "请使用归档目录名")
            archive = read_archive(name, (SAVED / name / "Lineup.csv").read_bytes())
            build_file = SAVED / name / "BuildRoutes.csv"
            if build_file.is_file():
                archive.builds = read_builds(name, build_file.read_bytes())
                print(f"{name}/BuildRoutes.csv: {len(archive.builds['rows'])} rows, "
                      f"SHA-256 {archive.builds['hash']}")
            supplies = SAVED / name / "SupplyPairs.csv"
            if supplies.is_file():
                archive.supply = read_supplies(name, supplies.read_bytes())
                print(f"{name}/SupplyPairs.csv: {len(archive.supply['pairs'])} pairs, "
                      f"SHA-256 {archive.supply['hash']}")
            tests = SAVED / name / "Tests.json"
            if tests.is_file():
                archive.triple_test = read_triple_test(tests.read_bytes())
            movement = SAVED / name / "MovementPairs.csv"
            if movement.is_file():
                archive.movement = read_movement(name, movement.read_bytes())
                print(f"{name}/MovementPairs.csv: {len(archive.movement['groups'])} groups, "
                      f"SHA-256 {archive.movement['hash']}")
            runs.append(archive)
            print(f"{name}: {len(archive.rows)} rows, {len(archive.sources)} sources, SHA-256 {archive.sha256}")
        data = dataset(*runs)
        html = build_html(data, out)
        for route, title in enumerate(("常规", "专属")):
            selected = [p for p in data["pairs"] if p[3] == route]
            wins = [a.fields.index("won") + 1 for a in runs]
            flags = [(p[4][wins[0]], p[5][wins[1]]) for p in selected]
            old, new = map(sum, zip(*flags))
            print(f"{title} {len(selected)} 对，通关 {old} → {new}，"
                  f"败转胜 {flags.count((0, 1))}，胜转败 {flags.count((1, 0))}")
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(html, encoding="utf-8", newline="\n")
        print(out)
    except (OSError, csv.Error, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
