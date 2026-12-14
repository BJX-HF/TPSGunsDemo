"""Build the two offline policy tables from the UE automation output."""
import csv
from collections import defaultdict
from html import escape
from pathlib import Path
from statistics import mean

root = Path(__file__).resolve().parents[2]
qa = root / 'Docs/PixelShift/05-qa'
data = root / 'Saved/PixelShift'
labels = {
    'recall': '赤隼看准时机引爆', 'wait': '赤隼等待打空', 'relay': '每关换武器',
    'gemini': '全程双曜', 'gemini_wait': '双曜等待打空', 'gemini_queue': '双曜第一枚飞出就按 R',
    'gemini_fast': '双曜提高移速', 'gemini_boss': '双曜到总闸换赤隼',
    'tide': '全程潮汐', 'tide_fast': '潮汐提高移速', 'tide_boss': '潮汐到总闸换赤隼',
    'crowd': '近处成群时换潮汐', 'express': '赤隼开三次挑战',
    'steady': '赤隼高速、低偏差', 'learning': '赤隼低速、高偏差',
}
def read(file, seeds):
    result = defaultdict(dict)
    with file.open(encoding='utf-8-sig', newline='') as stream:
        for row in csv.DictReader(stream):
            name = row.pop('strategy')
            seed = int(row.pop('seed'))
            assert seed not in result[name]
            result[name][seed] = {k: float(v) for k, v in row.items()}
    assert result.keys() == labels.keys()
    assert all(sorted(d)==seeds for d in result.values())
    return result

def table(headers, rows):
    return ('<table><thead><tr>'+''.join('<th scope="col">'+escape(x)+'</th>' for x in headers.split('|'))+
            '</tr></thead><tbody>'+''.join('<tr>'+''.join(f'<td>{escape(str(x))}</td>' for x in row)+'</tr>' for row in rows)+'</tbody></table>')

def pct(a,b):
    return f'{100*a/b:.1f}%' if b else '—'

def summary(name, entries):
    rows = list(entries.values())
    won = [r for r in rows if r['won']]
    return [labels[name],f'{len(won)}/{len(rows)}',sum(r['zone']==4 for r in rows),
            f'{mean(r["seconds"] for r in won):.1f}' if won else '—',
            f'{mean(r["taken"] for r in rows):.1f}',f'{mean(r["quick"] for r in rows):.1f}',
            pct(sum(r['stamps'] for r in rows),sum(r['damage'] for r in rows)),
            sum(not (r['lost'] or r['won']) for r in rows)]

def compare(d,a,b):
    both = [i for i in d[a] if d[a][i]['won'] and d[b][i]['won']]
    gain = sum(1 for i,r in d[a].items() if not r['won'] and d[b][i]['won'])
    loss = sum(1 for i,r in d[a].items() if r['won'] and not d[b][i]['won'])
    delta = f'{mean(d[b][i]["seconds"]-d[a][i]["seconds"] for i in both):+.1f}' if both else '—'
    return [labels[a],labels[b],gain,loss,len(both),delta]

def one(row, seed):
    return [seed, '打烊' if row['won'] else ('失败' if row['lost'] else '超时'),
            int(row['zone']),f'{row["seconds"]:.1f}',int(row['score']),int(row['taken']),
            int(row['early']),int(row['quick']), ' / '.join(str(int(row[k])) for k in ['falcon','gemini','tide']),
            f'{int(row["coin_hits"])}' if row['gemini'] else '—']

