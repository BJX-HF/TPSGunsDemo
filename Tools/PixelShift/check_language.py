"""Check Chinese UI strings and the current handbook without starting Unreal.

These checks cover wording, card order, and text lengths. They cannot evaluate
the rendered layout, combat feedback, or audio.
"""
import argparse
import json
from html import unescape
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "Source/LyraGame/PixelShift"
DOCS = ROOT / "Docs/PixelShift"
UI_FILES = ("ShiftHUD.cpp", "ShiftRules.cpp", "ShiftSignals.cpp", "PixelRun.cpp", "ShiftShelf.cpp")
# Keep the numeric EPerk order shared by the game, handbook, and trial reports.
DECK = (
    ("Close", "近距增伤"), ("Fast", "快速连射"), ("Foam", "过关护盾"),
    ("Night", "生命提升"), ("Cover", "伤害减免"),
    ("SplitShot", "分叉弹"), ("HeavyShot", "大号弹"), ("SeekingShot", "追踪弹"),
    ("Pierce", "贯穿弹"), ("Bounce", "弹跳弹"),
    ("Arc", "连锁闪电"), ("DeathBurst", "击杀爆炸"), ("Barrier", "屏障"),
    ("Power", "火力提升"), ("Precision", "弱点增伤"), ("Repair", "过关修补"),
    ("Orbit", "旋转护刃"), ("Trail", "火焰脚印"), ("Thunder", "弱点落雷"), ("Drone", "支援机"),
    ("Turret", "自动炮台"), ("Leech", "吸血"), ("Frenzy", "狂暴"),
    ("Magazine", "弹匣扩容"), ("Haste", "攻速提升"), ("Thorns", "尖刺护盾"),
    ("ShieldOrb", "护盾球"), ("Frost", "霜冻弹"),
    ("SummonPower", "召唤火力"), ("SummonHaste", "召唤攻速"), ("SummonBounce", "召唤跳弹"),
)
COMBOS = {(5, 6), (5, 7), (6, 7), (6, 8), (6, 9), (8, 9), (6, 16), (6, 17), (6, 18), (1, 19), (1, 20), (10, 18)}
COMBOS.update((shot, route) for shot in (5, 6, 7) for route in (19, 10, 20))
HAN = re.compile(r"[\u3400-\u9fff]")
LITERALS = re.compile(r'TEXT\s*\(\s*"((?:\\.|[^"\\])*)"\s*\)')
CARD = re.compile(r"\{\s*" + r"\s*,\s*".join([LITERALS.pattern] * 3) + r"\s*\}")
TIP = re.compile(r"\{\s*EPerk::(\w+)\s*,\s*EPerk::(\w+)\s*,\s*" + LITERALS.pattern + r"\s*\}")
INVALID = re.compile(r"戳|标记|引爆|叠层|右键瞄准|切换武器|快速换弹|\ufffd")


