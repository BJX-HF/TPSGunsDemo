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
    ("FalconPierce", "贯穿弹"), ("GeminiBounce", "弹跳金币"), ("TideStorm", "持久风暴"),
    ("Arc", "连锁闪电"), ("DeathBurst", "击杀爆炸"), ("Barrier", "屏障"),
    ("Power", "火力提升"), ("Precision", "弱点增伤"), ("Repair", "过关修补"),
    ("Orbit", "旋转护刃"), ("Trail", "火焰脚印"), ("Thunder", "弱点落雷"), ("Drone", "支援机"),
)
COMBOS = {(5, 6), (5, 7), (6, 7), (6, 8), (6, 9), (6, 10), (6, 17), (6, 18), (6, 19), (1, 20)}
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
    for word in ("腰射", "换弹", "自动换弹", "强化", "敌人", "首领", "辅助瞄准", "自动射击",
                 "护盾", "生命", "武器专属", "水龙卷", "减速", "继续无尽", "弱点", "红蜂"):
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
        errors.append(f"Check the titles and order of the {len(DECK) - 3} common and 3 exclusive cards")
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
        errors.append(f"Check the {len(COMBOS)} combination hints, including the three weapon exclusives")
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
    bounce = re.search(r"\bCoinBounceScale\s*=\s*(" + number + r")f?\s*;", header)
    tick = re.search(r"\bVortexTickScale\s*=\s*(" + number + r")f?\s*;", header)
    seeking = re.search(r"\bVortexSeekingCoreScale\s*=\s*(" + number + r")f?\s*;", header)
    if len(base) != 3 or not bounce or not tick or not seeking:
        errors.append("Cannot read weapon damage, bounce or vortex tick values from ShiftRules")
        return
    ratio, repeat = float(bounce[1]), float(tick[1])
    hits = [f"{value:g}点" for value in base]
    percent = f"{ratio * 100:g}%"
    rebound = f"{base[1] * ratio:g}点"
    pulse = f"{base[2] * repeat:g}点"
    guided = f"{base[2] * 1.65 * float(seeking[1]):g}点"
    for name, required in {
            "03-design/kit.html": [*hits, percent, rebound, pulse, guided],
            "03-design/balance.html": [*hits, percent, rebound, pulse, guided],
            "03-design/perks.html": [percent, rebound, guided],
            "05-qa/play.html": [*hits[1:], percent, pulse, guided]}.items():
        page = visible_text((DOCS / name).read_text("utf-8-sig")).replace(" ", "")
        for expected in required:
            if not re.search(r"(?<![\d.])" + re.escape(expected), page):
                errors.append(f"{name}: check the damage example for {expected}")

    timeline = (DOCS / "03-design/reload.html").read_text("utf-8-sig")
    values = re.search(r"\bbaseDamage\s*=\s*\[([^\]]+)\]", timeline)
    if not values or [float(x) for x in re.findall(number, values[1])] != base:
        errors.append(f"reload.html: expected baseDamage = {base}")
    for key, expected in (("bounceScale", ratio), ("tickScale", repeat)):
        value = re.search(rf"\b{key}\s*=\s*({number})\s*[,;]", timeline)
        if not value or float(value[1]) != expected:
            errors.append(f"reload.html: expected {key} = {expected}")


def check_draft(html, errors):
    """Compare the practice draw and its ordered combination hints with the game."""
    rules = (SRC / "ShiftRules.cpp").read_text("utf-8-sig")
    ids = {key: i for i, (key, _) in enumerate(DECK)}
    pools = {}
    for key in ("Projectile", "OpeningEffects", "Effects", "Offense", "Defense"):
        match = re.search(rf"\b{key}\s*\[\s*\]\s*=\s*\{{([^}}]+)\}}", rules)
        pools[key] = [ids.get(perk) for perk in re.findall(r"EPerk::(\w+)", match[1])] if match else []
    compact = re.sub(r"\s+", "", html)
    for prefix, expected in (("constprojectiles=", pools["Projectile"]),
                             ("constopeningEffects=", pools["OpeningEffects"]),
                             ("constgroups=", [pools["Effects"], pools["Offense"], pools["Defense"]])):
        if prefix + json.dumps(expected, separators=(",", ":")) + ";" not in compact:
            errors.append(f"perks.html: check draft pool {prefix} against ShiftRules")
    if pools["Projectile"] != [5, 6, 7] or any(i in pools["OpeningEffects"] for i in range(17, 21)):
        errors.append("Check first-wave projectiles and first-room effect cards")
    # The boss page uses a single effect slot. Its rerolls still use the full pool.
    source = re.sub(r"\s+", "", rules)
    boss = re.search(r"if\(Room==(\d+)&&!bAgain\).*?if\(Held==(\d+)\)\{Pick\(Projectile\);", source)
    if not boss or boss.groups() != ("4", "1") or "if(Next.IsEmpty()){Pick(Effects);}" not in source:
        errors.append("ShiftRules: check when the first boss offers a second projectile")
    elif (f"returnroom==={boss[1]}&&!rerolled&&projectiles.filter(id=>ranks[id]).length==={boss[2]};" not in compact or
          "if(offersSecondProjectile(room,ranks,previous.length>0))pick(projectiles);" not in compact or
          "if(!result.length)pick(groups[0]);" not in compact or "tickets--;deal(picker);" not in compact):
        errors.append("perks.html: check first boss draft, held projectiles and rerolls against ShiftRules")
    if ("if(room<0){result=projectiles.slice();}" not in compact or
            re.findall(r'data-boss-opening="(\d+)"', html) != [str(i) for i in pools["Projectile"]]):
        errors.append("perks.html: check all three starting choices for the room 5 practice")
    pairs = re.findall(r'<dt data-pair="(\d+) (\d+)">([^<]+)</dt><dd>([^<]+)</dd>', html)
    expected = [(str(ids[a]), str(ids[b]), f"{DECK[ids[a]][1]} ＋ {DECK[ids[b]][1]}", tip + "。")
                for a, b, tip in TIP.findall(rules) if a in ids and b in ids]
    if pairs != expected:
        errors.append("perks.html: check the text, IDs and priority of the combination hints")
    if re.findall(r'data-route="(\d+)"', html) != ["17", "18", "19", "20"]:
        errors.append("perks.html: check four practice routes for Orbit, Trail, Thunder and Drone")


def check_docs(cards, errors):
    check_damage_examples(errors)
    guide = DOCS / "05-qa/play.html"
    library = DOCS / "03-design/perks.html"
    ui = DOCS / "04-art/ui-style.html"
    pages = [DOCS / "index.html", guide, ui, *sorted((DOCS / "03-design").glob("*.html"))]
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
                           "旋转护刃", "火焰脚印", "弱点落雷", "支援机", "19 种", "换弹倒计时",
                           "第 5 关", "第二种弹道", "常规牌池"):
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
