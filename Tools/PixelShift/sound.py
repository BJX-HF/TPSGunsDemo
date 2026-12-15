"""Pixel Shift / 夜班退货. Offline synth, original score and cue sheet.

Run with Python 3.10+ and NumPy. No source recordings, sound fonts, plug-ins,
audio device or Unreal installation are required. Use --check to audit an
existing render without changing files, --compare to also resynthesise it.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path
import wave

import numpy as np


ROOT = Path(__file__).resolve().parents[2]
SOUNDS = ROOT / "SourceArt/PixelShift/Sound"
SHEET = ROOT / "Docs/PixelShift/04-art/sound.html"
SR, TAU = 44100, 2 * np.pi


@dataclass(frozen=True)
class Cue:
    name: str
    title: str
    seconds: float
    db: float        # whole-file RMS target before the sample peak ceiling
    low: float       # recommended starting range for UE's linear volume
    high: float
    note: str
    bpm: int = 0

    @property
    def frames(self):
        return round(self.seconds * SR)

    @property
    def path(self):
        return SOUNDS / (self.name + ".wav")


EFFECTS = [
    Cue("Staple", "赤隼能量弹", .094, -17, .42, .50, "低音短击后，能量弹发出两声脆响。"),
    Cue("Launch", "双曜金轮", .258, -16.5, .47, .56, "一声短重击接金属滑音，跟随金轮旋转。"),
    Cue("Puff", "潮汐发射", .309, -16.5, .45, .55, "气流先压低，再听见三股向上攀升的水花。尾音渐弱，留出停驻提示的位置。"),
    Cue("ClickIn", "赤隼顶灯亮起", .168, -19, .36, .47, "顶盖合拢时的两下轻响。仅在弹药补齐后播放。"),
    Cue("Ding", "双曜金轮就绪", .415, -21, .34, .43, "小钟余音轻轻摇摆。补一枚或两枚都只在确认完成时响一次。"),
    Cue("Spin", "潮汐环灯合拢", .298, -20, .38, .47, "分段环合拢时，旋转声滑落，低音落在完整一圈的终点。"),
    Cue("Switch", "切换武器", .154, -20, .34, .44, "短滑动接木质扣响，和换弹完成分开。"),
    Cue("Hit", "普通直击", .089, -16.5, .32, .40, "硬壳破裂的脆响紧跟低沉撞击，连射时保留空隙。"),
    Cue("Core", "弱点直击", .145, -16.5, .37, .44, "硬壳裂开，玻璃音向上跳两次。"),
    Cue("Pop", "击败小型敌人", .216, -19, .33, .43, "五粒不同大小的方块依次散落，越弹越轻。"),
    Cue("Crush", "拆开黄封箱", .406, -18, .38, .46, "硬纸撕口，箱板倒下，低处一圈余振。"),
    Cue("Hurt", "玩家受伤", .317, -17, .47, .56, "两股错开的低音骤然下折，尾部压低。"),
    Cue("Guard", "得到护盾", .397, -20, .34, .44, "玻璃泛音向上展开，避开击杀爆炸的低音。"),
    Cue("Warn", "攻击预告", .272, -18, .48, .58, "两次上扬的短哨，相隔 118 毫秒，第二次更高。"),
    Cue("Dash", "推车蟹冲撞", .384, -18, .36, .46, "双轮越过接缝，金属震动加速。"),
    Cue("Beep", "扫码蜂光块", .174, -21, .27, .36, "窄脉冲从高到低扫过，与起手双哨分开。"),
    Cue("Slam", "地面落点", .540, -18, .36, .46, "低频落下，甲板与箱角先后回响。"),
    Cue("Spawn", "整批到港", .581, -20, .33, .43, "从低到高拼起四组方块，整批共用一次。"),
    Cue("Alarm", "总机增援", .921, -19, .42, .52, "港务汽笛两次长鸣，与短预告分层。"),
    Cue("Tap", "菜单与副弹轻触", .089, -21, .12, .40, "按键有清楚的触底音。分叉小弹打中敌人时更轻更高，打在箱子上会低一点。"),
    Cue("Choice", "选择强化", .419, -19, .39, .49, "短和弦向上打开，末端保留一声软响。"),
    Cue("Sort", "重选卡片", .340, -20, .36, .46, "三张纸依次划过，最后一张落桌。"),
    Cue("Start", "开局", .887, -19, .39, .49, "上班钟敲出开场主题，末音落在 E。"),
    Cue("Clear", "普通区清场", 1.386, -18, .42, .52, "低声部接住三音动机，上方留下选牌前的余韵。"),
    Cue("Victory", "打烊", 3.214, -18, .44, .55, "相同的三音向上续写，收束在带六度的明亮大和弦。"),
    Cue("Defeat", "本班中断", 2.372, -19, .42, .53, "较慢的下行答句。最后一盏灯暗下，保留九度余音。"),
    Cue("Pierce", "贯穿 · 赤隼", .136, -18.5, .24, .32, "贯穿的同一发再次打到后排，脆响比直击更高。至少相隔 0.11 秒。"),
    Cue("Bounce", "反弹 · 双曜", .214, -18.5, .25, .39, "金轮反弹命中时，金属泛音上扬后快速收住。换弹完成的钟声更长。"),
    Cue("Gather", "水龙卷停下", .226, -20, .20, .25, "主水龙卷停驻时，水柱溅开，低音下沉。两侧的小水龙卷省去这一声。"),
    Cue("Drip", "水龙卷持续伤害", .118, -21, .10, .15, "持续伤害用两滴轻水声。多股水龙卷同时命中时，水声至少间隔 0.45 秒。"),
    Cue("Arc", "连锁闪电", .215, -17, .34, .44, "断续的短电火花从高到低掠过，在下一个目标处弹起。"),
    Cue("Blast", "击杀爆炸", .422, -16.5, .41, .52, "一声重击向下沉，碎块分三次落地。"),
    Cue("Slash", "旋转护刃", .121, -20, .22, .26, "护刃擦到敌人时，一声玻璃刮响向下滑过。连续触碰至少间隔 0.16 秒。"),
    Cue("Cinder", "火路灼伤", .184, -23, .12, .16, "敌人被火路灼伤时，一小簇火星在低处噼啪作响。多处灼伤共用 0.34 秒的声音间隔。"),
    Cue("Thunder", "弱点落雷", .318, -20, .30, .36, "打中正面弱点时，短促的裂响接一声低雷。保留直击声，雷声至少间隔 0.40 秒。"),
    Cue("Bot", "支援机短束", .104, -21, .18, .22, "支援机向可见的敌人发射时，短促的电子音收成一声轻扣。至少间隔 0.25 秒。"),
]
MUSIC = [
    Cue("Lobby", "灯塔换班", 16 * 240 / 90, -19, .35, .48,
        "开局 · 码头的水声托住电钢琴。汽笛和木琴隔着一个小节互相应答。", 90),
    Cue("Shift", "七号传送带", 32 * 240 / 128, -18, .27, .33,
        "普通区 · 错位的贝斯与方波领奏交班。中段收起鼓组，最后八小节带回高八度的答句。", 128),
    Cue("Overtime", "最后一车", 24 * 240 / 144, -18, .25, .31,
        "退货总闸 · 低音反复催动同一组三音。中间改用半拍速感，结尾用短鼓填回到第一拍。", 144),
]
CUES = EFFECTS + MUSIC


def gain(db):
    return 10 ** (db / 20)


def decibels(value):
    return 20 * np.log10(max(1e-10, float(value)))


def rms(samples):
    return np.sqrt(np.mean(samples * samples))


def hz(note):
    return 440 * (2 ** ((note - 69) / 12))


def time(duration):
    return np.arange(round(SR * duration)) / SR


def edge(t, seconds):
    return .5 - .5 * np.cos(np.pi * np.clip(t / seconds, 0, 1))


def shape(t, attack=.001, release=.01, decay=0):
    return edge(t, attack) * edge(t[-1] - t, release) * np.exp(-decay * t / (t[-1] + 1 / SR))


def noise(t, rng, low, high):
    """Deterministic band-limited noise with soft shoulders in both directions."""
    f = np.fft.rfftfreq(len(t), 1 / SR)
    response = (1 - np.exp(-(f / low) ** 4)) * np.exp(-(f / high) ** 4)
    wavelet = np.fft.irfft(np.fft.rfft(rng.standard_normal(len(t))) * response, n=len(t))
    return wavelet / rms(wavelet)


def glide(t, first, last, bend=3):
    # Integral of f(t) = last + (first-last) * exp(-bend * t / duration).
    a = bend / (t[-1] + 1 / SR)
    return TAU * (last * t - (first - last) * np.expm1(-a * t) / a)


def ring(t, f, shine=.5):
    p = TAU * f * t
    return (np.sin(p) + .22 * np.sin(p * 1.004)
            + shine * (.56 * np.sin(p * 2.031) + .29 * np.sin(p * 3.96)) * np.exp(-15 * t))


def tap(t, f):
    """A small hollow block, with inharmonic modes dying faster than the body."""
    p = glide(t, f * 1.26, f, 17)
    return (np.sin(p) + .48 * np.sin(p * 1.66) * np.exp(-56 * t)
            + .28 * np.sin(p * 2.79) * np.exp(-97 * t)) * shape(t, .0009, .007, 4)


def sound(cue):
    track = np.zeros(cue.frames)
    rng = np.random.default_rng(701 + sum(ord(c) * (i + 1) for i, c in enumerate(cue.name)))

    def put(start, sample, level):
        pos = round(SR * start)
        size = min(len(sample), len(track) - pos)
        track[pos:pos + size] += level * sample[:size]

    def block(at, freq, level, length=.055):
        put(at, tap(time(length), freq), level)

    def air(at, length, low, high, level, attack=.002, decay=3):
        t = time(length)
        put(at, noise(t, rng, low, high) * shape(t, attack, length * .19, decay), level)

    def sweep(at, length, first, last, level, decay=3, hollow=.16, attack=.0018, flutter=0):
        t = time(length)
        p = glide(t, first, last)
        osc = np.sin(p) + hollow * (np.sin(2 * p) + .42 * np.sin(3 * p))
        if flutter:
            osc *= .76 + .24 * np.sin(TAU * flutter * t)
        put(at, osc * shape(t, attack, length * .21, decay), level)

    def chime(at, note, length, level, shine=.6):
        t = time(length)
        put(at, ring(t, hz(note), shine) * shape(t, .002, .21 * length, 3.6), level)

    def flurry(at, entries, level):
        for delay, freq, weight in entries:
            block(at + delay, freq, weight * level, .035 + 10 / freq)
            air(at + delay, .035, 770, 3730, weight * level * .12)

    name = cue.name
    if name == "Staple":
        sweep(0, .087, 340, 95, 1.1, 13., .26, .0009)
        air(.001, .046, 280, 1800, .35, .001, 8)
        block(0, 341, .89, .061)
        block(.003, 1363, .54, .033)
        sweep(.004, .067, 246, 167, .44)
        air(.001, .042, 1400, 5200, .13)
        block(.037, 842, .34, .048)
        block(.043, 1701, .18, .037)
    elif name == "Launch":
        sweep(0, .206, 212, 68, 1.18, 8., .31, .001)
        air(0, .086, 500, 3360, .33, .002, 7)
        block(0, 218, .74)
        for at, freq in [(0, 166), (.037, 224)]:
            sweep(at, .162, freq * .57, freq * 1.66, .62, 1.9, .45, .006, 24)
            sweep(at + .023, .141, freq * 2.6, freq * 1.8, .21, 2.5, .25, .003, 16)
        block(.046, 755, .38)
        air(.021, .21, 260, 2270, .11, .027)
        chime(.092, 76, .162, .10)
    elif name == "Puff":
        sweep(.001, .158, 370, 74, .93, 7., .42, .001)
        air(0, .099, 510, 2820, .33, .001, 11)
        air(0, .292, 105, 890, .52, .006, 3.3)
        air(.004, .216, 960, 3820, .22, .018, 5.2)
        sweep(.001, .222, 258, 87, 1.07, 4., .16, .002, 13)
        sweep(.012, .262, 110, 310, .44, 3.5, .19, .034, 17)
        for i, at in enumerate((.019, .081, .163)):
            sweep(at, .091, 287+83*i, 745+145*i, .27-.048*i, 12, .07, .004)
            air(at+.014, .132, 590+235*i, 2160+516*i, .17-.03*i, .012, 4)
    elif name == "ClickIn":
        air(0, .081, 960, 4400, .16, .032, 1.3)
        for i in range(3):
            block(i * .014, 670 + 80 * i, .3, .026)
        flurry(.065, [(0, 244, .93), (.005, 1222, .76), (.036, 690, .55)], 1.)
        sweep(.067, .095, 192, 145, .5)
    elif name == "Ding":
        block(0, 620, .59)
        chime(.009, 83, .404, .59, 1.1)
        sweep(.01, .36, 1489, 1480, .072, 5)
    elif name == "Spin":
        air(0, .269, 450, 2380, .23, .027, 1.5)
        for freq, weight in [(193, .5), (386, .25), (585, .08)]:
            sweep(0, .241, freq * 1.54, freq * .65, weight, .8, .26, .014, 37)
        block(.207, 305, .85, .086)
        block(.222, 741, .43)
    elif name == "Switch":
        air(0, .135, 570, 2920, .29, .053, 1.3)
        sweep(.01, .118, 266, 510, .23, 1.7, .14, .028)
        block(.086, 366, .67, .065)
        block(.091, 811, .34)
    elif name == "Hit":
        sweep(0, .085, 680, 92, 1.33, 19., .36, .0007)
        sweep(.004, .082, 255, 130, .52, 11, .24, .001)
        air(.001, .049, 930, 4280, .43, .001, 15)
        block(0, 550, .66, .053)
        block(.002, 1715, .39, .034)
        air(0, .041, 600, 3400, .17)
        sweep(.005, .062, 332, 196, .47)
    elif name == "Core":
        sweep(0, .098, 413, 94, .85, 14., .21, .001)
        air(.001, .074, 1310, 4740, .32, .001, 19)
        chime(.035, 94, .109, .31, .38)
        block(0, 681, .7)
        chime(.001, 86, .108, .45, .52)
        chime(.023, 90, .082, .18)
        air(0, .035, 930, 4390, .13)
    elif name == "Arc":
        for i, at in enumerate((0., .018, .051, .119)):
            strength = (1., .67, .88, .59)[i]
            air(at, .053, 1150, 4730, .32*strength, .0008, 21)
            sweep(at, .066, 1570+300*i, 267+52*i, .75*strength, 18, .09, .001, 57)
        sweep(.086, .125, 358, 862, .49, 8, .23, .003, 33)
    elif name == "Blast":
        sweep(.001, .364, 219, 51, 1., 6.5, .33, .002)
        sweep(.019, .248, 280, 104, .54, 10, .21, .004, 24)
        air(.001, .18, 480, 4290, .41, .002, 12)
        air(.018, .398, 133, 962, .58, .005, 5)
        flurry(.112, [(0, 612, .84), (.048, 401, .74), (.132, 277, .58)], .49)
    elif name == "Slash":
        # A single sliding edge with two unequal glass resonances.
        air(0, .081, 1830, 4850, .38, .011, 2.5)
        sweep(.003, .064, 3480, 1650, .34, 1.8, .02, .012)
        for freq, weight in ((1849, .45), (2971, .23)):
            sweep(.017, .102, freq*1.06, freq, weight, 4.6, .025, .0018)
    elif name == "Cinder":
        # Five irregular embers against filtered air. No pitched tick.
        air(0, .183, 275, 546, .38, .014, 2.1)
        air(.012, .123, 2580, 3790, .069, .017, 2.8)
        for at, strength in ((.008, .59), (.032, .36), (.046, .84), (.097, .46), (.125, .26)):
            air(at, .028, 1760, 4240, strength, .0008, 7)
    elif name == "Thunder":
        # Start on contact. Let Core lead the transient, then open into a roll.
        air(0, .059, 1940, 4980, .19, .014, 4)
        air(.016, .074, 390, 2860, .56, .0013, 6)
        air(.021, .185, 176, 740, .54, .006, 4)
        air(.023, .293, 68, 235, .63, .027, 2.6)
        sweep(.021, .261, 142, 74, .57, 2.1, .09, .009, 19)
    elif name == "Bot":
        # A compact FM pulse, followed by the emitter closing.
        t = time(.077)
        p = glide(t, 1140, 1530, 4)
        beam = np.sin(p + 1.16 * np.sin(.69*p) * np.exp(-32*t))
        put(0, beam * shape(t, .024, .016, 2.2), .68)
        air(.001, .036, 980, 2850, .073, .011, 3)
        block(.052, 402, .33, .051)
    elif name == "Pierce":
        air(0, .067, 1170, 4220, .38, .026, .65)
        sweep(.003, .047, 720, 1020, .27, .62, .08, .013)
        block(.042, 871, .87, .053)
        block(.048, 450, .69, .079)
        air(.044, .034, 610, 3220, .19)
    elif name == "Bounce":
        block(0, 431, .87, .061)
        air(.001, .03, 1410, 4830, .29, .0012, 31)
        sweep(.002, .064, 439, 155, .70, 14, .16, .001)
        chime(.003, 78, .094, .5, .27)
        sweep(.015, .065, 984, 1534, .26, 6, .13, .005, 21)
        chime(.043, 90, .160, .58, .44)
    elif name == "Gather":
        sweep(0, .222, 341, 103, .96, 6, .11, .005)
        air(.002, .182, 280, 1920, .48, .012, 7.5)
        air(.035, .187, 610, 3660, .18, .023, 6)
        sweep(.047, .089, 309, 586, .34, 7, .05, .006)
        sweep(.097, .107, 417, 768, .19, 12, .06, .004)
    elif name == "Drip":
        air(0, .107, 290, 1710, .26, .006, 5)
        sweep(.001, .073, 281, 437, .68, 8., .07, .008)
        sweep(.042, .076, 365, 622, .41, 9., .04, .005)
    elif name == "Pop":
        sweep(0, .115, 425, 131, .69, 3.6, .32)
        flurry(.003, [(0, 287, .82), (.023, 514, .67), (.048, 731, .45),
                      (.095, 431, .37), (.153, 841, .24)], 1.)
    elif name == "Crush":
        air(0, .145, 530, 3600, .32)
        air(.017, .306, 87, 690, .28, .018)
        sweep(.013, .367, 169, 65, .91, 3.7, .32)
        flurry(0, [(0, 481, .58), (.018, 310, .79), (.046, 204, .76),
                   (.088, 593, .61), (.137, 260, .48), (.206, 711, .33),
                   (.223, 482, .31), (.316, 308, .24)], 1.)
    elif name == "Hurt":
        sweep(0, .231, 298, 114, .69, 2.1, .5, .002, 29)
        sweep(.038, .274, 260, 84, .46, 1.85, .43, .003, 28)
        air(0, .115, 191, 1520, .21)
        block(.002, 617, .53)
    elif name == "Guard":
        for i, n in enumerate((64, 71, 78)):
            chime(.046 * i, n, .30, .42 + .05 * i, .9)
        sweep(0, .245, 180, 365, .30, 2.1, .12, .032)
    elif name == "Warn":
        for at, freq in [(0, 688), (.118, 919)]:
            sweep(at, .102 if not at else .151, freq * .81, freq, .47, .86, .3, .006)
            sweep(at, .097, freq * 1.7, freq * 2.008, .14, 1., .05, .006)
    elif name == "Dash":
        air(0, .366, 242, 2240, .24, .051, 1.95)
        sweep(0, .348, 94, 216, .61, 1.41, .34, .021, 34)
        for i, at in enumerate((0., .084, .15, .202, .247, .288)):
            block(at, 318 + i * 25, .52 - .038 * i, .086)
            block(at + .009, 670 + i * 35, .29 - .027 * i)
    elif name == "Beep":
        sweep(0, .171, 1074, 492, .64, 2.32, .32, .004, 32)
        sweep(.017, .124, 624, 294, .36)
    elif name == "Slam":
        block(0, 248, .93, .104)
        sweep(.006, .532, 176, 51, 1.14, 4.1, .33)
        sweep(.051, .302, 135, 81, .47, 3.25, .19)
        air(.001, .225, 161, 1790, .32)
        flurry(.03, [(0, 403, .8), (.036, 331, .62), (.091, 242, .46),
                     (.165, 536, .37), (.296, 216, .26)], 1.)
    elif name == "Spawn":
        for i, note in enumerate((47, 52, 59, 62)):
            at = i * .079
            block(at, hz(note) * 2, .47)
            sweep(at, .304, hz(note) * .88, hz(note), .42, 3.6, .46)
        air(.004, .563, 400, 1400, .16, .187, 2.1)
    elif name == "Alarm":
        for at, f in [(0, 223), (.385, 296)]:
            for mul in (1., 1.013):
                sweep(at, .343 if not at else .53, .82 * f * mul, f * mul, .49, 1., .53, .032)
            sweep(at, .32, f * 2.1, f * 3., .18, 1.6, .16, .014)
    elif name == "Tap":
        block(.001, 455, .63)
        chime(.002, 76, .084, .46)
    elif name == "Choice":
        block(0, 462, .67)
        for i, n in enumerate((67, 71, 78, 83)):
            chime(.047 * i, n, .271, .52 - .04 * i, .49)
    elif name == "Sort":
        for i in range(3):
            at = .086 * i
            air(at, .136, 530, 3210 + 340 * i, .25, .023)
            block(at + .036, (580, 652, 888)[i], .48)
        block(.26, 274, .64, .077)
    else:
        # One-shot cadences share the lead voice heard in the continuous score.
        step, melody, chords = CADENCES[name]
        for at, note, length in melody:
            span = step * length
            put(at * step, voice("lead", note, round(span * SR)), .42)
            chime(at * step, note, span + .087, .34)
        for at, bass, notes, length in chords:
            beat, span = at * step, length * step
            put(beat, voice("bass", bass, round(span * SR)), .51)
            for i, note in enumerate(notes):
                put(beat + i * .013, voice("keys", note, round(span * SR)), .26)
            block(beat, 170, .42, .088)
    return track


CADENCES = {
    "Start": (.112, [(0, 71, 1), (1, 74, 1), (2, 76, 2), (4, 83, .9), (5, 76, 2)],
              [(0, 40, (55, 59, 66), 5), (5, 40, (59, 62, 67), 2.5)]),
    "Clear": (.128, [(0, 71, 1), (1, 74, 1), (2, 76, 1.8), (4, 79, .9), (5, 83, 4.7)],
              [(0, 36, (52, 55, 62), 4.5), (5, 43, (55, 59, 64, 69), 5.5)]),
    "Victory": (.135, [(0, 71, 1), (1, 74, 1), (2, 76, 2), (5, 79, 1), (6, 78, 1.3),
                       (8, 74, 1.7), (10, 71, 1), (11, 76, 1), (12, 79, 2.4),
                       (15, 81, 1), (16, 83, 6.8)],
                [(0, 36, (55, 59, 64), 5), (5, 38, (54, 57, 62), 3),
                 (8, 35, (54, 59, 62), 3), (11, 36, (52, 55, 60), 5),
                 (16, 43, (55, 59, 62, 64), 7.5)]),
    "Defeat": (.196, [(0, 71, 1.3), (2, 67, 1), (3, 66, 1.7), (5, 62, 1.4),
                      (7, 59, 4.5)],
               [(0, 36, (52, 55, 59), 3), (3, 38, (54, 57, 62), 4),
                (7, 40, (54, 55, 59, 62), 4.8)]),
}


#             root     close keyboard voicing       four-note mallet figure
CHORDS = {
    "Em":   (40, (55, 59, 62, 66), (59, 64, 67, 71)),
    "C":    (36, (55, 59, 62, 64), (55, 60, 64, 71)),
    "G":    (43, (55, 59, 62, 69), (59, 62, 67, 71)),
    "D":    (38, (54, 57, 62, 64), (57, 62, 66, 69)),
    "Am":   (45, (55, 59, 60, 64), (57, 60, 64, 67)),
    "Bm":   (35, (54, 57, 59, 62), (54, 59, 62, 69)),
    "B7":   (35, (54, 57, 59, 63), (54, 59, 63, 69)),
    "D/F#": (42, (54, 57, 62, 64), (57, 62, 66, 69)),
    "G/B":  (35, (55, 59, 62, 64), (55, 59, 62, 67)),
    "C/E":  (40, (55, 59, 60, 64), (55, 60, 64, 67)),
}


@lru_cache(maxsize=420)
def voice(kind, midi, frames):
    """Return a dry mono note. Harmonic sums keep pulse edges soft at high pitches."""
    t = np.arange(frames) / SR
    length = frames / SR
    pitch = hz(midi)
    p = TAU * pitch * t
    short_release = min(.052, .29 * length)
    if kind == "lead":
        # Rounded pulse with a very slight scooped attack and delayed vibrato.
        p += .22 * np.exp(-95 * t) + .31 * np.sin(31 * t) * edge(t, .235)
        color = .46 * np.sin(3 * p) + .19 * np.sin(5 * p) + .075 * np.sin(7 * p)
        y = np.sin(p) + .18 * np.sin(2 * p) + color * (.53 + .47 * np.exp(-10 * t))
        return y * shape(t, .004, short_release, .88)
    if kind == "bass":
        p += .14 * np.exp(-70 * t)
        y = np.sin(p) + (.33 * np.sin(2 * p) + .204 * np.sin(3 * p)) * (.69 + .31 * np.exp(-8 * t))
        y += (.16 * np.sin(4 * p) + .13 * np.sin(6 * p) + .092 * np.sin(9 * p)) * np.exp(-19 * t)
        return y * shape(t, .003, min(.033, .19 * length), .72)
    if kind == "keys":
        y = np.sin(p + .78 * np.sin(2.003 * p) * np.exp(-8.2 * t))
        y += .27 * np.sin(p * 1.0039) + .23 * np.sin(5.003 * p) * np.exp(-19 * t)
        return y * shape(t, .003, min(.096, .24 * length), 2.4)
    if kind == "glass":
        return ring(t, pitch, .91) * shape(t, .002, short_release, 4.65)
    if kind == "mallet":
        y = np.sin(p + .32 * np.sin(p * 3.01) * np.exp(-31 * t))
        y += (.32 * np.sin(2 * p) + .18 * np.sin(5.07 * p)) * np.exp(-14 * t)
        return y * shape(t, .0017, short_release, 4)
    if kind == "pad":
        wobble = np.sin(t * 3.1)
        y = .59 * np.sin(p * .9963 + .16 * wobble) + .54 * np.sin(p * 1.0041)
        y += .24 * np.sin(2 * p) + .18 * np.sin(3 * p + .12 * wobble)
        return y * shape(t, .188, min(length * .36, .44), .43)
    if kind == "horn":
        p += .21 * np.sin(17 * t) + 1.16 * np.exp(-16 * t)
        y = np.sin(p) + .4 * np.sin(2 * p) + .23 * np.sin(3 * p) + .13 * np.sin(4 * p)
        return y * shape(t, .072, min(length * .47, .58), .67)
    raise ValueError(kind)


def drum_kit(rng):
    kit = {}
    t = time(.295)
    p = glide(t, 162, 54, 14)
    kit["kick"] = (np.sin(p) + .24 * np.sin(2 * p) * np.exp(-24 * t)) * shape(t, .001, .046, 4.1)
    kit["kick"] += noise(t, rng, 460, 2150) * shape(t, .0006, .002, 116) * .18
    t = time(.203)
    snare = .58 * np.sin(glide(t, 245, 177, 12)) * shape(t, .0017, .028, 6.5)
    snare += .37 * noise(t, rng, 850, 5500) * shape(t, .0018, .031, 4.9)
    snare += .19 * noise(t, rng, 510, 2100) * shape(t, .018, .034, 4.2)
    kit["snare"] = snare
    for hat, duration in [("hat", .061), ("open", .204)]:
        t = time(duration)
        breath = .72 * noise(t, rng, 3650, 8240) + .23 * noise(t, rng, 2010, 4300)
        metal = sum(.12 * np.sin(TAU * t * f) for f in (3642, 4121, 4789, 5201, 6245))
        kit[hat] = (breath + metal) * shape(t, .0014, .018, 4.21)
    kit["rim"] = tap(time(.107), 634) + .35 * tap(time(.107), 1083)
    kit["wood"] = tap(time(.095), 443)
    for tom, f in [("tom1", 131), ("tom2", 98), ("tom3", 82)]:
        t = time(.25)
        p = glide(t, 1.78 * f, f, 10)
        kit[tom] = (np.sin(p) + .31 * np.sin(1.62 * p)) * shape(t, .002, .042, 4.9)
    return kit


# Each row is one four-beat bar. Notes are (sixteenth, MIDI number, length).
# The B-D-E pickup in the lobby cue is stretched, displaced and answered.
A = [
    [(0, 71, 1.4), (2, 74, .9), (3, 76, 3.9), (8, 74, 1.5), (11, 71, 2.7)],
    [(1, 67, 1.6), (4, 71, 2.3), (7, 69, 1.5), (10, 67, 3.5)],
    [(0, 62, 1.3), (2, 67, 1), (3, 71, 3.3), (8, 74, 2.4), (11, 76, 1.4), (14, 74, 1)],
    [(0, 69, 5.4), (9, 66, 1.8), (12, 69, 1), (14, 71, 1)],
    [(0, 74, 1), (2, 71, 1), (3, 76, 2.8), (7, 74, 1.9), (10, 71, 3.2)],
    [(0, 72, 2.3), (3, 71, 1.6), (7, 69, 3.8), (13, 64, 2)],
    [(0, 66, 1.7), (3, 69, 1.4), (6, 71, 1.8), (10, 74, 3)],
    [(0, 75, 4.9), (8, 71, 2.2), (11, 69, 1.7), (14, 66, 1.3)],
]
B = [
    [(0, 76, 1.6), (3, 79, 4.6), (10, 76, 1), (12, 74, 2.8)],
    [(0, 69, 1.4), (2, 74, 2), (5, 78, 3.1), (10, 76, 1.6), (13, 74, 2.4)],
    [(0, 71, 3.8), (6, 69, 1), (8, 67, 3), (13, 66, 1.4)],
    [(0, 64, 5.7), (9, 67, 1.1), (11, 71, 1.4), (14, 74, 1.3)],
    [(0, 76, 3.2), (4, 72, 1.7), (7, 71, 1.7), (10, 69, 2.5)],
    [(0, 67, 2.6), (3, 64, 1.2), (6, 67, 1.3), (9, 71, 2.1), (12, 74, 2.6)],
    [(0, 76, 3.1), (4, 74, 1.6), (7, 69, 2.2), (12, 66, 2)],
    [(0, 63, 4.4), (7, 66, 1.7), (10, 69, 1.7), (12, 71, 3.6)],
]
HARBOR = [
    [(2, 71, 3), (6, 74, 1.8), (8, 76, 6.1)], [],
    [(1, 74, 3.3), (5, 71, 4.8), (12, 67, 3.5)], [(0, 66, 6.4)],
    [(2, 64, 3), (6, 67, 1.7), (8, 71, 4.7), (13, 69, 2.5)], [],
    [(0, 69, 4.9), (6, 67, 2.1), (10, 64, 4.7)], [(2, 63, 7.1)],
    [(2, 64, 2.4), (5, 67, 1.9), (7, 71, 4.8), (13, 74, 2)],
    [(0, 69, 3.4), (4, 66, 7.7)], [(2, 67, 3), (6, 71, 2), (8, 74, 6)],
    [(0, 76, 5.1), (8, 74, 1.8), (10, 71, 5.5)],
    [(0, 69, 3.6), (5, 67, 2.4), (10, 64, 4.7)], [],
    [(0, 62, 2), (3, 66, 2), (6, 69, 4), (12, 71, 3)],
    [(1, 69, 5), (7, 66, 2), (11, 63, 3.1)],
]
RUSH = [
    [(0, 59, 1), (1, 62, 1), (2, 64, 1.7), (5, 71, 3.1), (9, 67, 1.7), (12, 64, 2.6)],
    [(0, 59, 1), (1, 62, 1), (2, 64, 1.7), (5, 72, 3.2), (10, 71, 2), (13, 67, 2)],
    [(0, 57, 1.7), (3, 62, 1.6), (6, 66, 1.5), (9, 69, 2.4), (12, 74, 2.7)],
    [(0, 75, 4.8), (7, 71, 1), (9, 69, 1), (11, 66, 1), (14, 63, 1)],
    [(0, 59, 1), (1, 62, 1), (2, 64, 1.6), (5, 76, 3.8), (10, 74, 2), (13, 71, 2.6)],
    [(0, 72, 2), (3, 69, 1.4), (6, 64, 2.1), (10, 67, 2.4), (13, 69, 1.9)],
    [(0, 71, 3.7), (6, 67, 1.5), (8, 64, 2.4), (12, 60, 2.8)],
    [(0, 63, 2.7), (4, 66, 1.8), (7, 69, 2.7), (11, 71, 2), (14, 75, 1.7)],
]


def score(name):
    first = "Em C G D Em Am D/F# B7".split()
    bridge = "C D Bm Em Am G/B D B7".split()
    if name == "Lobby":
        return first + "C D G Em Am G/B D B7".split(), HARBOR
    if name == "Overtime":
        rush = "Em C/E D B7 Em Am C B7".split()
        reprise = [[(s, n + (12 if i in (0, 1, 2, 6) else 0), d)
                    for s, n, d in row] for i, row in enumerate(RUSH)]
        reprise[7] = [(0, 75, 4.1), (6, 71, 2.3), (10, 66, 1.6)]
        return rush + bridge + rush, RUSH + B + reprise
    answer = [A[0], [(0, 79, 3.4), (5, 76, 1.3), (8, 74, 2.9), (13, 71, 2.1)],
              A[2], [(0, 78, 5), (7, 74, 1), (10, 69, 3.5)], A[4], B[4], B[6], B[7]]
    ending = [A[0], answer[1], B[2], answer[3],
              [(0, 76, 3), (4, 79, 2), (7, 83, 4), (12, 79, 3)], B[4], A[6],
              [(0, 75, 3.3), (4, 71, 2.7), (8, 66, 3.2)]]
    return first + first + bridge + first, A + answer + B + ending


def music(cue):
    lobby, rush = cue.name == "Lobby", cue.name == "Overtime"
    harmony, melody = score(cue.name)
    bars = len(harmony)
    step = 15 / cue.bpm
    assert len(melody) == bars and round(step * bars * 16 * SR) == cue.frames
    rng = np.random.default_rng(70000 + cue.bpm)
    percussion = drum_kit(rng)
    dry = np.zeros((cue.frames, 2))
    room = np.zeros_like(dry)
    duck = np.ones(cue.frames)
    swing = .132 if lobby else (.026 if rush else .072)

    def frame(bar, at):
        offset = swing if at % 2 == 1 else 0
        return round((bar * 16 + at + offset) * step * SR) % cue.frames

    def add(sample, pos, volume, pan, ambient=False):
        # Modulo placement folds every decay, late reflection and pickup through the seam.
        dest = room if ambient else dry
        angle = (pan + 1) * np.pi / 4
        count = min(len(sample), cue.frames - pos)
        for channel, g in enumerate((np.cos(angle), np.sin(angle))):
            dest[pos:pos + count, channel] += g * volume * sample[:count]
            if count < len(sample):
                dest[:len(sample) - count, channel] += g * volume * sample[count:]

    def play(kind, at, note, length, volume, pan=0., late=0.):
        pos = (frame(bar, at) + round(SR * late)) % cue.frames
        add(voice(kind, note, round(step * length * SR)), pos, volume, pan, kind != "bass")

    def beat(kind, at, volume, pan=0.):
        pos = frame(bar, at)
        add(percussion[kind], pos, volume, pan)
        if kind == "kick":
            t = time(.154)
            mask = 1 - (.09 if lobby else .21) * shape(t, .002, .044, 1.8)
            duck[(pos + np.arange(len(t))) % cue.frames] *= mask

    for bar, (symbol, line) in enumerate(zip(harmony, melody)):
        root, chord, arp = CHORDS[symbol]
        next_root = CHORDS[harmony[(bar + 1) % bars]][0]
        section, index = divmod(bar, 8)
        breakdown = (not lobby) and ((rush and section == 1) or
                                     (not rush and section == 2 and index < 4))
        ending = index == 7
        # Separate sections by orchestration, leaving headroom for gameplay cues.
        if lobby:
            if bar >= 4 and bar != 15:
                beat("kick", 0, .38)
                beat("kick", 10 if index % 2 else 7, .26)
                beat("rim", 8, .23, -.23)
                for j in (2, 6, 10, 14):
                    beat("hat", j, .097 if j == 6 else .067, .48)
            if index in (1, 5):
                play("horn", 1, 55 if index == 1 else 52, 7, .16, -.45)
                play("horn", 9, 52 if index == 1 else 55, 5.7, .106, -.32)
            if bar in (3, 11, 15):
                play("glass", 12, 78, 5.5, .079, .62)
        else:
            if breakdown:
                kicks = [0, 6, 11] if rush else [0, 10]
            elif rush:
                kicks = [0, 4, 8, 12] if index % 2 == 0 else [0, 4, 7, 10, 12]
            else:
                kicks = ([0, 6, 8, 11], [0, 3, 8, 10], [0, 6, 9, 11], [0, 7, 10])[bar % 4]
            if ending:
                kicks = [0, 6, 8]
            for j in kicks:
                beat("kick", j, .90 if j % 4 == 0 else .71)
            for j in ([8] if breakdown else ([4] if ending else [4, 12])):
                beat("rim" if breakdown and not rush else "snare", j, .59, -.072)
                if rush:
                    beat("rim", j + .075, .24, .16)
            for j in range(0, 14 if ending else 16, 2):
                if breakdown and j % 4 == 0:
                    continue
                loose = j == 14 or (rush and j == 6 and not breakdown)
                beat("open" if loose else "hat", j,
                     (.109 if j % 4 else .061) * rng.uniform(.91, 1.06), .24 + .09 * (j % 3))
            if not breakdown and index % 2:
                beat("wood", 3, .155, -.53)
                beat("wood", 9, .133, -.34)
                if rush:
                    beat("hat", 11, .07, .14)
            if index == 3 and not breakdown:
                beat("rim", 14, .22, -.31)
                beat("rim", 15, .14, .23)
            if ending:
                for j, drum in enumerate(("snare", "tom1", "tom2", "tom3")):
                    beat(drum, (10, 12, 13, 14)[j], .41 + j * .025, -.35 + .22 * j)
                if rush:
                    beat("snare", 15, .26, .13)
            if index == 0 or index == 4:
                t = time(.59)
                wash = noise(t, rng, 2760, 6800) * shape(t, .009, .16, 4.2)
                add(wash, frame(bar, 0), .07, -.38)

        # Bass and keyboard comping. The final short approach moves into the
        # next root, including at the transition from the last bar to the first.
        fifth = {"D/F#": 50, "C/E": 48, "G/B": 43}.get(symbol, root + 7)
        if lobby or breakdown:
            pattern = [(0, root, 6.6), (7, fifth, 3), (11, root + 12, 3.6)]
        elif rush:
            pattern = [(0, root, 1.62), (2, root, 1.43), (4, root + 12, 1.42),
                       (6, root, 1.5), (8, root, 1.68), (10, fifth, 1.44),
                       (12, root + 12, 1.4), (14, next_root - 1, 1.57)]
        elif bar % 2:
            pattern = [(0, root, 2.6), (3, fifth, 2.1), (6, root + 12, 1.6),
                       (8, root, 2.4), (11, fifth, 2.3), (14, next_root - 1, 1.68)]
        else:
            pattern = [(0, root, 3.3), (5, root + 12, .83), (6, fifth, 1.6),
                       (8, root, 2.66), (11, root + 12, 1.8), (14, fifth, 1.49)]
        for at, n, length in pattern:
            if ending and at > 11:
                continue
            play("bass", at, n, length, (.32 if lobby else .391) * (1.0 if at % 4 == 0 else .81))
        if lobby or breakdown or (index % 2 == 0 and not rush):
            for i, n in enumerate(chord):
                play("pad", 0, n, 17.65, .106 if lobby else .077, (-.67, .46, -.45, .69)[i])
        stabs = [0, 10] if lobby else ([0, 7] if breakdown else [2, 7, 10, 14] if rush else [2, 7, 12])
        for at in stabs:
            if at == 14 and ending:
                continue
            length = 9 if lobby else 5.78 if breakdown else 2.5 if rush else 3.25
            for i, note in enumerate(chord):
                level = (.172 if lobby else .132) * (.77 if at == 10 else 1)
                play("keys", at, note, length, level, (-.44, -.06, .27, -.64)[i], i * .006)
        for i, (at, note, length) in enumerate(line):
            level = (.281 if lobby else .306) * (1 if i % 2 == 0 else .9)
            color = "keys" if lobby or (breakdown and not rush) else "lead"
            play(color, at, note, length, level, .085)
            if lobby or (bar >= 24 and length > 2) or (rush and section == 2):
                play("glass", at, note, length + 1.64, .157 if lobby else .088, -.39, .013)
            if rush and section == 2 and note > 70:
                play("lead", at, note - 12, length, .107, -.19)
            if not lobby and not rush and section == 3 and length >= 3 and note <= 74:
                play("glass", at, note + 12, length + 1.4, .078, .38)
        if lobby:
            steps = (0, 3, 6, 10, 13) if not line else (4, 10, 14)
        elif rush or section == 1:
            steps = (0, 3, 6, 8, 10, 13, 15) if not ending else (0, 3, 6, 9)
        else:
            steps = (1, 5, 9, 13) if index % 2 else (6, 10, 14)
        for k, at in enumerate(steps):
            n = arp[(k + index) % 4]
            play("mallet", at, n + (12 if lobby and not line else 0), 3.7 if lobby else 2.7,
                 (.162 if lobby else .151) * (.77 + .23 * (k % 2)), .69 - .165 * (k % 3))
        if ending:
            t = time(step * 6)
            rise = noise(t, rng, 825, 4380) * edge(t, t[-1]) ** 2 * edge(t[-1] - t, .024)
            add(rise, frame(bar, 10), .034 if lobby else .058, .45)

    # Delays and the dock reflections are periodic, not faded to silence at
    # the seam. Keep low end, kick and transients out of the wet bus.
    room *= duck[:, None]
    # The harbour wall returns the keyboard and mallets at different delays
    # on either side, leaving the bass and kick centred on small speakers.
    result = dry + room
    result[:, 0] += .24 * np.roll(room[:, 1], round(SR * .0123))
    result[:, 1] += .24 * np.roll(room[:, 0], round(SR * .0179))
    for delay, amount, cross in (
        (.023, .117, True), (.049, .081, False), (.089, .058, True),
        (.127, .042, False), (step * 3, .147 if lobby else .104, True),
        (step * 6, .066, False), (step * 9, .035, True),
    ):
        pos = round(delay * SR)
        reflection = room[:, ::-1] if cross else room
        result[pos:] += amount * reflection[:-pos]
        result[:pos] += amount * reflection[-pos:]
    if lobby:
        for channel in (0, 1):
            t = time(cue.seconds)
            tide = noise(t, rng, 120, 1330) + .17 * noise(t, rng, 1600, 4280)
            # Whole oscillation counts keep the wash periodic on both sides.
            swell = .53 + .25 * np.cos(TAU * 7 * t / cue.seconds + channel)
            swell += .22 * np.sin(TAU * 3 * t / cue.seconds)
            result[:, channel] += .0165 * tide * swell
    side = .22 * (result[:, 0] - result[:, 1])
    result[:, 0] += side
    result[:, 1] -= side
    return result


def render(cue):
    """A soft peak knee followed by TPDF quantisation, never hard clipping."""
    audio = music(cue) if cue.bpm else sound(cue)
    if cue.bpm:
        audio -= audio.mean(axis=0)
    else:
        t = time(cue.seconds)
        fade = shape(t, .0008, .005)
        audio *= fade
        audio -= fade * audio.sum() / fade.sum()
    audio *= gain(cue.db) / rms(audio)
    ceiling = .57 if cue.bpm else .535
    knee = .32 if cue.bpm else .27
    over = np.abs(audio) > knee
    magnitude = np.abs(audio[over])
    audio[over] = np.sign(audio[over]) * (knee + (ceiling - knee)
                                            * np.tanh((magnitude - knee) / (ceiling - knee)))
    if cue.bpm:
        audio -= audio.mean(axis=0)
    else:
        audio -= fade * audio.sum() / fade.sum()
    rng = np.random.default_rng(cue.frames)
    pcm = np.rint(audio * 32768 + rng.random(audio.shape) - rng.random(audio.shape))
    if not cue.bpm:
        pcm[0] = pcm[-1] = 0
    assert np.isfinite(pcm).all() and np.max(np.abs(pcm)) < 32000
    return pcm.astype("<i2").tobytes()


def write(cue, data):
    with wave.open(str(cue.path), "wb") as wav:
        wav.setparams((2 if cue.bpm else 1, 2, SR, cue.frames, "NONE", "not compressed"))
        wav.writeframes(data)


def read(cue, expected=None):
    with wave.open(str(cue.path), "rb") as wav:
        assert wav.getparams()[:5] == (2 if cue.bpm else 1, 2, SR, cue.frames, "NONE"), cue.name
        buf = wav.readframes(cue.frames)
    assert len(buf) == cue.frames * (4 if cue.bpm else 2), cue.name
    if expected is not None:
        assert buf == expected, f"Different render: {cue.path}"
    return np.frombuffer(buf, dtype="<i2").astype(float).reshape(cue.frames, -1) / 32768


@dataclass(frozen=True)
class Meter:
    peak: float
    rms: float
    high: float
    dc: float
    seam: float
    slope: float
    width: float
    profile: tuple


def meter(audio):
    # Welch-style estimate. Measure the two channels separately to catch
    # out-of-phase content lost in a mono sum.
    spectrum = np.zeros(513)
    window = np.hanning(1024)
    for channel in audio.T:
        tiles = np.lib.stride_tricks.sliding_window_view(channel, 1024)[::512]
        for i in range(0, len(tiles), 256):
            power = np.abs(np.fft.rfft(tiles[i:i + 256] * window)) ** 2
            spectrum += power.sum(axis=0)
    high = 100 * spectrum[np.fft.rfftfreq(1024, 1 / SR) >= 6000].sum() / spectrum.sum()
    dc = np.abs(audio.mean(axis=0)).max()
    seam = np.abs(audio[0] - audio[-1]).max()
    slope = np.quantile(np.abs(np.diff(audio, axis=0)), .999)
    mono = audio.mean(axis=1)
    width = decibels(rms(mono) / rms(audio))
    profile = tuple(round(30 * rms(chunk) / rms(audio)) for chunk in np.array_split(audio, 96))
    return Meter(decibels(np.abs(audio).max()), decibels(rms(audio)),
                 high, decibels(dc), decibels(seam), decibels(slope), width, profile)


def audit(cue, audio):
    m = meter(audio)
    print(f"{cue.name:10s} {cue.frames / SR:6.3f}s  gain {cue.low:.2f}-{cue.high:.2f}  "
          f"peak {m.peak:5.2f}  RMS {m.rms:6.2f}  DC {m.dc:6.1f}  "
          f">6k {m.high:6.3f}%  " +
          (f"seam {m.seam:6.1f} / P99.9 {m.slope:6.1f}  mono {m.width:+.2f} dB" if cue.bpm else ""))
    assert m.peak < -4.5 and abs(m.rms - cue.db) < 2 and m.dc < -83, cue.name
    assert m.high < (1.5 if cue.bpm else 3.), cue.name
    if cue.bpm:
        assert m.seam < m.slope and m.width > -1.5, cue.name
    else:
        assert not np.any(audio[[0, -1]]), cue.name
    return m


def overlap(extra=False):
    """Deterministic rehearsal of fast shots, regular hits, perk effects and refills.

    For an intentionally conservative peak estimate, duplicate all mono events
    into both channels at the top of their recommended ranges, with no distance
    rolloff. This is neither a limiter nor a bound on arbitrary in-engine mixes.
    """
    levels = {cue.name: cue.high for cue in CUES}
    clips = {cue.name: read(cue) * cue.high for cue in EFFECTS}
    if extra:
        # Leave the first 15 ms of the direct hit in front, even when all
        # four perks coincide. This level check cannot establish audibility.
        window = round(SR * .015)
        layer = sum(clips[key][:window] for key in ("Slash", "Cinder", "Thunder", "Bot"))
        lead = min(decibels(rms(clips[key][:window]) / rms(layer)) for key in ("Hit", "Core"))
        print(f"Hit/Core vs four perks over first 15 ms: at least {lead:.2f} dB")
        assert lead >= 6 and len(clips["Thunder"]) < SR * .40
    schedules = (("Staple", 18, .128, "ClickIn", 1.04),
                 ("Puff", 6, .70, "Spin", 1.35),
                 ("Launch", 2, .35, "Ding", 1.08))
    results = {}
    for tune in MUSIC[1:]:
        music_bed = read(tune) * levels[tune.name]
        for tool, count, gap, done, reload_time in schedules:
            assert len(clips[tool]) <= SR * .78 * gap
            worst = 0
            for ratio, specialized in ((1., False), (.78, False), (1., True), (.78, True)):
                one = np.zeros((SR * 7, 1))

                def trigger(at, key):
                    pos = round(at * SR)
                    one[pos:pos + len(clips[key])] += clips[key]

                start = .073
                water_ticks = []
                last_thunder = -1.
                travel = .081 if tool == "Launch" else .38 if tool == "Puff" else .003
                for j in range(count):
                    at = start + j * gap * ratio
                    trigger(at, tool)
                    contact = at + travel
                    trigger(contact, "Core" if j % 3 == 1 else "Hit")
                    if extra and j % 3 == 1 and contact - last_thunder >= .40:
                        trigger(contact, "Thunder")
                        last_thunder = contact
                    if tool == "Puff":
                        trigger(contact + .07, "Gather")
                        water_ticks.extend(contact + k*.25 for k in range(1, 7 if specialized else 5))
                    if specialized:
                        if j % 3 == 0:
                            trigger(contact+.015, "Arc")
                            trigger(contact+.049, "Blast")
                        if tool == "Launch":
                            trigger(contact + .097, "Bounce")
                        elif tool == "Staple" and j % 2 == 1:
                            trigger(contact, "Pierce")
                        if j % 2 == 0:
                            trigger(contact + .018, "Tap")
                    if j % 5 == 3:
                        trigger(at + .019, "Pop")
                last_drip = -1.
                for tick in sorted(water_ticks):
                    if tick - last_drip >= .45:
                        trigger(tick, "Drip")
                        last_drip = tick
                back = start + count * gap * ratio
                trigger(start + .036, "Warn")
                trigger(start + .42, "Hurt")
                trigger(back + .012, "Pop")
                trigger(back + .028, "Guard")
                ready = back + reload_time * (.85 if ratio < 1 else 1.)
                trigger(ready, done)
                if extra:
                    # All four coincide at the first weak point. Continue at
                    # the minimum sound intervals even through the refill.
                    first_core = start + gap * ratio + travel
                    for key, interval in (("Slash", .16), ("Cinder", .34), ("Bot", .25)):
                        assert len(clips[key]) < interval * SR
                        for at in np.arange(first_core, ready, interval):
                            trigger(at, key)
                for off in np.linspace(0, len(music_bed) - len(one), 8, dtype=int):
                    worst = max(worst, np.max(np.abs(one + music_bed[off:off + len(one)])))
            mode = "with Slash/Cinder/Thunder/Bot" if extra else "baseline"
            print(f"{tune.name} + {tool} / {mode} overlap max {decibels(worst):.2f} dBFS")
            results[tune.name, tool] = decibels(worst)
    assert max(results.values()) < -1.
    return results


def link(cue):
    return "../../../SourceArt/PixelShift/Sound/" + cue.path.name


def waveform(meters, cue):
    """Ninety-six level bars, from the delivered PCM, not the pre-master mix."""
    data = " ".join(f"M{i * 4 + 2} {48 - min(h, 47)}v{min(h, 47) * 2}"
                    for i, h in enumerate(meters[cue.name].profile))
    return (f'<svg viewBox="0 0 384 96" aria-hidden="true">'
            f'<path d="{data}" stroke="currentColor" stroke-width="2.4"/></svg>')


def sheet(meters, peaks, layered):
    """Build the offline listening page alongside the validated assets."""
    def album(cue):
        bars = round(cue.seconds * cue.bpm / 240)
        return f"""<article>
