"""Cross-check two pairs of Dispatch runs and optionally the WallContact Desk replay.

python -B -X utf8 Tools/PixelShift/check_contacts.py DirectL --first 1700 --desk 1769 --html

Read-only unless --html is supplied. Does not run the game or listen to audio.
"""
import argparse
from dataclasses import dataclass, field
from html import escape
import os
from pathlib import Path
import re
from urllib.parse import quote

from PIL import Image


BASE = Path(__file__).resolve().parents[2] / "Saved/PixelShift"
STAGED = Path("Staged/Windows/TPSGunsDemo/Saved/PixelShift")
SEEDS = (740711, 710018)
CARDS = {4: "伤害减免", 5: "分叉弹", 6: "大号弹", 7: "追踪弹", 12: "击杀爆炸", 18: "火焰脚印"}


@dataclass
class Result:
    title: str
    log: Path
    notes: list[str] = field(default_factory=list)
    images: list[tuple[str, Path]] = field(default_factory=list)
    errors: list[str] = field(default_factory=list)
    entry: tuple = ()
    paid: int | None = None

    def check(self, ok, reason):
        if not ok:
            self.errors.append(reason)

    def screenshot(self, folder, stem, caption, size):
        path = folder / (stem + ".png")
        try:
            with Image.open(path, formats=["PNG"]) as image:
                self.check(image.size == size, f"{path.name} 分辨率与启动参数不符")
                image.verify()
            self.images.append((caption, path))
        except (OSError, ValueError, SyntaxError) as exc:
            self.errors.append(f"{path.name} 无法校验，{exc}")


def one(lines, prefix):
    matches = [line for line in lines if line.startswith(prefix)]
    if len(matches) != 1:
        raise ValueError(f"需要一条 {prefix.strip()}，实有 {len(matches)} 条")
    return matches[0]


def fields(line):
    return dict(re.findall(r"\b(\w+)=([^\s]+)", line))


def read_run(result, archive, number, seed, mode):
    text = result.log.read_text(encoding="utf-8-sig")
    result.check(text.count("Log file closed") == 1 and
                 not re.search(r"Fatal error:|: Error:|Ensure condition failed:", text),
                 "日志未正常关闭或出现引擎错误")
    command = one(text.splitlines(), "LogInit: Command Line: ").split()
    desk = mode == "Desk"
    flags = [f"-PixelSeed={seed}", f"-PixelSet={number}", "-deterministic"]
    flags += ["-PixelDesk", "-PixelAudioTrace"] if desk else ["-PixelPilot", f"-PixelPass={mode}"]
    for flag in flags:
        result.check(flag in command, f"启动参数缺少 {flag}")
    args = fields(" ".join(command))
    size = int(args["ResX"]), int(args["ResY"])
    folder = archive / STAGED / f"{'Desk' if desk else 'Pilot'}_{number:02d}"
    lines = re.findall(r"LogTemp: Display: PixelShift (.*)", text)
    trace = one(lines, "INPUT ").replace("\\", "/").casefold()
    result.check(trace.endswith("/" + folder.relative_to(BASE).as_posix().casefold()),
                 "日志中的截图路径与归档不符")
    begin = fields(one(lines, "BEGIN "))
    result.check(int(begin["seed"]) == seed and int(begin["tool"]) == int(desk),
                 "开局局号或武器不符")
    return lines, folder, size