def generate():
    regular = read(data/'Trials.csv',[16237+101*i for i in range(12)])
    extra = read(data/'Validation.csv',[510109+293*i for i in range(36)])
    groups = [('base',regular,'调参用的 12 个种子'),('hold',extra,'定案后另测的 36 个种子')]
    pairs = [('wait','recall'),('recall','express'),('recall','relay'),('recall','gemini'),
             ('gemini_wait','gemini'),('gemini','gemini_queue'),('gemini','gemini_fast'),
             ('gemini','gemini_boss'),('tide','tide_boss'),('tide','tide_fast'),('recall','crowd')]
    report = []
    for mark,d,name in groups:
        detail = table('输入策略|通关|到总闸|胜局秒|均受击|平均快速换弹次数|引爆占比|超时',[summary(k,d[k]) for k in labels])
        change = table('起点|改变后|新增|失去|同过|用时差（秒）',[compare(d,a,b) for a,b in pairs])
        report.append(f'<section data-sample="{mark}"><h2>{name}</h2>{detail}<h2>同一个种子，换一种决定</h2>'
                      f'<p>仅改变右列指出的策略。新增和失去分别统计失败变通关、通关变失败。用时差只比较两者都通关的种子，负数表示右列更快。</p>{change}</section>')
    options=''.join(f'<option value="{key}">{label}</option>' for key,label in labels.items())
    profiles=[]
    for marker, d, name in groups:
        for key in labels:
            rows = [one(row,seed) for seed,row in sorted(d[key].items())]
            detail = table('种子|结果|到达关卡|秒|分数|受击|提前引爆|快速换弹|赤隼 / 双曜 / 潮汐攻击次数|邮币直击',rows)
            profiles.append(f'<div data-profile="{marker}-{key}"><h3>{name} · {labels[key]}</h3>{detail}</div>')
    def score(group,key):
        return summary(key,group[key])[1]
    changed=compare(regular,'wait','recall')
    page=f"""<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>提前引爆能改变结局吗？ · 夜班退货</title><link rel="stylesheet" href="../site.css">
<style>table{{font-variant-numeric:tabular-nums}}td:first-child{{font-weight:700}}.filter{{background:#e0f0eb;padding:14px;border-left:4px solid #006963}}td,th{{padding:11px 8px}}@media(max-width:900px){{table{{display:block;overflow:auto}}td,th{{min-width:5em}}td:first-child{{min-width:10em}}}}</style></head>
<body><main><nav><a href="../index.html">PIXEL SHIFT</a><a href="index.html">实机验收</a><a href="gemini.html">双曜逐轮对照</a><a href="#details">逐局记录</a></nav>
<header><p class="eyebrow">05　/　策略实验　·　UE 5.9</p><h1>提前引爆能改变结局吗？</h1>
<p class="lead">15 种输入策略。先在同一组 12 个种子里反复对照，定案后再用 36 个没参与调整的种子检查一次。这里列出当前版共 720 局的战斗记录。</p></header>
<p class="note">标准双曜通关 {score(regular,'gemini')}，更换种子后 {score(extra,'gemini')}。每次第一枚飞出就按 R 的双曜分别通过 {score(regular,'gemini_queue')}、{score(extra,'gemini_queue')}。只等打空分别通过 {score(regular,'gemini_wait')}、{score(extra,'gemini_wait')}。预先排队能省下等待，也会在第一枚打空或直接消灭目标时吃到普通补充的代价。<a href="gemini.html">看双曜改动前后的变化</a>。</p>
<p>赤隼前 12 局从等待打空改为主动引爆，新增 {changed[2]} 局通关，失去 {changed[3]} 局。两种打法都能过的 {changed[4]} 局，平均用时差为 {changed[5]} 秒。分开看一次胜负和用时，能避免把“活得更久才失败”当成清场变慢。</p>
<div class="actions filter"><label>种子样本　<select id="sample"><option value="base">同单对照 · 12</option><option value="hold">另测种子 · 36</option></select></label><a href="#details">打开每局数据 ↓</a></div>
<p>到总闸包含最后一关失败的局。胜局秒只算完成者。受击和快速换弹按全部尝试取均值，提前失败会缩短暴露时间。引爆占比为全部引爆伤害除以全部伤害。各表可横向滚动。</p>
{''.join(report)}
<h2 id="details">逐局复查</h2>
<div class="actions filter"><label>选择策略　<select id="policy">{options}</select></label><label>种子样本　<select id="detailSample"><option value="base">同单对照 · 12</option><option value="hold">另测种子 · 36</option></select></label></div>
{''.join(profiles)}
<h2>这些输入有什么区别</h2>
<ul><li>常规打法会在三种情况下按 R。引爆能击败当前敌人，已标记至少两个敌人，或有「满层爆发」且已叠满三层。等待组一直打到自动换弹。双曜提前组在第一枚飞出后就按 R，没打中也会普通换弹。</li>
<li>轮换按赤隼、双曜、潮汐、赤隼依次进入各站。最后一关才换武器的组，前三关始终用指定武器。近处成群组看到前方十米内有两个敌人靠拢时切潮汐，拉开距离再换赤隼。</li>
<li>常规移动参数为每秒 263 厘米，位置偏差参数 39。提高移速组为 390 和 39，高速低偏差组为 390 和 16，低速高偏差组为 145 和 56。改变两项参数的组无法单独证明其中一项的影响。</li>
<li>每次都开挑战，第二至四关各多一只红蜂，引爆伤害提高 25%。第二关和第四关通关时各加 500 分。第三关过关加 300 分。同时引爆红蜂与另一个敌人的标记，再加 200 分。与旧计分对照，36 局挑战因未配对少得 200 分，其余字段一致。另有 <a href="dispatch.html">192 局专门比较第三关的处理顺序</a>。</li></ul>
<h2>复现与边界</h2>
<p>运行 <code>PixelShift.Balance.Strategies</code>，读取 <code>Saved/PixelShift/Trials.csv</code>。常规组种子从 16237 开始，每次加 101。再加参数 <code>-PixelValidation</code> 生成 <code>Validation.csv</code>，从 510109 开始，每次加 293。两组误差随机流均使用种子加 67，历史字段 <code>stamps</code> 记录引爆伤害，<code>coin_hits</code> 只计算邮币直击。</p>
<p>30 Hz 控制器调用游戏中的战斗、选牌和遮挡规则。当前目标、移动和准星偏差来自脚本。每局上限 320 秒，同一种子下仍会因走位和时序分化。输入控制器没有人物动画和实际摄像机，不能把这些比例解读为真人胜率。<a href="build.html#visual">独立包的实际画面与输入测试</a>另列。</p>
<footer><a href="../index.html">回到总览</a><a href="#">回到页首 ↑</a><span>夜班退货　/　策略实验</span></footer></main>
<script>
const sample=document.querySelector('#sample'), detail=document.querySelector('#detailSample'), policy=document.querySelector('#policy');
function show(group){{
  sample.value=detail.value=group;
  document.querySelectorAll('[data-sample]').forEach(e=>e.hidden=e.dataset.sample!==group);
  document.querySelectorAll('[data-profile]').forEach(e=>e.hidden=e.dataset.profile!==group+'-'+policy.value);
}}
for(const field of [sample,detail])field.onchange=()=>show(field.value);
policy.onchange=()=>show(sample.value);
show(sample.value);
</script></body></html>"""
    (qa/'trials.html').write_text(page,encoding='utf-8')
    print('Trials: 15 strategies, 12 fixed orders, 36 validation orders')

if __name__=='__main__':
    generate()