def audit():
    errors = []
    copy = []
    for filename in UI_FILES:
        for lineno, line in enumerate((SRC / filename).read_text("utf-8-sig").splitlines(), 1):
            for string in LITERALS.findall(line):
                if INVALID.search(string):
                    errors.append(f"{filename}:{lineno} {string}")
                if HAN.search(string):
                    copy.append(string)
    for word in ("腰射", "换弹", "自动换弹", "强化", "敌人", "辅助瞄准", "自动射击",
                 "护盾", "生命", "自动炮台", "水龙卷", "减速", "继续无尽", "弱点", "红蜂"):
        if not any(word in string for string in copy):
            errors.append("Missing UI term: " + word)
    # The normal challenge pays 300. The third room alone can award an extra 200.
    challenges = [s.replace(" ", "") for s in copy if "红蜂" in s and "过关" in s]
    if not any("+300分" in s and "200分" not in s for s in challenges):
        errors.append("Check the normal red bee offer (+300)")
    if not any("+300分" in s and "200分" in s and "先击败红蜂" in s for s in challenges):
        errors.append("Check the room 3 red bee offer (+300 and +200 for first kill)")

    rules = (SRC / "ShiftRules.cpp").read_text("utf-8-sig")
    header = (SRC / "ShiftRules.h").read_text("utf-8-sig")
    keys, titles = zip(*DECK)
    enum = re.search(r"enum\s+class\s+EPerk\b[^{]*\{([^}]*)\}", header)
    if not enum or re.findall(r"\w+", re.sub(r"//[^\n]*", "", enum[1])) != list(keys):
        errors.append(f"EPerk order does not match the {len(DECK)}-card deck")
    deck = re.search(r"FCard\s+Deck\s*\[\s*\]\s*=\s*\{(.*?)\}\s*;", rules, re.S)
    cards = CARD.findall(deck[1]) if deck else []
    if tuple(title for title, *_ in cards) != titles:
        errors.append(f"Check the titles and order of the {len(DECK)} common cards")
    for title, rule, effect in cards:
        if not rule or not effect or len(title) > 5 or max(len(rule), len(effect)) > 17:
            errors.append(f"Card needs layout review: {title}, {rule}, {effect}")
    tips = TIP.findall(rules)
    matches = set()
    for a, b, hint in tips:
        if a in keys and b in keys:
            matches.add(tuple(sorted((keys.index(a), keys.index(b)))))
        if not hint or len(hint) > 14:
            errors.append(f"Check hint length: {a}, {b}, {hint}")
    if matches != COMBOS or len(tips) != len(COMBOS):
        errors.append(f"Check the {len(COMBOS)} combination hints, including pierce and bounce")
    print(f"UI: {len(copy)} Chinese literals in {len(UI_FILES)} files. "
          f"{len(cards)} cards, {len(tips)} combination hints.")
    return cards, errors


def visible_text(html):
    body = re.sub(r"<!--.*?-->|<(script|style)\b[^>]*>.*?</\1>", "", html, flags=re.S | re.I)
    return " ".join(unescape(re.sub(r"<[^>]*>", "", body)).split())


def check_damage_examples(errors):
    """Compare the handbook examples and timeline inputs with the running rules."""
    rules = (SRC / "ShiftRules.cpp").read_text("utf-8-sig")
    header = (SRC / "ShiftRules.h").read_text("utf-8-sig")
    machines = re.search(r"FMachine\s+Data\s*\[\s*\]\s*=\s*\{(.*?)\}\s*;", rules, re.S)
    number = r"(?:\d+(?:\.\d*)?|\.\d+)"
    base = [float(x) for x in re.findall(r",\s*(" + number + r")f?\s*\}", machines[1])] if machines else []
    pierce = re.search(r"\bPierceScale\s*=\s*(" + number + r")f?\s*;", header)
    bounce = re.search(r"\bBounceScale\s*=\s*(" + number + r")f?\s*;", header)
    tick = re.search(r"\bVortexTickScale\s*=\s*(" + number + r")f?\s*;", header)
    seeking = re.search(r"\bSeekingScale\s*=\s*(" + number + r")f?\s*;", header)
    if len(base) != 3 or not pierce or not bounce or not tick or not seeking:
        errors.append("Cannot read weapon damage, pierce, bounce, seeking or vortex tick values from ShiftRules")
        return
    ratio, repeat = float(bounce[1]), float(tick[1])
    hits = [f"{value:g}点" for value in base]
    percent = f"{ratio * 100:g}%"
    rebound = f"{base[1] * ratio:g}点"
    pulse = f"{base[2] * repeat:g}点"
    guided = f"{base[2] * float(seeking[1]):g}点"
    through = f"{float(pierce[1]) * 100:g}%"
    for name, required in {
            "03-design/kit.html": [*hits, percent, through, rebound, pulse, guided],
            "03-design/balance.html": [*hits, percent, pulse],
            "03-design/perks.html": [percent, through, rebound, guided],
            "05-qa/play.html": [*hits[1:], percent, pulse]}.items():
        page = visible_text((DOCS / name).read_text("utf-8-sig")).replace(" ", "")
        for expected in required:
            if not re.search(r"(?<![\d.])" + re.escape(expected), page):
                errors.append(f"{name}: check the damage example for {expected}")

    timeline = (DOCS / "03-design/reload.html").read_text("utf-8-sig")
    values = re.search(r"\bbaseDamage\s*=\s*\[([^\]]+)\]", timeline)
    if not values or [float(x) for x in re.findall(number, values[1])] != base:
        errors.append(f"reload.html: expected baseDamage = {base}")
    for key, expected in (("bounceScale", ratio), ("tickScale", repeat), ("seekingScale", float(seeking[1]))):
        value = re.search(rf"\b{key}\s*=\s*({number})\s*[,;]", timeline)
        if not value or float(value[1]) != expected:
            errors.append(f"reload.html: expected {key} = {expected}")