<p class="eyebrow">{cue.name}　/　{cue.bpm} BPM</p>
<h3>{cue.title}</h3><p>{cue.note}</p>
<div class="wave">{waveform(meters, cue)}</div>
<audio controls loop preload="none" aria-label="{cue.title}循环配乐" data-volume="{(cue.low+cue.high)/2:.3f}"
 src="{link(cue)}"><a href="{link(cue)}">打开配乐</a></audio>
<p class="small">{bars} 小节 · {cue.seconds:.3f} 秒 · 立体声<br>
UE 音量 {cue.low:.2f}–{cue.high:.2f}　<a href="{link(cue)}">{cue.name}.wav</a></p></article>"""

    def effect(cue):
        m = meters[cue.name]
        return f"""<article>
<div><h4>{cue.title}</h4><p class="small">{cue.note}</p></div>
<div><button type="button" data-sample="{link(cue)}" data-volume="{(cue.low+cue.high)/2:.3f}"
 aria-label="播放{cue.title}" aria-pressed="false">▶ 试听</button> <a href="{link(cue)}">{cue.name}.wav</a></div>
<div class="stats">{cue.seconds:.3f} 秒　UE {cue.low:.2f}–{cue.high:.2f}<br>峰值 {m.peak:.1f}　RMS {m.rms:.1f} dBFS</div></article>"""

    def loops(cue):
        m = meters[cue.name]
        return (f"<tr><td>{cue.name}</td><td>{cue.frames:,}</td><td>{m.peak:.1f}</td>"
                f"<td>{m.rms:.1f}</td><td>{m.seam:.1f}</td><td>{m.slope:.1f}</td>"
                f"<td>{m.width:.2f} dB</td></tr>")

    sections = (("攻击与换弹", 0, 7), ("击中、拆箱与生存", 7, 13),
                ("行动信号与预告", 13, 19), ("开局、强化和结算", 19, 26), ("武器专属与强化反馈", 26, len(EFFECTS)))
    gallery = "".join(
        f'<h3>{title}</h3><div class="grid clips">' +
        "".join(effect(cue) for cue in EFFECTS[first:last]) + "</div>"
        for title, first, last in sections)
    highest = max(m.peak for m in meters.values())
    high_band = max(m.high for m in meters.values())
    most_dc = max(m.dc for m in meters.values())
    tune, tool = max(peaks, key=peaks.get)
    extra_tune, extra_tool = max(layered, key=layered.get)
    return f"""<!doctype html>
