"""Publish verified local captures and measured data into the existing offline handbook.

Use a fresh UAT stage, followed by CheckPlay -Step All, CheckDetails (two
runs), CheckSpecial, CheckDispatch, and CaptureGemini. Keep prior evidence
in Saved/PixelShift. Only the pages illustrating the current build are rebound.
"""
from argparse import ArgumentParser
from collections import Counter
import csv
from hashlib import sha256
from html import escape
import json
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
SITE = ROOT/'Docs/PixelShift'
QA = SITE/'05-qa'
WORK = ROOT/'Saved/PixelShift'


def check(ok, why):
    if not ok:
        raise ValueError(why)


def read(path):
    return path.read_text(encoding='utf-8-sig')


def write(path, text):
    path.write_text(text, 'utf-8', newline='\n')


def number(text, pattern):
    x = re.search(pattern, text)
    check(x is not None, pattern)
    return x[1]


def verify_log(file, build):
    text = read(file)
    check('Log file closed' in text and not re.search(r'Fatal error:|: Error:|Ensure condition failed:', text), file)
    check('Engine Version: 5.9.0-60738873' in text and f'/{build}/Staged/Windows/' in text, file)
    return text


def fields(text, event):
    line = number(text, r'PixelShift '+event+r' ([^\n]+)')
    return {k: float(v) for k, v in re.findall(r'\b(\w+)=([0-9.]+)',line)}