def check_buff_table(html, header, rules, errors):
    """Match the reader-facing table, not the archived draft simulator, to the C++ deck."""
    pools = {}
    for key, title in (("Effects", "效果"), ("Offense", "火力"), ("Defense", "生存")):
        match = re.search(rf"\b{key}\s*\[\s*\]\s*=\s*\{{([^}}]+)\}}", rules)
        for perk in re.findall(r"EPerk::(\w+)", match[1] if match else ""):
            if perk in pools:
                errors.append(f"ShiftRules: duplicate pool for {perk}")
            pools[perk] = title
    limits = re.search(r"constexpr int32 RankLimit\([^)]*\).*?switch[^{]+\{(.*?)default:", header, re.S)
    cases = re.findall(r"((?:\s*case EPerk::\w+:)+)\s*return (\w+);", limits[1]) if limits else []
    caps = {}
    for group, key in cases:
        value = re.search(rf"\b{key}\s*=\s*(\d+)", header)
        if not value and key != "MAX_int32":
            errors.append(f"ShiftRules: unknown cap {key}")
            continue
        for perk in re.findall(r"EPerk::(\w+)", group):
            caps[perk] = int(value[1]) if value else 0
    if set(pools) != {key for key, _ in DECK} or len(caps) != 25:
        errors.append("ShiftRules: check card groups and 25 upgradeable cards")
    def rows(key):
        t = re.search(fr'<table id="{key}">.*?<tbody>(.*?)</tbody>', html, re.S)
        return re.findall(r'<tr([^>]*)>(.*?)</tr>', t[1], re.S) if t else []

    def cells(body):
        return [visible_text(v) for v in re.findall(r"<t[hd]\b[^>]*>(.*?)</t[hd]>", body, re.S)]

    table = rows("buffTable")
    if len(table) != len(DECK):
        errors.append(f"perks.html: expected {len(DECK)} rows in buffTable")
    for i, ((attributes, body), (key, name)) in enumerate(zip(table, DECK)):
        fields = dict(re.findall(r'data-([\w-]+)="([^"]+)"', attributes))
        level = caps.get(key, 1)
        title = "不限" if level == 0 else "单次" if level == 1 else f"{level} 级"
        gain = "无" if level == 1 else "+1 / +2 / +3"
        summon = key in ("Drone", "Turret", "SummonPower", "SummonHaste", "SummonBounce")
        group_name = pools.get(key, "") + (" · 召唤" if summon else "")
        cols = cells(body)
        if (fields != {"id": str(i), "pool": pools.get(key), "cap": str(level)}
                or cols[:4] != [name, group_name, title, gain] or len(cols) != 5
                or not cols[4] or f'href="#card-{i}"' not in body):
            errors.append(f"perks.html: check #{i} {name} pool, level cap, quality, effect and link")
    if [cells(body) for _, body in rows("qualityOdds")] != [
            ["青铜", "60%", "+1"], ["白银", "30%", "+2"], ["黄金", "10%", "+3"]]:
        errors.append("perks.html: check the bronze, silver and gold odds")
    if [cells(body)[1:] for _, body in rows("draftWeights")] != [
            ["4", "16"], ["1", "单次"], ["8", "32"]]:
        errors.append("perks.html: check base and summon draft weights")
    live = re.sub(r"\s+", "", rules)
    for term in ("Weight=Has(Perk)?16:Perk==EPerk::SeekingShot?1:4;", "return2*Weight;",
                 "returnbUpgrade?0:Weight;", "Has(EPerk::Drone)||Has(EPerk::Turret)",
                 "if(!Stackable(Offer[Slot]))", "Quality.RandRange(1,10)",
                 "Roll<=6?1:Roll<=9?2:3", "FMath::Clamp(RemainingRanks,0,3)"):
        if term not in live:
            errors.append(f"ShiftRules: check live draft weights, quality and capped gain for {term}")
    return caps


