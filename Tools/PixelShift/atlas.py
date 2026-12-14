"""Regenerate a local research index, or audit all offline links with --check. Python 3.10+."""
from collections import Counter
from html import escape, unescape
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urlsplit
import re
import sys

ROOT = Path(__file__).resolve().parents[2] / "Docs/PixelShift"
RESEARCH = ROOT / "01-research"
GROUPS = {"3d": "三维射击", "rooms": "房间与弹幕", "horde": "刷潮与构筑", "action": "动作与空间"}
TOPICS = {
    "破坏与走位":"破坏|地形|地表|开口|掩体|视线|遮挡|推开|转角|机动|滑行",
    "手感与预警":"反馈|弱点|前摇|后摇|预警|预告|判定|弹幕|起手|起跳|明度|射速|节拍|闪避",
    "换装与连锁":"换装|换枪|替换|组合|联动|连锁|换弹|叠加|切换|连段|换武器",
    "掉落与恢复":"恢复|回收|治疗|掉落|续航|补给|护盾|拾取|捡|回血",
    "路径与风险":"选路|分支|路径|诅咒|代价|绕路|撤离|赌注|契约|绕行",
    "随机与成长":"抽取|商店|刷新|重掷|候选|稀释|卡池|权重|解锁|局外|技能树",
    "首领与失败":"首领|死亡|失败|复活|复盘|死因|重试|重开|Boss",
}
def strip_tags(s):
    return " ".join(unescape(re.sub("<[^>]+>", " ", s)).split())
def inner(s, regex):
    match = re.search(regex, s, re.S | re.I)
    return strip_tags(match.group(1)) if match else ""
def make_index():
    rows, refs, names, counter = [], set(), [], Counter()
    for sub, gname in GROUPS.items():
        group = []
        for page in (RESEARCH/sub).glob("*.html"):
            if page.stem == "index":
                continue
            s = page.read_text(encoding="utf-8-sig")
            outgoing = set(re.findall(r'href=["\'](https?://[^"\']+)', s))
            title = inner(s, r"<h1[^>]*>(.*?)</h1>")
            if not title or not outgoing:
                raise ValueError(f"Missing page title or references in {page}")
            if title in names:
                raise ValueError(f"Duplicate: {title}")
            names.append(title)
            refs.update(unescape(link) for link in outgoing)
            counter[sub] += 1
            desc = inner(s, r'<p class="lead">(.*?)</p>')
            label = inner(s, r'<p class="eyebrow">(.*?)</p>')
            h2 = inner(s, r"<h2[^>]*>(.*?)</h2>")
            if sub in ("action","rooms") and h2:
                desc = h2
            copy = strip_tags(re.sub(r"<(nav|footer|script).*?</\1>", " ", s, flags=re.S))
            topics = []
            for t,p in TOPICS.items():
                weight = len(re.findall(p,copy,re.I)) + 4 * len(re.findall(p,desc,re.I))
                if weight:
                    topics.append((weight,t))
            tags = [t for _, t in sorted(topics,reverse=True)[:3]]
            aliases = {"spire":"Slay the Spire", "remnant":"Remnant From the Ashes",
                       "pixel-frenzy":"Pixel Frenzy", "side-order":"Splatoon 3", "no-return":"No Return",
                       "drg":"Deep Rock Galactic", "teardown":"Teardown"}.get(page.stem,"")
            keywords = " ".join([page.stem.replace("-", " "),aliases,label,inner(s,r"<title>(.*?)</title>")])
            href = page.relative_to(RESEARCH).as_posix()
            group.append((label, f'<tr data-g="{sub}" data-key="{escape(keywords)}" data-t="{escape(" ".join(tags))}">'
                        f'<td><a href="{href}">{escape(title)}</a><br><small>{gname}</small></td><td>{escape(desc)}</td>'
                        f'<td>{" ".join("<span class=tag>"+tag+"</span>" for tag in tags)}</td></tr>'))
        rows.extend(row for _, row in sorted(group))
    cards = "".join(f'<a class="card" href="{s}/index.html"><span class="eyebrow">VOL. {i:02}　/　{counter[s]} 篇</span><h3>{v} ↗</h3>'
                    f'<p>{desc}</p></a>' for i,((s,v),desc) in enumerate(zip(GROUPS.items(),
            ["追踪、位移与战斗成长。先看开发团队如何修正会让人折返捡东西的设计。",
             "读弹、走位与房间之间的选择。比较血量既是容错又是价格时，强弱玩家各失去什么。",
             "把自动化当作对照。区分可以交给系统的重复劳动，以及要留在玩家手里的判断。",
             "第三人称模式改造、体素破坏、移动补给和街机评分。附非同品类机制对照。"]),1))
    buttons = "".join(f'<option value="{k}">{v}</option>' for k,v in GROUPS.items())
    topics = "".join(f'<option>{key}</option>' for key in TOPICS)
    page = f"""<!doctype html><html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<link rel="stylesheet" href="../site.css"><title>竞品资料库 · PIXEL SHIFT</title>
<style>td:first-child{{width:26%}}td:last-child{{width:25%}} .actions{{gap:8px}}.actions input{{flex:1;min-width:12em}}
@media(min-width:750px){{.grid{{grid-template-columns:1fr 1fr}}}} @media(max-width:760px){{table,tbody,tr,td{{display:block;width:100%!important;min-width:0}}thead{{display:none}}td{{border:0;padding:6px 10px}}tr{{border-top:1px solid var(--rule);padding:6px 0}}}}</style>
</head><body><main><nav><a href="../index.html">PIXEL SHIFT</a><a href="visual-reference.html">视频观察</a><a href="#library">查找作品</a><a href="../02-fun/index.html">下一卷 · 乐趣分析 →</a></nav>
<header><p class="eyebrow">01　/　RESEARCH　·　2026.12</p><h1>射击肉鸽与机制对照</h1><p class="lead">{len(rows)} 个作品或独立模式，{len(refs)} 个不同的外部资料链接。用同一组问题阅读它们。玩家每几秒做一次什么判断，什么使这次决定难以取舍，下一间房怎样让后果显现？</p></header>
<div class="grid">{cards}</div>
<details><summary>口径与证据怎么读</summary><p>每款独立作品或明确标注的独立模式记一篇。同一系列的不同游戏可能分列。样本包含直接竞品、玩法邻近作品和非射击对照，不能将总数解释为同类市场规模。作品名与中文俗称可能不同，支持用标题或主题查找。</p>
<p>优先使用开发者复盘、更新与官方玩法说明。商店描述证明设计意图和公开规则，社区资料用于补细节并标明边界。保留有差异的版本语境，不凭宣传片估算时长、留存或胜率。情境推演和原型建议均待实测。来源数按 HTML 中不同外部链接地址去重，可能有同源不同版本或地区页。</p>
<p>索引按页面关键词匹配提取三个主题，便于导航。需要核对具体机制时，请打开原页与引用。离线浏览无需外部字体或服务器，外部来源需要网络。</p></details>
<h2 id="library">从一个设计问题找起</h2>
<div class="actions"><input type="search" id="q" placeholder="尝试输入　换枪、破坏、首领、Returnal" aria-label="检索作品或问题"><select id="group" aria-label="分组"><option value="">全部分组</option>{buttons}</select>
<select id="topic" aria-label="主题"><option value="">全部主题</option>{topics}</select><button id="reset">清空</button><output aria-live="polite" id="count">{len(rows)} 篇</output></div>
<p id="empty" hidden>没有匹配的页面，试试缩短关键词或清空筛选。</p><table><thead><tr><th>案例</th><th>读这一页可以思考什么</th><th>相关主题</th></tr></thead><tbody>
{chr(10).join(rows)}</tbody></table>
<footer><a href="../index.html">返回总览</a><a href="#library">回到筛选 ↑</a><span>PIXEL SHIFT · 01</span></footer></main>
<script>
const el=id=>document.getElementById(id), q=el('q'), group=el('group'), topic=el('topic'), rows=Array.from(document.querySelectorAll('tbody tr'));
function filter(){{
 const words=q.value.trim().toLowerCase().split(/\\s+/);
 let visible=0;
 for(const row of rows){{
  const text=(row.dataset.key+' '+row.textContent).toLowerCase();
  row.hidden=!!((group.value&&row.dataset.g!==group.value)||!row.dataset.t.includes(topic.value)||!words.every(t=>text.includes(t)));
  if(!row.hidden)visible++;
 }}
 el('count').textContent=visible+' / '+rows.length+' 篇';
 el('empty').hidden=visible!==0;
}}
q.addEventListener('input',filter);group.addEventListener('change',filter);topic.addEventListener('change',filter);
el('reset').addEventListener('click',()=>{{q.value=group.value=topic.value='';filter();q.focus()}});
filter();
</script></body></html>"""
    (RESEARCH/"index.html").write_text(page, encoding="utf-8")
    print(dict(counter),f"total={len(rows)} references={len(refs)}")