def dispatch(result, archive, number, seed, red):
    mode = "DispatchRed" if red else "DispatchPlain"
    lines, folder, size = read_run(result, archive, number, seed, mode)
    end = one(lines, "END ")
    outcome, zone = end.split()[1], int(fields(end)["zone"])
    result.check((outcome == "WON" and zone == 15) or (outcome == "LOST" and 3 <= zone <= 15),
                 f"未正常结束，{outcome} 第 {zone} 关")
    summary = fields(one(lines, "DISPATCH "))
    first, clears, paid = (int(summary[k]) for k in ("redFirst", "cleared", "paid"))
    result.paid = paid
    result.notes.append(f"红蜂首杀 {first} 次，完成 {clears} 次挑战，领取 {paid} 分。"
                        f"本局结束于第 {zone} 关（{outcome}）。")
    result.check(first in (0, 1), "第三关首杀只可触发一次")
    if red:
        result.check((first, clears, paid) == (1, 2, 800) and zone >= 4,
                     "优先抢红必须先击败红蜂、通过第三关并累计领取 800 分")

    entries = [fields(line) for line in lines if line.startswith("ENTER ")]
    result.check([int(e["zone"]) for e in entries] == list(range(2, zone + 1)),
                 "进关顺序缺失或重复")
    result.check(all(int(e["rush"]) == int(int(e["zone"]) in (2, 3)) and
                     e["tool"] == "0" and e["endless"] == "0" for e in entries),
                 "应固定赤隼，仅第二、三关开启挑战")
    opening = fields(one(lines, "OPENING "))
    states = [fields(line) for line in lines if line.startswith("STATE=")]
    if not states or len(entries) < 2:
        raise ValueError("缺少第三关入口或关末数据")
    result.check(all(int(s["seed"]) == seed and s["assist"] == s["tool"] == s["endless"] == "0"
                     for s in states), "结算的局号、武器、辅助瞄准或无尽状态不符")
    result.check(states[-1]["STATE"] == ("6" if outcome == "WON" else "5") and
                 int(states[-1]["zone"]) == zone and states[-1]["score"] == fields(end)["score"],
                 "终局状态与结算不符")
    # In rooms 1–3 every kill gives 100. The only other score is the challenge
    # reward. A first kill on a failed room does not count as a payout.
    early = [s for s in states if int(s["zone"]) <= 3]
    result.check([(s["zone"], s["STATE"]) for s in early] ==
                 [("1", "4"), ("1", "4"), ("2", "4"), ("3", "4" if zone >= 4 else "5")],
                 "首波、第一至三关的结算顺序不符")
    if len(early) != 4:
        raise ValueError("无法独立复算第三关挑战奖励")
    credits = [int(s["score"]) - 100 * int(s["kills"]) for s in early]
    expected = 300 + (300 + 200 * first if zone >= 4 else 0)
    result.check(credits == [0, 0, 300, expected] and paid == credits[-1]
                 and clears == 1 + int(zone >= 4), f"扣除击败得分后累计为 {credits}，与挑战结算不符")
    result.notes.append(f"第三关{'过关' if zone >= 4 else '失败'}时共 {early[-1]['score']} 分，"
                        f"扣除 {early[-1]['kills']} 次击败后剩 {credits[-1]} 分。")
    cards = [int(e["perk"]) for e in (opening, *entries[:2])]
    result.notes.append("入第三关前依次选择 " + " → ".join(CARDS.get(c, f"强化 {c}") for c in cards))
    # Compare actual entrance conditions, not the final win/loss or later cards.
    result.entry = (opening, entries[:2], early[:3], fields(one(lines, "CHECK zone=3 ")))
    for stem, caption in [("81_requested", "接受挑战"), ("82_opportunity", "首杀机会"),
                          ("83_first", "红蜂首杀") if first else ("84_missed", "错过首杀")]:
        result.screenshot(folder, stem, caption, size)
    result.check(not (folder / ("84_missed.png" if first else "83_first.png")).exists(),
                 "同一次挑战同时出现成功和错过截图")
    if zone >= 4:
        result.screenshot(folder, "33_offer", "第三关结算", size)


def desk_trace(result, archive, number):
    lines, folder, size = read_run(result, archive, number, 710371, "Desk")
    end = fields(one(lines, "END desk "))
    result.check(end["F"] == "0/2/0" and int(end["H"].split("/")[1]) > 0,
                 "双曜必须开火两次并有实际命中")
    # DESK frame=N closes the input step N. Associate AUDIT with the next
    # frame boundary, including impacts several frames after the trigger.
    frames = [(i, int(fields(line)["frame"])) for i, line in enumerate(lines) if line.startswith("DESK ")]
    if [n for _, n in frames] != list(range(15)):
        raise ValueError("WallContact 需要顺序完整的 DESK 0000 至 0014")
    for i, n in frames:
        result.screenshot(folder, f"{n:04d}", f"第 {n} 帧", size)
    events = []
    for (start, _), (stop, step) in zip(frames, frames[1:]):
        for line in lines[start + 1:stop]:
            if line.startswith("AUDIT "):
                e = fields(line)
                events.append((step, e["cue"].lower(), float(e["gain"]), float(e["time"]),
                               float(e["app"]), int(e["focus"])))
    if any(a[3] > b[3] for a, b in zip(events, events[1:])):
        raise ValueError("音效记录时间倒序")
    launches = [e for e in events if e[1] == "launch"]
    result.check([(e[0], e[2]) for e in launches] == [(3, .55), (9, .55)],
                 "双曜应仅在第 3、9 帧各开火一次，Launch 增益为 0.55")
    impacts = [e for e in events if e[1] == "slam" or e[1:3] == ("tap", .16)]
    result.check(len(impacts) == 2, f"应有一次轻碰和一次重击，实际 {len(impacts)} 次")
    for label, start, stop, cue, gain in [("撞墙", 3, 7, "Tap", .16), ("命中怪物", 9, 14, "Slam", .51)]:
        shots = [e for e in launches if e[0] == start]
        hits = [e for e in impacts if start <= e[0] <= stop]
        if len(shots) != 1 or len(hits) != 1 or hits[0][1:3] != (cue.lower(), gain):
            result.errors.append(f"第 {start}–{stop} 帧应为单发{label} {cue} {gain:.2f}，实际 {hits}")
            continue
        hit, shot = hits[0], shots[0]
        result.check(events.index(hit) > events.index(shot) and hit[3] >= shot[3],
                     f"{label}声早于开火")
        result.notes.append(f"第 {start} 帧 {shot[3]:.3f} 秒开火，第 {hit[0]} 帧 {hit[3]:.3f} 秒"
                            f"{label}，{cue} 增益 {gain:.2f}，应用音量倍率 {hit[4]:.3f}，焦点 {hit[5]}。")
    result.notes.append("仅核对游戏发出的音效调用。设备电平和实际听感需独立验收。")