<html lang="zh-CN">
<head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>夜班退货 · 07 号港试听室 · PIXEL SHIFT</title>
<link rel="stylesheet" href="../site.css">
<style>
.wave{{color:#007770;margin-bottom:.45rem;background:#e6f1ed;padding:4px 7px;border-radius:4px}}
.wave svg,audio{{display:block;width:100%}}audio{{margin-bottom:.9rem}}
.clips article{{display:flex;flex-direction:column;gap:12px;padding:18px}}
.clips h4{{margin:0 0 4px}}.clips p.small{{margin:0}}.clips article div:first-child{{flex:1}}
.clips button{{font-size:.9rem;line-height:1.45;padding:7px 13px;margin-right:10px}}
.stats{{font: .83rem/1.78 var(--mono);color:var(--grey);border-top:1px solid var(--rule);padding-top:9px}}
.actions{{margin-bottom:1rem}}.actions button{{padding:6px 14px}}
@media print{{audio,button{{display:none}}.clips article{{break-inside:avoid}}}}
</style></head>
<body><main><nav><a href="../index.html">PIXEL SHIFT</a>
<a href="../03-design/presentation.html">画面、声音和操作</a><a href="#loops">配乐</a>
<a href="#effects">音效</a><a href="#check">数值验证</a></nav>
<header><p class="eyebrow">04 / 原创素材　·　07 号港</p>
<h1>夜班退货 · 试听室</h1>
<p class="lead">从一发能量弹开始，听它撞上硬壳、击中弱点，再把闪电传到旁边的敌人。开着配乐试听，更容易判断哪一声会被盖住。</p></header>
<div class="actions"><button type="button" class="button" id="hitPreview">▶ 听一次弱点击中</button>
<button type="button" id="stop">停止全部</button><span role="status" id="status"></span></div>
<p class="small">点开任一配乐，再点音效即可叠听。每次只播放一段配乐和一个音效。浏览器初始音量取建议区间的中点。点击文件名可以直接打开原始 WAV。</p>
<h2 id="loops">从开局到退货总闸</h2>
<div class="grid">{"".join(album(c) for c in MUSIC)}</div>
<p class="small">条形图把每首曲子等分为 96 段，按各段相对全曲的均方根电平绘制。三段都按完整小节循环，使用独立编写的旋律和合成音色。</p>
<h2 id="effects">{len(EFFECTS)} 个短音效</h2>
<p>三把武器各有攻击声和换弹完成声。普通命中短促，弱点有上扬的玻璃声。赤隼贯穿、双曜反弹、水龙卷停驻各有提示。三把武器的 R 都只换弹。</p>
{gallery}
<h2 id="check">从交付的 WAV 回读验证</h2>
<p class="note"><strong>验证范围</strong>　全部声音由数学波形、固定种子的噪声和手写乐谱合成。这里记录源文件的数值检查，尚无真人听评。浏览器解码间隙、UE 压缩、空间衰减和现场声部数量可能影响实际听感。</p>
<p>{len(CUES)} 个小端 PCM16 文件均为 44,100 Hz。音效单声道，首尾采样为零。配乐双声道，跨段的音符、回声和潮声接回循环开头。
最高采样峰值为 {highest:.2f} dBFS，直流分量不高于 {most_dc:.1f} dBFS。用 1,024 点汉宁窗分段估计，6 kHz 以上的能量占比最高为 {high_band:.3f}%。</p>
<div class="table-wrap"><table><thead><tr><th>曲目</th><th>采样帧</th><th>峰值</th><th>RMS</th>
<th>接缝差</th><th>相邻差 P99.9</th><th>折叠单声道</th></tr></thead>
<tbody>{"".join(loops(c) for c in MUSIC)}</tbody></table></div>
<p class="small">峰值、全段 RMS 和采样差单位均为 dBFS。接缝差取首尾相邻两帧的最大声道差值，与曲内相邻采样绝对差的第 99.9 百分位对照。折叠单声道一栏是左右声道求平均后 RMS 的变化。</p>
<h3>连续动作能否听清收尾</h3>
<p>赤隼连射、潮汐水龙卷、双曜金轮的音效分别约 94、309、258 毫秒。取得快速连射后，间隔仍有 99.84、546、273 毫秒。按标称音高计算，三个声部都能在下一次出手前结束。实机会轻微随机变调，并可能与其他声部重叠。</p>
<p>用两段战斗配乐、三把武器、普通与加速两档、有无专属两组，各取八个配乐起点，共模拟 192 次叠加。潮汐每组发射六次，计算停驻、每 0.25 秒的伤害以及 0.45 秒的声音间隔。将短音效按建议音量上限复制到左右声道，
加入直击、预告、受伤、闪电、爆炸、碎块、护盾和归位声。最高采样峰值为 {max(peaks.values()):.2f} dBFS，出现在 {tune} 与 {tool} 的组合中。游戏中更多声部同时播放的情况需要另行验证。</p>
<p>在相同的 192 组里，让护刃、灼伤、落雷和支援机在首次弱点命中时同时发声。随后护刃、灼伤和支援机各按最短声音间隔重复到换弹结束。落雷只随弱点命中触发，至少间隔 0.40 秒。最高采样峰值为 {max(layered.values()):.2f} dBFS，出现在 {extra_tune} 与 {extra_tool} 的组合中。能否听清直击和敌人预警仍需实听。</p>
<h3>复现与复核</h3>
<p>在项目根目录使用 Python 3.10 及以上版本和 NumPy 运行<a href="../../../Tools/PixelShift/sound.py">合成脚本</a>。
<code>--check</code> 只读取文件，<code>--compare</code> 还会在内存中重做一遍并逐字节比较 PCM。省略参数会重新生成音频与本页。跨平台浮点与 NumPy 版本差异可能影响个别量化采样。</p>
<pre>python Tools/PixelShift/sound.py --check
python Tools/PixelShift/sound.py --compare</pre>
<footer><a href="../index.html">回到总览</a><a href="#">返回页首 ↑</a><span>TPSGunsDemo　/　2026.12</span></footer></main>
""" + PLAYER


PLAYER = """<script>
(() => {
  const tracks = [...document.querySelectorAll('audio')]
  const keys = [...document.querySelectorAll('button[data-sample]')]
  const status = document.querySelector('#status')
  const fx = new Audio()
  let active
  function release() {
    if (active) active.setAttribute('aria-pressed', 'false')
    active = undefined
  }
  function stop() {
    for (const audio of [...tracks, fx]) {
      audio.pause()
      if (audio.readyState) audio.currentTime = 0
    }
    release()
    status.textContent = '已停止'
  }
  function trigger(key) {
    fx.pause()
    release()
    active = key
    key.setAttribute('aria-pressed', 'true')
    fx.volume = Number(key.dataset.volume)
    fx.src = key.dataset.sample
    status.textContent = key.closest('article').querySelector('h4').textContent
    fx.play().catch(error => {
      if (error.name !== 'AbortError' && key === active) {
        status.textContent = '播放失败，请检查本地 WAV 链接。'
        release()
      }
    })
  }
  for (const track of tracks) {
    track.volume = Number(track.dataset.volume)
    track.addEventListener('play', () => {
      for (const other of tracks) if (other !== track) other.pause()
    })
  }
  fx.addEventListener('ended', release)
  for (const key of keys) key.addEventListener('click', () => trigger(key))
  document.querySelector('#hitPreview').onclick = () => trigger(keys.find(k => k.dataset.sample.endsWith('/Core.wav')))
  document.querySelector('#stop').onclick = stop
  window.addEventListener('pagehide', stop)
})()
</script></body></html>
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="validate the current WAVs and listening page")
    mode.add_argument("--compare", action="store_true", help="also compare with a fresh in-memory render")
    args = parser.parse_args()
    if not __debug__:
        parser.error("Checks require an unoptimised Python interpreter.")
    generate = not args.check and not args.compare
    if generate:
        SOUNDS.mkdir(parents=True, exist_ok=True)
        SHEET.parent.mkdir(parents=True, exist_ok=True)
    meters = {}
    for cue in CUES:
        data = None if args.check else render(cue)
        if generate:
            write(cue, data)
        meters[cue.name] = audit(cue, read(cue, data))
    report = sheet(meters, overlap(), overlap(extra=True))
    if generate:
        SHEET.write_text(report, encoding="utf-8", newline="\n")
    assert SHEET.read_text(encoding="utf-8") == report, "The listening page is stale."
    print(f"Verified {len(EFFECTS)} effects, {len(MUSIC)} loops and {SHEET.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