class Links(HTMLParser):
    def __init__(self):
        super().__init__()
        self.ids=set()
        self.links=[]
        self.errors=[]
        self.counts=Counter()
    def handle_starttag(self,tag,attrs):
        self.counts[tag]+=1
        values=dict(attrs)
        if "id" in values:
            if values["id"] in self.ids:
                self.errors.append("Duplicate id "+values["id"])
            self.ids.add(values["id"])
        for attr in ("href","src"):
            if attr in values and values[attr]:
                self.links.append(values[attr])
def check():
    pages={}
    errors=[]
    for path in ROOT.rglob("*.html"):
        parser=Links()
        content=path.read_text(encoding="utf-8-sig")
        parser.feed(content)
        parser.close()
        if parser.counts["h1"]!=1 or not parser.counts["title"] or "\ufffd" in content:
            errors.append(str(path)+" bad heading/title/encoding")
        errors.extend(f"{path} {err}" for err in parser.errors)
        pages[path.resolve()]=parser
    external=set()
    internal=0
    for path, page in pages.items():
        for url in page.links:
            parts=urlsplit(url)
            if parts.scheme in ("http","https"):
                external.add(url)
                continue
            if parts.scheme in ("data","mailto"):
                continue
            dest=(path.parent/unquote(parts.path)).resolve() if parts.path else path
            if not dest.exists():
                errors.append(f"{path.relative_to(ROOT)} -> {url}")
            elif parts.fragment and dest in pages and unquote(parts.fragment) not in pages[dest].ids:
                errors.append(f"{path.relative_to(ROOT)} anchor -> {url}")
            internal+=1
    reachable=set()
    queue=[ROOT/"index.html"]
    while queue:
        path=queue.pop()
        if path in reachable or path not in pages:
            continue
        reachable.add(path)
        for link in pages[path].links:
            p=urlsplit(link)
            if not p.scheme and p.path.endswith(".html"):
                queue.append((path.parent/unquote(p.path)).resolve())
    errors.extend("Unreachable "+str(path.relative_to(ROOT)) for path in pages.keys()-reachable)
    print(f"{len(pages)} pages, {internal} local links, {len(external)} external addresses, {len(errors)} errors")
    print("\n".join(errors[:60]))
    return 1 if errors else 0

if __name__=="__main__":
    if "--check" in sys.argv:
        raise SystemExit(check())
    make_index()