def audit(archive, first, desk):
    results = []
    for offset, seed in enumerate(SEEDS):
        pair = []
        for red in (False, True):
            number = first + 35 + 2 * offset + int(red)
            label = "优先抢红" if red else "常规打法"
            item = Result(f"{seed} · {label}", BASE / f"Dispatch{number}.log")
            try:
                dispatch(item, archive, number, seed, red)
            except (OSError, ValueError, KeyError, IndexError) as exc:
                item.errors.append(str(exc))
            pair.append(item)
        plain, red = pair
        red.check(bool(plain.entry) and plain.entry == red.entry, "与常规打法的第三关入口不一致或缺少对照")
        if red.paid is not None and plain.paid is not None:
            red.notes.append(f"相对同局号常规打法，挑战收入变化 {red.paid - plain.paid:+d} 分。")
        results.extend(pair)
    if desk is not None:
        item = Result("双曜 · 撞墙与命中", BASE / f"Desk{desk}.log")
        try:
            desk_trace(item, archive, desk)
        except (OSError, ValueError, KeyError, IndexError) as exc:
            item.errors.append(str(exc))
        results.append(item)
    return results


def render(archive, results):
    def url(path):
        return quote(Path(os.path.relpath(path, archive)).as_posix())

    title = escape(archive.name) + " · 实机证据核对"
    sections = []
    for item in results:
        log = escape(item.log.name)
        link = f'<a href="{url(item.log)}">{log}</a>' if item.log.is_file() else log
        status = '<strong>未通过</strong>' if item.errors else '<b>通过</b>'
        lines = "".join(f"<p>{escape(note)}</p>" for note in item.notes)
        lines += "".join(f"<p><strong>{escape(error)}</strong></p>" for error in item.errors)
        images = "".join(f'<a href="{url(path)}"><img loading="lazy" alt="{escape(label)}" '
                         f'src="{url(path)}">{escape(label)}</a>' for label, path in item.images)
        sections.append(f"<section><h2>{escape(item.title)}　{status}</h2>{link}{lines}"
                        f"<div>{images}</div></section>")
    passed = sum(not r.errors for r in results)
    return f"""<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>{title}</title>
<style>
body{{margin:auto;padding:3vw;max-width:1100px;background:#07172a;color:#edf5ff;font:16px/1.6 system-ui}}
h1,h2,p{{margin:.4em 0}}section{{border-top:2px solid #456689;padding:1em 0;margin:1em 0}}
div{{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(240px,100%),1fr));gap:12px;margin-top:1em}}
img{{display:block;width:100%;aspect-ratio:16/9;object-fit:contain}}a{{color:#a4d7ff}}
strong{{color:#ffa488;overflow-wrap:anywhere}}b{{color:#7beccf}}</style>
<main><h1>{title}</h1><p>共 {len(results)} 项，通过 {passed} 项。分组对照均从第一关开始，使用开发版输入回放。</p>
<p>第二、三关挑战各奖 300 分。第三关先击败红蜂再过关，另得 200 分。常规打法按实际结果记录。</p>
<p>截图仅检查文件完整性与分辨率。点开原图可复核画面。</p>{''.join(sections)}</main></html>"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", help="Saved/PixelShift 下的归档目录名")
    parser.add_argument("--first", type=int, default=1700, help="运行编号基数，读取基数加 35 至 38")
    parser.add_argument("--desk", type=int, help="双曜 WallContact 回放编号")
    parser.add_argument("--html", action="store_true", help="在归档目录生成 contacts.html")
    args = parser.parse_args()
    archive = BASE / args.archive
    if not re.fullmatch(r"[A-Za-z0-9_-]+", args.archive) or not archive.is_dir():
        parser.error("找不到指定的归档目录")
    results = audit(archive, args.first, args.desk)
    for item in results:
        print(f"[{'FAIL' if item.errors else 'PASS'}] {item.title}  {item.log.name}")
        for note in item.notes + item.errors:
            print("  " + note)
    if args.html:
        report = archive / "contacts.html"
        report.write_text(render(archive, results), encoding="utf-8")
        print(report)
    return int(any(r.errors for r in results))


if __name__ == "__main__":
    raise SystemExit(main())