def check_draft(html, errors):
    """Check current cards and draft rules separately from the preserved practice page."""
    rules = (SRC / "ShiftRules.cpp").read_text("utf-8-sig")
    ids = {key: i for i, (key, _) in enumerate(DECK)}
    pools = {}
    for key in ("Projectile", "StarterBuilds", "OpeningEffects", "Effects", "Offense", "Defense"):
        match = re.search(rf"\b{key}\s*\[\s*\]\s*=\s*\{{([^}}]+)\}}", rules)
        pools[key] = [ids.get(perk) for perk in re.findall(r"EPerk::(\w+)", match[1])] if match else []
    compact = re.sub(r"\s+", "", html)
    for prefix, expected in (("constprojectiles=", pools["Projectile"]),
                             ("conststarterBuilds=", pools["StarterBuilds"]),
                             ("constopeningEffects=", pools["OpeningEffects"]),
                             ("constgroups=", [[i for i in pools[key] if i is not None and i < 28]
                                               for key in ("Effects", "Offense", "Defense")])):
        if prefix + json.dumps(expected, separators=(",", ":")) + ";" not in compact:
            errors.append(f"perks.html: check draft pool {prefix} against ShiftRules")
    if (pools["Projectile"] != [5, 6, 7, 8, 9] or pools["StarterBuilds"] != [19, 10, 20] or
            any(i in pools["OpeningEffects"] for i in range(16, len(DECK)))):
        errors.append("Check first-wave projectiles and first-room effect cards")
    header = (SRC / "ShiftRules.h").read_text("utf-8-sig")
    caps = check_buff_table(html, header, rules, errors)
    # The old practice widget intentionally contains only the original 28 cards.
    repeats = [ids[name] for name in caps if name in ids and ids[name] < 28]
    listed = re.search(r"stackable=\[([\d,]+)\]", compact)
    if not listed or sorted(map(int, listed[1].split(","))) != sorted(repeats):
        errors.append("perks.html: repeatable card IDs differ from ShiftRules")
    demo_limits = compact.split("constlimit=")[-1].split(";")[0]
    for name, cap in caps.items():
        if name not in ids or ids[name] >= 28:
            continue
        shown = re.search(rf"[{{,]{ids[name]}:(\d+)[,}}]", demo_limits)
        if (cap == 0 and shown) or (cap and (not shown or cap != int(shown[1]))):
            errors.append(f"perks.html: check {name} practice level cap")
    # The room-5 guarantee applies only to the initial deal of the first reward.
    # Check the live rule text independently of the preserved practice widget.
    source = re.sub(r"\s+", "", rules)
    if "returnranks[id]?16:id===7?1:4;" not in compact:
        errors.append("Check repeat and seeking draft weights")
    boss = re.search(r"if\(Room==(\d+)&&bRegularClear\).*?if\(Held==(\d+)\)\{Pick\(Projectile,true\);", source)
    if (not boss or boss.groups() != ("4", "1") or "if(Next.IsEmpty()){Pick(Effects);}" not in source or
            "bRegularClear=!bAgain&&BossPick!=2&&!InWaveDraft();" not in source):
        errors.append("ShiftRules: check when the first boss offers a second projectile")
    draft = visible_text(html.partition('id="draftLab"')[0]).replace(" ", "")
    for term in ("效果、火力、生存", "第一次重抽免费", "10点当前生命", "只扣到1",
                 "第5、10、15关", "连续进行两轮", "各可免费重抽一次", "20张"):
        if term not in draft:
            errors.append(f"perks.html: check the current draft rule for {term}")
    if ("Tickets=1;Rerolls=0;OfferCards();" not in source or
            "FMath::Clamp(HP-1.f,0.f,10.f)" not in source or
            "BossPick=2;BeginDraft();" not in source):
        errors.append("Sync health costs and the two boss rewards with the handbook")
    pairs = re.findall(r'<dt data-pair="(\d+) (\d+)">([^<]+)</dt><dd>([^<]+)</dd>', html)
    expected = [(str(ids[a]), str(ids[b]), f"{DECK[ids[a]][1]} ＋ {DECK[ids[b]][1]}", tip + "。")
                for a, b, tip in TIP.findall(rules) if a in ids and b in ids]
    if pairs != expected:
        errors.append("perks.html: check the text, IDs and priority of the combination hints")
    if re.findall(r'data-route="(\d+)"', html) != ["16", "17", "18", "19", "20", "10"]:
        errors.append("perks.html: check six practice routes for Orbit, Trail, Thunder, Drone, Turret and Arc")


