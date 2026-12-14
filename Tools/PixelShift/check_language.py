"""Check the Chinese UI copy and the current player-facing pages, without launching UE.

This only checks vocabulary, content coverage and lengths. A short label can
still be unclear or overlap an icon. Inspect the rendered screens separately.
"""
import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "Source/LyraGame/PixelShift"
DOCS = ROOT / "Docs/PixelShift"
# The name of the port, character names and the original art stay in the game.
# These were instructions that required knowing the story to understand an input.
LEGACY = re.compile(
    r"邮票|戳|回邮|盖印|签收|登港|退件|故障件|邻件|带印|换件|上件|投件|活件|红签|"
    r"投递物|转寄|联单|刻印|加急|本班|在途|整班|每班|退潮汇流|一币两投|"
    r"加盖钢印|隔壁代收|满格特快|首件免单|连号快件|加速分拣|防震填料|回执保价|夜班津贴|破损理赔"
)
HAN = re.compile(r"[\u3400-\u9fff]")
LITERALS = re.compile(r'TEXT\("((?:\\.|[^"\\])*)"\)')
CARD = re.compile(r'\{TEXT\("([^"]+)"\),TEXT\("([^"]+)"\),TEXT\("([^"]+)"\)\}')
TIP = re.compile(r'\{EPerk::(\w+),EPerk::(\w+),TEXT\("([^"]+)"\)\}')


def audit():
    files = ["ShiftHUD.cpp", "ShiftRules.cpp", "ShiftSignals.cpp", "PixelRun.cpp", "ShiftShelf.cpp"]
    errors = []
    copy = []
    for filename in files:
        for lineno, line in enumerate((SRC / filename).read_text("utf-8-sig").splitlines(), 1):
            for string in LITERALS.findall(line):
                if not HAN.search(string):
                    continue
                copy.append(string)
                if LEGACY.search(string) or "\ufffd" in string:
                    errors.append(f"{filename}:{lineno} {string}")
    for word in ("标记", "引爆", "换弹", "强化", "敌人", "首领", "辅助瞄准", "护盾", "生命", "武器专属"):
        if not any(word in string for string in copy):
            errors.append("Missing UI term: " + word)
    rules = (SRC / "ShiftRules.cpp").read_text("utf-8-sig")
    cards = CARD.findall(rules.partition("static const FCard Deck[]")[2].partition("static_assert")[0])
    pairs = TIP.findall(rules)
    if len(cards) != 27 or len(set(title for title, *_ in cards)) != len(cards):
        errors.append("Expected 27 rule entries, including retained regression fixtures")
    live = [5, 7, 8, 10, 11, *range(15,27)]
    cards = [cards[i] for i in live if i < len(cards)]
    if len(cards) != 17 or any('标记' in ''.join(card) for card in cards):
        errors.append("Check current pool and direct upgrades")
    for word in ("水龙卷", "减速", "无尽", "继续无尽", "专属", "弱点"):
        if not any(word in string for string in copy):
            errors.append("Missing campaign term: " + word)
    for word in ("双重光环", "右键瞄准", "切换武器", "回旋月刃"):
        if any(word in string for string in copy):
            errors.append("Check superseded instruction: " + word)
    for title, rule, effect in cards:
        if len(title) > 5 or max(len(rule), len(effect)) > 17:
            errors.append(f"Card needs layout review: {title}, {rule}, {effect}")
    retired = {'ForwardTag', 'TwinPost', 'Ebb', 'Full', 'Batch', 'First', 'Series', 'Receipt'}
    pairs = [(a,b,h) for a,b,h in pairs if a not in retired and b not in retired]
    if len(pairs) != 5 or len({frozenset((a, b)) for a, b, _ in pairs}) != len(pairs):
        errors.append("Check the direct pairing hints")
    for a, b, hint in pairs:
        if len(hint) > 14:
            errors.append(f"Hint too long: {a}, {b}, {hint}")
    print(f"UI: {len(copy)} Chinese literals in {len(files)} files. "
          f"{len(cards)} cards, {len(pairs)} pair hints.")
    return cards, errors


def check_docs(cards, errors):
    for name in ("index.html", "05-qa/play.html", "05-qa/retarget.html", "05-qa/ebb.html"):
        text = (DOCS / name).read_text("utf-8-sig")
        found = set(LEGACY.findall(text))
        if found:
            errors.append(f"{name} still uses {', '.join(sorted(found))}")
    for name in ("03-design/perks.html", "04-art/ui-style.html"):
        text = (DOCS / name).read_text("utf-8-sig")
        for title, *_ in cards:
            if title not in text:
                errors.append(f"{name} missing {title}")
    print(f"Docs: four entry pages, all {len(cards)} active card names in design and UI reference.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--docs", action="store_true")
    args = parser.parse_args()
    cards, errors = audit()
    if args.docs:
        check_docs(cards, errors)
    if errors:
        raise SystemExit("\n".join(errors))