def main():
    parser=ArgumentParser()
    parser.add_argument('stage',help='Local subdirectory in Saved/PixelShift')
    parser.add_argument('--first',type=int,required=True,help='First CheckPlay group')
    parser.add_argument('--previous',type=int,default=100,help='Group currently bound to the handbook')
    args=parser.parse_args()
    base=args.first
    path=WORK/args.stage
    win=path/'Staged/Windows'
    check(win.is_dir(), win)
    manifests=read(path/'Staged.sha256').splitlines()
    check(len(manifests)==288, 'Check the staged manifest')
    for line in manifests:
        h,rel=line.split('  ',1)
        with (win/rel).open('rb') as f:
            digest=sha256()
            while block:=f.read(2**20):
                digest.update(block)
        check(h.lower()==digest.hexdigest(), f'Corrupt staging file {rel}')
    binary=next(m.split()[0] for m in manifests if m.endswith(r'TPSGunsDemo\Binaries\Win64\LyraGame.exe'))
    check(sha256((ROOT/'Binaries/Win64/LyraGame.exe').read_bytes()).hexdigest().upper()==binary, 'Outdated stage binary')
    sources=ROOT/'Source/LyraGame/PixelShift'
    source_files={x.name:sha256(x.read_bytes()).digest() for x in sources.iterdir() if x.is_file()}
    check(source_files=={x.name:sha256(x.read_bytes()).digest() for x in (path/'SourceRun').iterdir() if x.is_file()},'Source was modified after the build')
    for step in ['Editor','Game']:
        check('Result: Succeeded' in read(path/(step+'.log')), 'Compile '+step)
    check('AutomationTool exiting with ExitCode=0 (Success)' in read(path/'Package.log'), 'Stage failed')
    if (WORK/'Harbor/Package.log').exists():
        check('Packages Cooked: 4072, Packages Incrementally Skipped: 0, Packages Skipped by Platform: 220, Total Packages: 4292' in read(WORK/'Harbor/Package.log'), 'Check content cook')
    report=json.loads(read(path/'Tests.json'))
    check(not any(report[key] for key in ['failed','notRun','succeededWithWarnings']), 'Tests incomplete')
    results=[t['fullTestPath'] for t in report['tests'] if t['state']=='Success']
    extra=[n.split('.',1)[1] for n in results if n.startswith('PixelShift.')]
    legacy=sum(n.startswith('Lyra.Recoil.') for n in results)
    check(len(extra)+legacy==report['succeeded'] and legacy>=94 and len(extra)>=38, 'Expected test suites missing')
    suites=Counter(n.split('.')[0] for n in extra)
    descriptions=dict(Automation='夹层遮挡、展台取景和视线', Balance='脚本策略', Assist='手动转向、遮挡与辅助瞄准换目标',
        Express='红蜂挑战条件、延迟引爆、失败重开和过关计分', Feedback='数字合并与消失时机',
        Gear='两枚邮币、飞行、击退、空仓和切换中断', Rules='引爆、卡池、关卡、快速换弹与重开',
        Special='专属触发、遮挡和距离、重抽与组合说明')
    suite_rows=''.join(f'<tr><td>{k}</td><td>{v}</td><td>{descriptions[k]}</td></tr>' for k,v in sorted(suites.items()))
    names=''.join(f'<li><code>{escape(n)}</code></li>' for n in sorted(extra))
    for name, expected in [('Trials',180),('Validation',540),('SpecialTrials',480),('Lineup',2304),('Dispatch',192)]:
        with (path/f'{name}.csv').open(encoding='utf-8-sig') as stream:
            check(len(list(csv.DictReader(stream)))==expected, f'Incomplete {name}')
    for name in ('Special','Validation','Lineup','Dispatch'):
        table=json.loads(read(path/f'{name}.json'))
        check(table['succeeded']==1 and not table['failed'] and not table['succeededWithWarnings'], name)
    logs=[verify_log(WORK/f'PackPlay{base+k}.log',args.stage) for k in range(10)]
    for text, outcome in zip(logs, 'LOOK RELOAD RETRY SHELF WON WON CONTACT COIN desk desk'.split()):
        check(f'PixelShift END {outcome} ' in text and 'B_Siris_CharacterPart_C' in text, outcome)
    more={}
    for pattern, numbers in (
        ('Perk',range(10,16)),('Dispatch',range(16,18)),('Film',range(18,31)),('Retarget',(31,32,34,35)),
        ('PackPlay',(33,36,37,38,39,46)),('Ebb',range(40,46))):
        for j in numbers:
            more[j]=verify_log(WORK/f'{pattern}{base+j}.log',args.stage)
            check('PixelShift END ' in more[j], f'Missing exit for {j}')
    check(len(more)==37 and set(more)==set(range(10,47)), 'Incomplete secondary paths')
    check(all('PixelShift END WON' in more[n] and 'assist=1' not in more[n] for n in (*range(10,18),28,29,30)), 'Order outcome')
    for j in (31,34):
        check('live=1 stamps=2 posts=0 added=0' in more[j] and 'live=2 stamps=4 posts=1 added=2' in more[j+1], 'Transfer')
    for j in (36,37,38,39):
        last=number(more[j],r'PixelShift LOOK step=0032 (.+)')
        check(('selected=-1' in last) if j<38 else ('selected=121 pick=121' in last), 'Reacquire')
    for j in (40,41,42,43,44,45):
        expected='returned=0 quick=0 span=1.300 lost=1' if j in (42,45) else 'returned=3 quick=1 span=0.455 lost=0'
        check(expected in number(more[j],r'PixelShift EBB 95_confirm (.+)') and 'lost=0' in number(more[j],r'PixelShift EBB 96_full (.+)'), 'Queue results')
    track=json.loads(read(WORK/f'Preview{base+18}.json'))
    check(len(track)==11 and all(item['run'] in range(base+18,base+31) for item in track),'Video data')
    frames=sum(item['end']-item['start'] for item in track)
    sounds=sum(item['events'] for item in track)
    exact=list(csv.DictReader(read(WORK/f'PerkResults{base+10}.csv').splitlines()))
    check(len(exact)==6,'Missing perk evidence')
    if (WORK/'PerkResults200.csv').exists():
        prior=list(csv.DictReader(read(WORK/'PerkResults200.csv').splitlines()))
        for new,old in zip(exact,prior,strict=True):
            check(all(new[k]==value for k,value in old.items() if k!='set'),'Personal routes changed, inspect intended differences')
    for ix in (4,5):
        check('assist=1' not in logs[ix], 'Unexpected assistance')
    clears=[fields(logs[k],r'STATE=6') for k in (4,5)]
    perf=fields(logs[5],'PERF')
    contact=min(map(float,re.findall(r'PixelShift CONTACT .+? min=([\d.]+)',logs[6])))
    slide=number(logs[7],r'COIN settle slide=([\d.]+)')
    check('COIN contact hp=6.00 stamps=3' in logs[7] and 'span=0.378' in logs[7], 'Coin path')
    def pose(key):
        row=number(logs[1],r'PixelShift ACTION '+key+r' (.+)')
        return tuple(map(float,re.search(r'pct=([\d.]+).*?hero=X=(-?[\d.]+).*?Z=(-?[\d.]+) cam=X=(-?[\d.]+)',row).groups()))
    move,aim,hold,still,again=map(pose,('01_move_only','02_strafe','14_air_fill','15_pause','16_resume'))
    check(hold==still and again[0]>hold[0], 'Airborne pause or resume mismatch')
    under=sum(t.count('Audio Buffer Underrun') for t in logs)
    during=sum(t[t.find('PixelShift READY'):].count('Audio Buffer Underrun') for t in logs)
    # These file numbers denote actual screenshots, not the index on the 41-step slider.
    def copy_frame(k, label):
        origin='Desk' if k in (8,9) else 'Pilot'
        src=win/'TPSGunsDemo/Saved/PixelShift'/f'{origin}_{k+base:02d}'/f'{label}.png'
        name=f'img/{k+base}-{label}.png'
        dest=QA/name
        if not dest.is_file() or dest.read_bytes()!=src.read_bytes():
            shutil.copyfile(src,dest)
        return name
    def fig(k,label,caption):
        url=copy_frame(k,label)
        return f'<figure><a href="{url}"><img src="{url}" alt="{escape(caption)}" loading="lazy"></a><figcaption>{escape(caption)}</figcaption></figure>'
    for file in [SITE/'index.html']+[QA/(s+'.html') for s in ('gear','play','gemini','feel','quality','decisions')]:
        t=read(file)
        def substitute(match):
            offset=int(match[1])-args.previous
            return copy_frame(offset,match[2]) if 0<=offset<=9 else match[0]
        t=re.sub(r'img/(\d+)-(\w+)\.png',substitute,t)
        t=t.replace(f'第 {args.previous+7} 组',f'第 {base+7} 组').replace('旧版画面示例　','')
        if file.name=='gear.html':
            t=re.sub(r'第 \d+ 和 \d+ 组取样',f'第 {base+1} 和 {base+3} 组取样',t)
        if file.name=='quality.html':
            t=re.sub(r'当前两次通关脚本用时各为 [\d.]+ 秒和 [\d.]+ 秒',f'当前两次通关脚本用时各为 {clears[0]["time"]:.2f} 秒和 {clears[1]["time"]:.2f} 秒',t)
            t=t.replace('报告使用两轮分段代理操作','报告使用多轮分段代理操作')
            t=re.sub(r'1080p 不截帧完整运行[^。]+。',f'1080p 不截帧完整运行记录到 {int(perf["hitches"])} 个超过 100 毫秒的战斗帧。',t)
        if file.name=='gemini.html':
            for i, mode in enumerate(('Coin','Shelf')):
                movie=WORK/f'Film{base+18+i}-{mode}.mp4'
                nb=int(subprocess.check_output(['ffprobe','-v','error','-show_entries','stream=nb_frames','-of','csv=p=0',str(movie)]))
                check(nb==(68,434)[i], 'Movie timeline changed. Review event markers before replacing.')
                shutil.copyfile(movie,QA/f'img/{mode.lower()}.mp4')
        write(file,t)
    def finish(g):
        return (f'通关用时 {g["time"]:.2f} 秒，剩余生命 {g["hp"]:g}，击败 {g["kills"]:g} 个敌人，'
                f'引爆 {g["recalls"]:g} 次，提前 {g["early"]:g} 次，得分 {g["score"]:,.0f}。')
    cases=[
        ('超宽屏','2560 × 1080','暂停、恢复、切换三把武器、角色受击。'),
        ('操作','1280 × 720','横移、瞄准、跳跃、空中暂停、换弹和切换武器。分别在引爆前和换弹中切走，恢复后弹药正确。'),
        ('失败重开','1600 × 900','故意不还手，失败后按 Enter。同一进程中记录两次相同开局。'),
        ('展台','1600 × 900','旋转、翻面、左右币、补充中切换和返回。带双曜开局时补至两枚。'),
        ('四站','1600 × 900',finish(clears[0])),
        ('无截图','1920 × 1080',finish(clears[1])),
        ('总机近身','1600 × 900',f'前进、跳跃、转身再回正，最小中心距离 {contact:.3f} 厘米。'),
        ('双曜','1600 × 900',f'首次接触时目标还剩 6 点生命和 3 层标记。随后水平移动 {slide} 厘米，引爆后快速换弹用时 0.378 秒。'),
        ('尾环与快速换弹','1600 × 900','展台从背面检视潮汐。随后在第一站使用 F1 取得快速换弹提示并补满。'),
        ('盲玩输入重放','1600 × 900','按固定 200 步重放 47 条指令，检查相邻敌人的数字位置。')]
    rows=''.join(f'<tr><td>{base+i} · {n}</td><td>{w}</td><td>{r}</td></tr>' for i,(n,w,r) in enumerate(cases))
    html=f'''<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Windows 独立包验收 · 夜班退货</title><link rel="stylesheet" href="../site.css"><style>
.hash{{overflow-wrap:anywhere}}pre{{white-space:pre-wrap;overflow-wrap:anywhere}}.names{{columns:2;overflow-wrap:anywhere}}.names li{{break-inside:avoid}}.grid figure{{margin:0}}.grid{{margin-bottom:1.3rem}}@media(max-width:760px){{.names{{columns:1}}}}
</style></head><body><main>
<nav><a href="../index.html">夜班退货</a><a href="index.html">实机验收</a><a href="play.html">试玩指南</a></nav>
<header><p class="eyebrow">05　/　UE 5.9　·　Win64 Development</p><h1>Windows 独立包验收</h1>
<p class="lead">从主菜单到退货总闸，运行两次不启用 F1 和 J 的完整对局。第一局留画面，第二局关掉截图测帧时。另开独立进程核对失败重试、武器专属、红蜂挑战、主动换目标和近身视角。</p></header>
<div class="actions"><a class="button" href="play.html">试玩</a><a href="#build">构建</a><a href="#auto">自动化</a><a href="#visual">实机画面</a><a href="#contact">总机近身</a><a href="#perf">性能与声音</a><a href="#repeat">复现</a></div>
<p class="note">项目或解压目录中双击 <code>PlayPixelShift.cmd</code>。保留程序旁的 Engine 和 TPSGunsDemo 两个目录。在主菜单按 <kbd>V</kbd> 看展台，按 <kbd>Enter</kbd> 直接开局。</p>
{fig(4,'90_victory',f'第 740711 局，第 {base+4} 组。'+finish(clears[0]))}
<h2 id="build">工程与构建</h2>
<p>在原 TPSGunsDemo 工程中增加地图 <code>/Game/Maps/L_PixelShift</code>，作为默认游戏与编辑器地图。原地图保留。原 Siris 角色的外观、骨骼与动画资产未改，独立包日志中确认加载 <code>B_Siris_CharacterPart_C</code>。新增逻辑位于 <code>Source/LyraGame/PixelShift</code>。装配、攻击的飞行效果和局内状态由新关卡体验负责。</p>
<p>编辑器与游戏均用 Unreal Engine 5.9.0 Preview 2，构建号 <code>60738873</code>。编辑器模块增加模型、游戏功能和声音导入依赖，IKRig 用于原角色动画。源模型与合成声音放在 <code>SourceArt/PixelShift</code>。<a href="assets.html">核对 85 个网格、34 段声音和六种材质</a>。</p>
<p>资源更新后完整 Cook，清单共 4,292 个包，实际烹制 4,072 个，按平台跳过 220 个。警示信改版后重新完整烹制。随后更新名牌指引、界面图形、玩家提示和资料，复用新资源。Win64 编辑器和游戏各自编译、链接通过。最后一次 RunUAT 的 BuildCookRun 完成 Pak、IoStore 和 Stage，退出码 0。对原始 Stage 的 {len(manifests)} 个文件逐一核对 SHA-256，包含两个开发用清单。分发时保留运行文件，不分发开发清单和 Saved 目录。</p>
<p class="hash">内层程序 <code>TPSGunsDemo/Binaries/Win64/LyraGame.exe</code> 的 SHA-256 为 <code>{binary}</code>。顶层同名程序负责启动。压缩包有另外一份同名摘要文件。</p>
<details><summary>构建日志的边界</summary><p>工程在引擎盘暂时离线时使用过临时封装。恢复后完成正式 Win64 构建及封装，本页使用后者。编译环境会报告未安装的移动端和其他平台 SDK、预览版 Fab 插件依赖警告和不存在的 DTLS 暂存目录。当前单机原型未使用这些平台及网络功能。Cook 还会提示未注册手柄扬声器和震动端点，当前测试使用键鼠和桌面音频。原 Lyra 负例还会故意尝试将临时文件写到不可写位置，测试通过与否以独立导出的自动化报告为准。</p></details>
<p class="note warn"><strong>预览版编辑器启动记录。</strong> 两次无界面自动化进程在进入测试前退出，分别影响过专属和第二张强化对照。日志在原项目 Niagara 资产 <code>NS_ImactSparksCharacter</code> 的图节点重建期间报 <code>OtherPin</code> 断言。专属曾在原设置下重跑通过。五种无界面测试入口已加 <code>-NoAsyncLoadingThread</code>，之后整轮复测通过。此处理未改原资产或引擎，也未加入独立游戏的启动参数。编辑器异步加载时仍有复发可能。</p>
<h2 id="auto">自动化与玩法数据</h2>
<p><strong>{report["succeeded"]} 项通过，0 项失败，0 项带警告通过，0 项跳过。</strong> 引擎报告的测试累计耗时 {report["totalDuration"]:.2f} 秒。原工程 Lyra.Recoil {legacy} 项，新增 PixelShift {len(extra)} 项。无图形模式运行规则与工程回归，画面另行核查。</p>
<table><thead><tr><th>新增模块</th><th>通过</th><th>测试对象</th></tr></thead><tbody>{suite_rows}</tbody></table>
<details><summary>展开新增测试名</summary><ul class="names">{names}</ul></details>
<p>同一策略测试用不同启动参数重复运行，合计 3,696 条模拟记录。以下是策略和订单组合的数量，不能据此估计玩家胜率。</p>
<div class="grid">
<a class="card" href="trials.html"><h3>基础策略　720 局</h3><p>15 条操作路线，每条 12 单调试与 36 单复核。</p></a>
<a class="card" href="../03-design/specializations.html"><h3>第一张专属　480 局</h3><p>五种操作习惯，每种比较 48 对订单，再用六局独立包画面复核。</p></a>
<a class="card" href="lineup.html"><h3>第二次选专属强化　2,304 局</h3><p>96 个新种子，首选三类通用强化，第二张比较四对路线。</p></a>
<a class="card" href="dispatch.html"><h3>红蜂挑战　192 局</h3><p>48 个种子各跑四次。另拍同一种子下同时引爆和先击败红蜂两局。</p></a>
</div>
<h2 id="visual">独立包运行与画面核查</h2>
<p>独立运行 Windows 游戏，使用真实渲染管线离屏取图。脚本只发按键、视角与移动输入。下面的画面来自对应测试组，可点开原图。盲玩代理根据分步截图决定下一次输入，脚本和代理都不能代表真人操作。</p>
<div class="table-wrap"><table><thead><tr><th>组号与场景</th><th>分辨率</th><th>结果</th></tr></thead><tbody>{rows}</tbody></table></div>
{fig(0,'06_gemini','超宽屏检查双曜。侧板不再印数字，右下角分左右显示可用邮币。')}
<div class="grid">{fig(1,'01_move_only',f'只横移时，角色和镜头沿 X 方向相距 {abs(move[1]-move[3]):.1f} 厘米。')}{fig(1,'02_strafe',f'同时按右键瞄准后，相距 {abs(aim[1]-aim[3]):.1f} 厘米。')}</div>
<h3>暂停时定格，切换时中断</h3>
<p>空中补充时按暂停，两次采样的角色高度均为 {hold[2]:.3f} 厘米，补充进度均为 {hold[0]*100:.2f}%。恢复后高度为 {again[2]:.3f} 厘米，进度为 {again[0]*100:.2f}%。此时切出，切回仍只有一枚已确认的右币。用掉它后，普通装填走完才变回两枚。<a href="gear.html">查看 41 个动作节点</a>。</p>
<div class="grid">{fig(1,'14_air_fill','空中暂停，补充进度留在当前时刻。')}{fig(1,'16_resume','恢复之后进度继续，当前仍是一枚。')}{fig(1,'18_empty','右币用完，清除过期的取消提示。')}{fig(2,'91_loss','自然失败。可按 Enter 用同一订单重开。')}</div>
<h3>另外 37 组输入和录制</h3>
<p>第 {base+10} 至 {base+15} 组为三把武器各两局，比较通用与第一张专属。六局均由独立包通关。第 {base+16}、{base+17} 组是<a href="dispatch.html">同一局月台挑战的两种选择</a>。第 {base+18} 至 {base+30} 组录制展台、战斗和三个专属片段。第 {base+31} 至 {base+46} 组分别复验换目标、历史输入、<a href="retarget.html#turn">转向后的重新跟随</a>和<a href="ebb.html">单体追击</a>。拍摄和复跑都包含重复订单，不能当作独立玩家样本。</p>
<p><a href="../index.html#preview">首页实机剪辑</a>从录像中选取 11 段，共 {frames:,} 帧，按每秒 60 帧播放约 {frames/60:.2f} 秒。用游戏记录的事件帧、音量与音高离线合成 {sounds} 次音效，另配本作音乐。<a href="effects.html">八组逐帧比较</a>保留无声视频，便于同一时刻同步拖动。</p>
<h3>换目标、引爆与武器专属</h3>
<p>实机的第二站手选对照见<a href="retarget.html">同样打两次，怎么多叠两层？</a>。以助瞄和手动干预核对额外标记。通用与专属的完整对照使用另外六局相同开局，全程关闭辅助。</p>
<div class="grid">{fig(4,'27_quick','主动引爆，换弹进度和弹药余量分开显示。')}{fig(8,'0007','展台背面。潮汐环灯闭合，余量恢复到 30。')}{fig(8,'0013','赤隼的三层标记和快速换弹提示。')}{fig(8,'0015','快速换弹结束，补充已确认。')}</div>
<div class="grid">{fig(10,'75_visible','补满标记。打中第二个敌人，前一个补了两层标记。')}{fig(11,'75_visible','双重标记。直接命中的敌人和附近被标记的敌人各有提示。')}{fig(12,'43_boss','单体追击。直击和追加伤害各有计数，避开总机眼睛。')}</div>
<h2 id="contact">贴近总机时如何保持视线</h2>
<p><a href="player-return.html">早期复玩</a>曾走到总机底下。现在用占位限制角色接近。当镜头位于总机内部时，暂时隐藏挡住视线的造型。伤害、碰撞和预警继续运行，贴近时仍可能受击。正面仰视时会看不到部分脚下区域，红圈提示继续保留。</p>
<div class="grid">{fig(6,'71_hold','向前到达占位边缘。')}{fig(6,'72_jump','近处起跳，核对玩家与屏幕边缘。')}{fig(6,'73_turn','转身。阻挡画面的总机暂时让开。')}{fig(6,'74_return','回到正面后恢复造型。')}</div>
<h2 id="perf">帧时和音频</h2>
<p>Windows 11，Ryzen 7 9700X，RTX 5070 Ti，约 24 GB 内存。第 {base+5} 组 1080p，关截图和垂直同步。仅统计操作脚本处于作战时的 {perf["measured"]:,.0f} 帧，平均 {perf["meanFPS"]:.2f} FPS，帧时第 99 百分位约 {1000/perf["p99FPS"]:.2f} 毫秒，最长 {perf["worstMS"]:.2f} 毫秒，超过 100 毫秒的帧共 {perf["hitches"]:.0f} 个。没有覆盖其他硬件、长时热稳定性或显示器延迟。截图组包含磁盘写入开销。</p>
<p>WASAPI 双声道，设备采样率 48 kHz。第 {base} 至 {base+9} 组共记录 {under} 次音频缓冲欠载，其中 {during} 次出现在角色就绪日志之后。无法仅凭日志确认可听程度。<a href="../04-art/sound.html">原声试听</a>提供逐段波形和合成校验，未进行真人听评。</p>
<h2 id="repeat">从工作区复现</h2>
<p>使用完整项目目录。已有 UE 资源可直接构建。引擎位于 <code>E:\\UE_5.9</code>，Blender 位于 <code>D:\\Blender\\blender.exe</code>。构建会写入本地 Playable 目录，先保留待比对的旧包。单独的发行包可以用其中的实机脚本复测，重新编译需要完整工程和引擎。</p>
<pre><code>foreach ($step in 'Editor','Test','Game','Validation','Special','Lineup','Dispatch','Package') {{
    &amp; .\\Tools\\PixelShift\\Build.ps1 -Step $step
}}
.\\Tools\\PixelShift\\CheckPlay.ps1 -Step All -Start 900
.\\Tools\\PixelShift\\CheckDetails.ps1 -Set 908
.\\Tools\\PixelShift\\CheckDetails.ps1 -PlayerReplay -FixedFPS 200 -Set 909
.\\Tools\\PixelShift\\CheckSpecial.ps1 -Start 910
.\\Tools\\PixelShift\\CheckDispatch.ps1 -Start 916 -Seed 16338
.\\Tools\\PixelShift\\CheckRetarget.ps1 -Start 940 -Height 720
.\\Tools\\PixelShift\\CheckDetails.ps1 -Set 942 -Order710001
.\\Tools\\PixelShift\\CheckDetails.ps1 -Set 943 -Revisit710001
.\\Tools\\PixelShift\\CheckDetails.ps1 -Set 944 -Revisit710001 -TurnAt 0.52
.\\Tools\\PixelShift\\CheckEbb.ps1 -Start 945 -Height 900
.\\Tools\\PixelShift\\CheckEbb.ps1 -Start 948 -Height 720
python -B Tools/PixelShift/atlas.py --check</code></pre>
<p>采集需要尚未使用的编号。检查 <code>Saved/PixelShift</code> 下的日志和 Windows 包内 <code>TPSGunsDemo/Saved/PixelShift</code> 的原图。除单独注明的固定步长录像，按键到达的帧会随机器改变，得分、耗时和最终画面不保证逐像素相同。</p>
<footer><a href="index.html">实机验收</a><a href="#">返回页首 ↑</a><span>夜班退货　/　{escape(args.stage)}</span></footer></main></body></html>'''
    write(QA/'build.html',html)
    print('Verified manifest, tests, captures and ten live paths.',binary)
    print(finish(clears[0]), finish(clears[1]))
    print('FPS, P99 ms, worst ms, underruns, after ready',perf['meanFPS'],round(1000/perf['p99FPS'],2),perf['worstMS'],under,during)


if __name__=='__main__':
    main()