def check_docs(cards, errors):
    check_damage_examples(errors)
    guide = DOCS / "05-qa/play.html"
    library = DOCS / "03-design/perks.html"
    ui = DOCS / "04-art/ui-style.html"
    pages = [DOCS / "index.html", DOCS / "gameplay.html", guide, ui, *sorted((DOCS / "03-design").glob("*.html"))]
    if library not in pages:
        errors.append("Missing card library: " + str(library))
    for path in pages:
        html = path.read_text("utf-8-sig")
        page = visible_text(html)
        name = path.relative_to(DOCS).as_posix()
        found = sorted(set(INVALID.findall(page)))
        if found:
            errors.append(f"{name}: check wording: {', '.join(found)}")
        if path == guide:
            for phrase in ("腰射", "R 只换弹", "红蜂", "继续无尽", "辅助瞄准", "水龙卷",
                           "旋转护刃", "火焰脚印", "弱点落雷", "支援机", "自动炮台", "连锁闪电", "31 张通用", "25 张能升级", "闪避动作生效期间无敌", "换弹倒计时",
                           "第 5 关", "第二种弹道", "常规牌池", "武器卡", "按 F", "保留强化", "最多 10 座"):
                if phrase not in page:
                    errors.append(f"{name} missing {phrase}")
        if path in (library, ui):
            for title, *_ in cards:
                if title not in page:
                    errors.append(f"{name} missing {title}")
        if path == library:
            check_draft(html, errors)
            entries = re.findall(r'<article\s+id="card-(\d+)"[^>]*>.*?<h3>([^<]+)', html, re.S)
            by_id = {int(i): title.strip() for i, title in entries}
            expected = {i: title for i, (_, title) in enumerate(DECK)}
            if len(entries) != len(DECK) or by_id != expected:
                errors.append(f"{name}: expected one matching article for each card ID")
        if path == ui:
            entries = re.findall(
                r'<(article|button)\b[^>]*\bdata-card="(\d+)"[^>]*>(.*?)</\1>', html, re.S)
            by_id = {int(i): visible_text(body) for _, i, body in entries}
            if len(entries) != len(DECK) or any(
                    title not in by_id.get(i, "") for i, (_, title) in enumerate(DECK)):
                errors.append(f"{name}: check the title displayed with each card ID")
    print(f"Docs: checked {len(pages)} current pages and the {len(DECK)} card references.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--docs", action="store_true")
    args = parser.parse_args()
    cards, errors = audit()
    if args.docs:
        check_docs(cards, errors)
    if errors:
        raise SystemExit("\n".join(errors))
