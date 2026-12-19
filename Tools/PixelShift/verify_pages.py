"""Exercise the offline handbook in headless Edge. Install Playwright in Saved/PixelShift/PageTools or the current environment."""
from argparse import ArgumentParser
from pathlib import Path
import re
import sys
import traceback

project = Path(__file__).resolve().parents[2]
site = project / 'Docs/PixelShift'
work = project / 'Saved/PixelShift'
out = work / 'PageChecks'
sys.path.insert(0, str(work / 'PageTools'))
from playwright.sync_api import Error as PlaywrightError, sync_playwright


def check_preview(page):
    """Match the actual edit list and chapter offsets, including the endless ending."""
    assert (site / '05-qa/img/preview.mp4').is_file(), 'Missing preview.mp4'
    page.wait_for_function("""() => {
        const v=document.querySelector('#clip');
        return v.readyState>=1 && v.videoWidth===1600 && v.videoHeight===900 && v.duration>15;
    }""")
    assert page.evaluate("""async()=>{
        const v=document.querySelector('#clip'), list=JSON.parse(document.querySelector('#edits').textContent);
        const poster=new Image();poster.src=v.poster;await poster.decode();
        v.muted=true;
        let frame=0;
        for(const cut of list){
            if(cut.timeline!==frame || !Number.isInteger(cut.start) || !Number.isInteger(cut.end) ||
                    cut.start<0 || cut.end<=cut.start)return false;
            frame+=cut.end-cut.start;
        }
        const chapters=[...document.querySelectorAll('#chapters button')].map(b=>Number(b.dataset.cut));
        return poster.naturalWidth>=1280 && Math.abs(v.duration-frame/60)<.03 &&
            chapters.length===5 && chapters[0]===0 && list[chapters.at(-1)]?.section==='Endless' &&
            chapters.every((n,i)=>list[n] && (!i || n>chapters[i-1]));
    }"""), 'Preview timeline, chapters, duration or poster mismatch'
    for i in [4,1,3,2,0]:
        page.locator('#chapters button').nth(i).click()
        page.wait_for_function("""i=>{
            const v=document.querySelector('#clip'),b=document.querySelectorAll('#chapters button')[i];
            const pos=JSON.parse(document.querySelector('#edits').textContent)[Number(b.dataset.cut)].timeline/60;
            return !v.paused && !v.seeking && v.readyState>=2 && v.currentTime>=pos &&
                v.currentTime<pos+1.5 && b.getAttribute('aria-current')==='step' &&
                document.querySelectorAll('#chapters button[aria-current]').length===1;
        }""",arg=i)
        page.eval_on_selector('#clip','e=>e.pause()')


TOOLS = ('赤隼', '双曜', '潮汐')
OPENINGS = [5, 6, 7]
# These two dictionaries refer to the original I/J evidence archived in pressure.html.
SPECIALS = {8: '贯穿弹', 9: '弹跳金币', 10: '持久风暴'}
SUPPORT = {17: '旋转护刃', 18: '火焰脚印', 19: '弱点落雷', 20: '支援机'}
PERK_METRICS = [f'{effect}_{field}' for effect in ('orbit','trail','thunder','drone')
                for field in ('hits','damage')]
BOSSES = {5: 11600, 10: 17600, 15: 26400}
# Non-boss counts. Boss rooms include two initial guards and two full reinforcements.
WAVES = [(12,15), (18,18), (18,24), (21,24), (2,9,9),
         (24,27), (24,27), (27,30), (27,30), (2,12,15),
         (30,33), (33,36), (33,36), (36,39), (2,18,21)]
ENEMIES = [sum(wave) for wave in WAVES]


def check_level(page):
    assert page.locator('#campaign button[data-room]').count()==len(ENEMIES)
    assert page.is_disabled('#prev')
    bosses = ('退货总机','重压机','终班监工')
    for room,n in enumerate(ENEMIES,1):
        button=f'#campaign button[data-room="{room-1}"]'
        page.click(button)
        assert page.get_attribute(button,'aria-pressed')=='true'
        assert page.inner_text('#zone').startswith(f'第 {room} 关')
        batches=page.locator('#groups .batch')
        assert batches.count()==len(WAVES[room-1])
        for index,expected in enumerate(WAVES[room-1]):
            text=batches.nth(index).inner_text()
            assert f'{expected} 只' in text and sum(map(int,re.findall(r'× (\d+)',text)))==expected
        assert page.inner_text('#hostiles').endswith(f' {n} 只')
        assert page.locator('#obstacles rect').count() == (2,3,3,2,2,3,3,2,3,2,3,2,3,3,2)[room-1]
        assert '保留生命、护盾、余弹与换弹进度' in page.inner_text('#recovery')
        assert abs(float(re.search(r'×([\d.]+)',page.inner_text('#scales'))[1])-(1+.025*(room-1)))<.0001
        if room in (10,15):
            assert ('横扫' if room==10 else '冲击环') in page.inner_text('#advice')
        challenge=page.inner_text('#redNote')
        assert ('+300' in challenge)==(room>1) and ('再加 200' in challenge)==(room==3)
        if room in BOSSES:
            assert f'{bosses[room//5-1]} {BOSSES[room]:,} 生命' in page.inner_text('#hostiles')
            assert '三阶段' in page.inner_text('#region')
            assert ('Enter' if room==15 else '重抽次数加一') in page.inner_text('#recovery')
        else:
            assert '两波' in page.inner_text('#region')
    for i,tool in enumerate(TOOLS):
        page.locator('#weapons button').nth(i).click()
        assert page.inner_text('#tip').startswith(tool)
    page.click('#next')
    assert '无尽 · 第 1 波' in page.inner_text('#zone')
    page.click('#prev')
    assert '第 15 关' in page.inner_text('#zone')
    last=(0,0)
    for wave in (1,4,6,7,8,20,32,999):
        page.fill('#wave',str(wave))
        page.click('#endbutton')
        assert page.get_attribute('#endbutton','aria-pressed')=='true'
        assert f'无尽 · 第 {wave} 波' in page.inner_text('#zone')
        expected=min(48,27+wave*3)
        assert page.inner_text('#hostiles')==f'共 {expected} 只'
        assert sum(map(int,re.findall(r'× (\d+)',page.inner_text('#groups'))))==expected
        assert page.locator('#groups .batch').count()==1 and '保留生命、护盾、余弹与换弹进度' in page.inner_text('#recovery')
        assert not page.inner_text('#redNote')
        scales=[float(x) for x in re.findall(r'×([\d.]+)',page.inner_text('#scales'))]
        assert len(scales)==2 and all(a>b for a,b in zip(scales,last)), (wave,scales,last)
        assert abs(scales[0]-(1.35+.12*wave+.012*wave*wave))<.002 and abs(scales[1]-(1.22+.035*wave))<.0001
        last=scales
    assert page.is_disabled('#next')
    page.click('[data-pick="0"]')
    assert page.is_disabled('#prev') and page.get_attribute('#endbutton','aria-pressed')=='false'
    assert '4 只选弹道' in page.inner_text('#recovery') and '8 只选流派' in page.inner_text('#recovery')


def check_story(page):
    lines=page.locator('#story .story-log li')
    assert lines.count()==8 and lines.evaluate_all('a=>a.map(e=>+e.dataset.page)')==list(range(1,9))
    assert lines.locator('b').all_inner_texts()==['瑟瑞斯','安卡希雅']*4
    assert all(text.strip() for text in lines.locator('p').all_text_contents())
    assert '返回主菜单' in page.inner_text('#replay')
    assert '成交，开始测试' in page.inner_text('#replay + article')
    assert page.locator('#vrReport + p + .table-wrap tbody tr').count()==3
    assert not page.locator('#firstSave').evaluate('e=>e.open')
    page.click('#firstSave summary')
    assert 'PixelShiftFirstVisit' in page.inner_text('#firstSave')
    page.click('#firstSave summary')


def check_draft(page):
    cards=page.locator('#draftCards button')

    def ids():
        return cards.evaluate_all('buttons=>buttons.map(b=>Number(b.dataset.id))')

    library=page.locator('article[id^="card-"]')
    assert library.count()==31
    assert set(library.evaluate_all('a=>a.map(el=>el.id)'))=={f'card-{k}' for k in range(31)}
    rows=page.locator('#buffTable tbody tr')
    assert rows.count()==31 and page.locator('#buffTable [data-cap="1"]').count()==6
    assert rows.evaluate_all('nodes=>nodes.map(n=>Number(n.dataset.id))')==list(range(31))
    assert page.locator('#qualityOdds tbody tr').evaluate_all(
        'rows=>rows.map(row=>Array.from(row.cells).map(c=>c.textContent))'
    )==[['青铜','60%','+1'],['白银','30%','+2'],['黄金','10%','+3']]
    # The hands-on draft exercises below retain the original 28-card rules.
    assert not page.locator('#draftSpecial').count()
    builds=[19,10,20]
    openings=[5,6,7]
    limits={5:10,6:10,8:5,9:5,10:5,16:6,17:5,19:5,20:10,21:3,22:3,23:4,24:5,25:3,26:3,27:3}
    for seed,third in enumerate([7,8,8,9,9],710000):
        page.fill('#draftSeed',str(seed))
        page.press('#draftSeed','Tab')
        assert ids()==[5,6,third]
    page.fill('#draftSeed','710000')
    page.press('#draftSeed','Tab')
    for i,tool in enumerate(TOOLS):
        page.select_option('#draftTool',str(i))
        assert ids()==openings and page.is_disabled('#draftAgain')
        assert tool in page.inner_text('#stageName')
        assert cards.locator('b').all_inner_texts()==['分叉弹','大号弹','追踪弹']
        tracking=cards.last.inner_text()
        assert '70%' in tracking
        if i==2:
            assert '水龙卷' in cards.first.inner_text() and '主风' in tracking
        cards.nth(i).click()
        assert ids()==builds and page.is_disabled('#draftAgain')
        assert '选流派' in page.inner_text('#stageName') and '12 只' in page.inner_text('#stageName')
        cards.nth(i).click()
        initial=ids()
        assert initial==[[19,15,6],[10,15,6],[20,15,8]][i], initial
        assert not page.is_disabled('#draftAgain')
        page.click('#draftAgain')
        rerolled=ids()
        assert rerolled==[14,8+i,2], rerolled
        assert len(set(initial+rerolled))==6 and page.is_disabled('#draftAgain')
        page.click('#draftReset')
        cards.nth(i).click()
        assert ids()==builds
        cards.nth(i).click()
        assert ids()==initial, 'Same seed and first card must reproduce the offer'
        page.click('#draftAgain')
        assert ids()==rerolled
        picked=[openings[i],builds[i]]
        for room in range(1,15):
            assert f'第 {room} 关结束' in page.inner_text('#stageName')
            offered=ids()
            assert len(set(offered))==3 and all(0<=k<28 for k in offered)
            assert all(picked.count(k)<limits.get(k,100 if k in (3,11,13,14,15,18) else 1) for k in offered)
            if room==1:
                assert not set(offered).intersection({16,17,18,19,20,27})
            if room in BOSSES:
                assert not page.is_disabled('#draftAgain')
            pick=next((k for k in ids() if k not in picked),ids()[0])
            page.click(f'#draftCards button[data-id="{pick}"]')
            picked.append(pick)
        assert '已选 16 次' in page.inner_text('#draftCount')
        assert not ids() and '第 15 关胜利' in page.inner_text('#stageName')
        assert page.is_visible('#draftMore') and page.is_disabled('#draftAgain')
        held=page.inner_text('#draftHeld')
        page.click('#draftMore')
        assert held==page.inner_text('#draftHeld')
        for wave in range(1,7):
            assert f'无尽第 {wave} 波' in page.inner_text('#stageName') and len(set(ids()))==3
            pick=next((k for k in ids() if k not in picked),ids()[0])
            page.click(f'#draftCards button[data-id="{pick}"]')
            picked.append(pick)
        entries=page.locator('#draftHeld span').all_inner_texts()
        assert len(entries)==len(set(picked))
        assert '已选 22 次' in page.inner_text('#draftCount')
        assert f'持有 {len(entries)} / 28 种' in page.inner_text('#draftCount')
        assert '×' in page.inner_text('#draftHeld')
        assert sum(int(s.rsplit(' × ',1)[-1]) if ' × ' in s else 1 for s in entries)==22
    for seed,start in [(710000,k) for k in openings]+[(710001,8),(710003,9)]:
        page.fill('#draftSeed',str(seed))
        page.press('#draftSeed','Tab')
        page.click(f'#bossPractice [data-boss-opening="{start}"]')
        assert '第 5 关结束' in page.inner_text('#stageName')
        assert '第二种弹道' in page.inner_text('#draftMessage')
        before=ids()
        assert len(set(before)&set(range(5,10)))==1 and start not in before
        assert not page.is_disabled('#draftAgain')
        page.click('#draftAgain')
        assert not set(before)&set(ids()) and '常规牌池' in page.inner_text('#draftMessage')
    for seed,new_card in [(710001,21),(710002,25),(710003,26),(710008,27)]:
        page.fill('#draftSeed',str(seed))
        page.press('#draftSeed','Tab')
        for key in [6,19]:
            page.click(f'#draftCards [data-id="{key}"]')
        if seed==710008:
            page.click('#draftCards [data-id="19"]')
            assert ids()==[27,23,26]
        assert new_card in ids()
    page.click('#stackMax')
    assert '10 束' in page.inner_text('#stackShape') and '× 6' in page.inner_text('#stackShape')
    assert '6 片' in page.inner_text('#stackOrbit')
    assert all(term in page.inner_text('#stackTrail') for term in ('5 秒','2.13 米','54 点'))
    chain=page.locator('#stackHits li b')
    assert chain.count()==11 and chain.first.inner_text()=='32.5 点'
    page.check('#stackSeek')
    assert chain.first.inner_text()=='9.75 点'
    page.select_option('#stackTool',index=2)
    assert chain.first.inner_text()=='21 点' and '8.7 米' in page.inner_text('#stackDetail')
    page.click('#stackReset')
    assert not page.is_checked('#stackSeek') and chain.count()==3
    page.select_option('#stackTool',index=1)
    for rank in range(11):
        page.fill('#sHeavy',str(rank))
        page.fill('#sSplit',str(rank))
        scale=1+.75*rank
        assert page.inner_text('#stackShape').endswith(f'× {scale:g}')
        detail=page.inner_text('#stackDetail')
        assert f'模型的 {4*scale:g} 倍' in detail and f'为 {16*scale:g} 倍' in detail
        assert chain.first.inner_text()==('156.25 点' if rank else '125 点')
        angles=page.locator('#forkLines g[data-angle]').evaluate_all('a=>a.map(n=>+n.dataset.angle)')
        assert len(set(angles))==len(angles)==rank+1 and set(angles)=={-x for x in angles}
        assert angles[0]==(-7 if rank%2 else 0)
        if rank<=3:
            assert sorted(angles)==[[0],[-7,7],[-14,0,14],[-21,-7,7,21]][rank]
    for index in (0,2):
        page.select_option('#stackTool',index=index)
        assert page.inner_text('#stackShape').endswith('× 6')
    page.click('#stackReset')
    check_routes(page)


def check_routes(page):
    # Check each recommended loadout and both sides of its range limit in 5 cm increments.
    routes=[
        (16,1,710021,[6,20,20,16],105,'未命中','38 点',110),
        (17,2,710000,[6,20,20,17],145,'未命中','22 点',155),
        (18,0,710001,[6,20,20,18],200,'13 点','16.25 点',245),
        (19,2,710085,[7,19,19,1],1000,'24 点 / 0.8 秒','24 点 / 0.624 秒',1200),
        (20,1,710007,[5,20,20,1],1250,'28 点 / 1.05 秒','28 点 / 0.819 秒',1460),
        (10,0,710006,[6,10,10,18],540,'13 点','26 点',600)]
    names={16:'旋转护刃',17:'火焰脚印',18:'弱点落雷',19:'支援机',20:'自动炮台',10:'连锁闪电',1:'快速连射'}
    assert page.locator('#routeTabs button').count()==len(routes)
    for route,tool,seed,picks,cm,before,after,inside in routes:
        page.click(f'#routeTabs button[data-route="{route}"]')
        assert page.get_attribute('#routeTabs [aria-pressed="true"]','data-route')==str(route)
        assert not page.is_checked('#routeWall') and page.input_value('#routeRange')==str(cm)
        assert page.get_attribute('#routeRange','aria-valuetext')==page.inner_text('#routeMeters')==f'{cm/100:.2f} 米'
        assert (page.inner_text('#beforePair'),page.inner_text('#afterPair'))==(before,after)
        page.check('#routeWall')
        assert page.inner_text('#beforePair')==page.inner_text('#afterPair')=='被挡住'
        page.uncheck('#routeWall')
        page.fill('#routeRange',str(inside))
        assert page.inner_text('#afterPair')==after
        page.focus('#routeRange')
        page.keyboard.press('ArrowRight')
        assert page.input_value('#routeRange')==str(inside+5)
        assert page.inner_text('#beforePair')==page.inner_text('#afterPair')=='未命中'
        if route==20:
            page.fill('#routeRange','3000')
            assert page.inner_text('#afterPair')=='未命中'
            page.check('#routeBoss')
            assert (page.inner_text('#beforePair'),page.inner_text('#afterPair'))==(before,after)
            assert '不触发弱点' in page.inner_text('#routeWhy')
            page.check('#routeWall')
            assert page.inner_text('#afterPair')=='被挡住' and '14.6 米' in page.inner_text('#routeWhy')
            page.uncheck('#routeWall')
            assert page.inner_text('#afterPair')==after
        else:
            assert page.is_hidden('#routeBoss')
        page.click('#routeStart')
        assert page.input_value('#draftTool')==str(tool) and page.input_value('#draftSeed')==str(seed)
        for n,pick in enumerate(picks,1):
            assert f'第 {n} / 4 步' in page.inner_text('#draftGuide')
            card=page.locator(f'#draftCards button[data-id="{pick}"]')
            assert card.count()==1 and card.locator('b').inner_text().split(' · ')[0] in page.inner_text('#draftGuide')
            card.click()
        assert '四步完成' in page.inner_text('#draftGuide')
        assert page.locator('#draftHeld span').first.inner_text()==names[picks[-1]]
        assert '第 3 关结束' in page.inner_text('#stageName')
    page.click('#routeStart')
    page.locator('#draftCards button').last.click()
    assert page.is_hidden('#draftGuide')


def check_budget(page):
    assert page.input_value('#rateGun')=='1'
    first=page.locator('#rateTable tr').first
    for i,(tool,cap,base,boosted) in enumerate([
            ('赤隼',18,'139.95','413.96'),('双曜',2,'140.45','446.47'),('潮汐',6,'60.54','176.26')]):
        page.select_option('#rateGun',str(i))
        for button,count,dps in [('rateStart',cap,base),('rateAll',3*cap,boosted)]:
            page.click('#'+button)
            cells=first.locator('td').all_inner_texts()
            assert cells[:2]==[tool,f'{count} 发'] and cells[-1]==dps+' 点',cells
            assert page.locator('#ramp b').count()==4
    def payout():
        return [page.inner_text('#'+k) for k in ('lifePaid','thornPaid','orbsPaid','freezePaid')]
    assert payout()==['1.25 点','36 点','3.84 颗，折合 19.2 点盾','26.26%']
    for key in ('leech','spike','orb','frost'):
        page.fill('#'+key,'3')
    page.fill('#loss','401')
    assert payout()==['6 点','108 点','7.68 颗，折合 38.4 点盾','51.60%']
    for key in ('loss','wound','killsP','tries'):
        page.fill('#'+key,'0')
    assert payout()==['0 点','0 点','0 颗，折合 0 点盾','0.00%']
    # Expected totals include the challenge enemy only in completed fights.
    assert page.is_disabled('#firstRed')
    for rush,red_first,kills,hp,score in [
            (False,False,732,228118,79200), (True,False,746,234768,84800),
            (True,True,746,234768,85000)]:
        page.set_checked('#rush',rush)
        if rush:
            page.set_checked('#firstRed',red_first)
        assert page.inner_text('#budgetScore')==f'通关 {score:,} 分'
        reward=14*300*int(rush)+200*int(red_first)
        assert page.inner_text('#ledger').endswith(f'挑战奖励 {reward:,}')
        assert f'{hp:,} 点生命' in page.inner_text('#pressure')
        assert f'非首领敌人 {kills} 只' in page.inner_text('#pressure')
        assert page.inner_text('#dur')==f'{hp/150/60:.1f} 分钟'
        assert page.locator('#split .cost').count()==len(ENEMIES)
        assert page.locator('#split .chief').count()==len(BOSSES)
    page.uncheck('#rush')
    assert page.is_disabled('#firstRed') and not page.is_checked('#firstRed')
    page.click('#reset')
    assert not page.is_checked('#rush') and page.inner_text('#budgetScore')=='通关 79,200 分'
    for rate in (100,150,200,250):
        page.click(f'#budget [data-baseline="{rate}"]')
        assert page.input_value('#v')==str(rate)
        assert page.inner_text('#dur')==f'{228118/rate/60:.1f} 分钟'
    page.focus('#v')
    page.keyboard.press('Home')
    assert page.inner_text('#dur')=='76.0 分钟'
    page.click('#reset')
    assert page.input_value('#v')=='150'
    for hp,guard,med,shield in [(111,0,(9,15),(0,18)),(58,60,(24,0),(18,0)),(120,60,(0,0),(0,0))]:
        page.click(f'#supplyLab [data-hp="{hp}"]')
        assert page.input_value('#supplyHP')==str(hp) and page.input_value('#supplyGuard')==str(guard)
        for key,expected in [('#medical',med),('#shieldPack',shield)]:
            assert tuple(map(int,re.findall(r'\+(\d+)',page.inner_text(key))))==expected
    assert '不自动领取' in page.inner_text('#supplyDetail')
    page.fill('#supplyGuard','0')
    assert '护盾 +18' in page.inner_text('#medical') and '护盾 +18' in page.inner_text('#shieldPack')
    page.fill('#supplyHP','70')
    assert '生命 +24' in page.inner_text('#medical')


def check_risk_gap(page):
    for tool in ('falcon','gemini','tide','all'):
        page.click(f'#weapons [data-choice="{tool}"]')
        assert page.get_attribute('#weapons [aria-pressed="true"]','data-choice')==tool
        shown=page.locator('#routes [data-tool]:visible').evaluate_all('rows=>rows.map(r=>r.dataset.tool)')
        assert len(shown)==(15 if tool=='all' else 5)
        assert tool=='all' or set(shown)=={tool}

    def upload(data):
        page.set_input_files('#sourceFile',{'name':'Lineup.csv','mimeType':'text/csv','buffer':data})
        page.wait_for_function("""()=>/^(已核对|未生成对照)/.test(document.querySelector('#status').textContent)""")
        return page.inner_text('#status')

    # Exercise all four profiles in a clean checkout, even if the local simulation output is absent.
    header=page.evaluate("() => columns.join(',')")
    fields=header.split(',')
    extended=bool(set(fields).intersection(PERK_METRICS))
    assert len(set(fields))==len(fields)==(108 if extended else 100)
    if extended:
        assert set(PERK_METRICS).issubset(fields)
    rows=[header]
    profiles=[('falcon_weakpoints',8),('retarget',8),('gemini',9),('tide',10)]
    for profile,(strategy,special) in enumerate(profiles):
        for seed in range(710001,710001+96*37,37):
            for opening in OPENINGS:
                for request in (-1,special):
                    row=dict(strategy=strategy,seed=seed,requested_special=request,opening=opening,
                             first_card=11,second_card=request if request>=0 else 3,third_card=14,
                             zone=15,won=1,kills=3,boss_kills=3,seconds=60,damage=100,
                             first_hit_time=.25,first_kill_time=.5,arc_hits=2,arc_damage=10)
                    if extended and request<0:
                        row['second_card']=17+profile
                        row[PERK_METRICS[2*profile]]=1
                        row[PERK_METRICS[2*profile+1]]=[38,22,13,24][profile]
                    rows.append(','.join(str(row.get(field,0)) for field in fields))
    status=upload('\r\n'.join(rows).encode('utf-8-sig'))
    assert '已核对 2,304 局、1,152 对' in status,status
    version=re.search(r'Direct[A-Z]+',status)
    assert version,status
    articles=page.locator('#comparison article')
    assert articles.count()==4
    for article in articles.all():
        after=[s.split('→')[-1].strip() for s in article.locator('p').all_text_contents() if '→' in s]
        assert after[:17]==['288','288','0','0','0 / 288','0.250','0.500','288','0.00','288','0.00',
                            '288 / 288','2','10.00%','0 / 0','无数据','无数据'],after
    if page.is_hidden('#pairProfile'):
        page.click('#pairReview > summary')
    assert page.locator('#pairSeed option').count()==96
    assert page.locator('#pairProfile option').count()==len(profiles)
    for profile,(_,special) in enumerate(profiles):
        page.select_option('#pairProfile',str(profile))
        page.select_option('#pairSeed',index=95-profile)
        pairs=page.locator('#pairRows li').all_inner_texts()
        assert len(pairs)==3
        for opening,pair in zip(('分叉弹','大号弹','追踪弹'),pairs):
            assert opening in pair and SPECIALS[special] in pair and 'undefined' not in pair,pair
            if extended:
                assert SUPPORT[17+profile] in pair,pair
    for failure in (['wrong,columns'],rows[:-1],rows[:-2]+rows[-4:-2],[header,rows[1]+',extra']):
        assert '未生成对照' in upload('\n'.join(failure).encode())
        assert not articles.count() and page.is_hidden('#pairReview')
    for key,value in [('slow_hits','1'),('second_card','9'),('first_kill_time','0.1')]:
        invalid=rows[1].split(',')
        invalid[fields.index(key)]=value
        assert '第 2 行' in upload((header+'\n'+','.join(invalid)).encode()),key
    baseline=work/version.group()/'Lineup.csv'
    if baseline.is_file():
        status=upload(baseline.read_bytes())
        assert '已核对 2,304 局、1,152 对' in status,status
        readings=[s for s in articles.locator('p').all_text_contents() if '→' in s]
        assert len(readings)>=68
        for reading in readings:
            before,after=reading.split('→')
            assert before.strip().split('　')[-1]==after.strip(),reading
    page.click('#reset')
    assert page.is_hidden('#reset') and not page.input_value('#sourceFile') and not articles.count()
    assert page.is_hidden('#pairReview') and not page.locator('#pairRows li').count()


def check_vortex(page):
    # PixelShift.Direct.VortexScreen scenarios. Distances shown in metres, SVG in centimetres.
    scenes=[('front',105,980,555,True,False),('near',105,740,555,True,True),
            ('clear',340,980,855,False,True),('wall',105,980,855,False,True),
            ('edge',340,1330,1100,False,True)]
    assert page.locator('#vortexLab #vScenes button').count()==len(scenes)
    for scene,offset,distance,stop,front,rear in scenes:
        page.click(f'#vScenes [data-scene="{scene}"]')
        active=page.locator('#vScenes [aria-pressed="true"]')
        assert active.count()==1 and active.get_attribute('data-scene')==scene
        assert page.input_value('#vHeavy')==('1' if scene=='edge' else '0')
        assert page.is_checked('#vCover')==(scene=='wall')
        for slider,value in (('#vOffset',offset),('#vDistance',distance)):
            assert page.input_value(slider)==str(value)
            assert page.get_attribute(slider,'aria-valuetext')==page.inner_text(slider+'Text')==f'{value/100:.2f} 米'
        for target,hit in (('#vFrontHit',front),('#vRearHit',rear)):
            assert page.get_attribute(target,'data-hit')==str(hit).lower()
            assert page.inner_text(target)==('命中' if hit else '未命中')
        assert page.inner_text('#vStop')==f'{stop/100:.2f} 米'
        assert page.inner_text('#vStop') in page.get_attribute('#vMap','aria-label')
        assert page.get_attribute('#vEye','cx')==page.get_attribute('#vArea','cx')==str(stop)
        assert stop-int(page.get_attribute('#vBrake','x1'))==(35 if scene=='edge' else 60)
    # The 13.30 m target is outside the ordinary rim, even though the eye stops at the same limit.
    page.fill('#vHeavy','0')
    assert page.get_attribute('#vArea','r')=='145' and page.inner_text('#vStop')=='11.00 米'
    assert page.inner_text('#vRearHit')=='未命中'
    page.fill('#vHeavy','1')
    assert page.get_attribute('#vArea','r')=='217.5' and page.inner_text('#vRearHit')=='命中'
    page.focus('#vDistance')
    page.keyboard.press('End')
    assert page.inner_text('#vRearHit')=='未命中' and not active.count()
    page.fill('#vHeavy','10')
    # At maximum size the front target catches the vortex on its very first step.
    assert page.get_attribute('#vArea','r')=='870' and page.inner_text('#vStop')=='0.75 米'
    assert page.inner_text('#vFrontHit')=='命中' and page.inner_text('#vRearHit')=='未命中'
    page.click('#vScenes [data-scene="front"]')
    page.check('#vCover')
    assert active.get_attribute('data-scene')=='wall' and page.get_attribute('#vWall','visibility')=='visible'
    page.uncheck('#vCover')
    page.focus('#vOffset')
    page.keyboard.press('End')
    assert active.get_attribute('data-scene')=='clear' and page.inner_text('#vRearHit')=='命中'


def check_reload(page):
    # Each case has its own flight, target and reload timeline.
    targets={'left':'85 点','empty':'85 点','wall':'210 点','single':'110 点','weak':'93.1 点',
             'last':'110 点','bounce':'85 点 / 147.5 点','tide':'已经消散','tracking':'已经消散','dry':'已经消散'}
    assert page.locator('#case option').count()==len(targets)
    for key,result in targets.items():
        page.select_option('#case',key)
        water=key in ('tide','tracking','dry')
        for fast in (True,False):
            page.set_checked('#fast',fast)
            page.focus('#distance')
            page.keyboard.press('End')
            assert page.input_value('#distance')==('11' if water else '28')
            assert page.inner_text('#setup') and 'NaN' not in page.inner_text('body')
            page.focus('#scrub')
            page.keyboard.press('End')
            assert page.inner_text('#status')=='已补满' and page.inner_text('#percent')=='100%'
            assert page.inner_text('#target')==result,(key,result,page.inner_text('#target'))
            if water:
                assert page.inner_text('#count')=='6 / 6'
    page.select_option('#case','tide')
    page.focus('#distance')
    page.keyboard.press('Home')
    page.click('#next')
    assert page.input_value('#scrub')=='60' and page.inner_text('#status')=='换弹中'
    for state in ('触敌刹停','停在原地'):
        page.click('#next')
        assert page.inner_text('#target')==state
    page.click('#next')
    assert '36.4 点' in page.inner_text('#explain') and '43.6 点生命' in page.inner_text('#explain')
    assert page.inner_text('#status')=='换弹中'
    page.click('#reset')
    assert page.input_value('#case')=='left' and page.input_value('#scrub')=='0'
    page.click('#next')
    assert page.input_value('#scrub')=='60' and page.inner_text('#target')=='210 点'
    page.click('#previous')
    assert page.is_disabled('#previous')


def check_ui_style(page):
    cards=page.locator('[data-card]').evaluate_all('nodes=>nodes.map(n=>Number(n.dataset.card))')
    assert sorted(cards)==list(range(31)),cards
    inventory=page.locator('#inventory .slots button')
    assert inventory.count()==31
    names=inventory.all_inner_texts()
    assert len(set(names))==31 and {'贯穿弹','弹跳弹','召唤火力','召唤攻速','召唤跳弹'}.issubset(names)
    assert (set(SUPPORT.values()) | {'自动炮台'}).issubset(names)
    for card,sprite in ((8,'Pierce'),(9,'Bounce'),(20,'Turret'),(21,'Leech'),(22,'Frenzy'),
                        (23,'Magazine'),(24,'Haste'),(25,'Thorns'),(26,'ShieldOrb'),(27,'Frost'),
                        (28,'SummonPower'),(29,'SummonHaste'),(30,'SummonBounce')):
        assert page.locator(f'[data-card="{card}"] [data-sprite="{sprite}"]').count()==1
    assert page.locator('#inventory .slots [data-sprite="Turret"]').count()==1
    guide=page.locator('#logic ~ dl.hit-guide')
    assert guide.locator('svg').count()==0
    assert guide.locator('.demo-key').all_inner_texts()==['26','43','14','63','63','60','38','38','22','13','24','28','36','13','20']
    assert guide.locator('.demo-key').evaluate_all('nodes=>new Set(nodes.map(el=>el.style.color)).size')==15
    assert page.locator('#starter tbody tr').evaluate_all(
        'rows=>rows.map(row=>Array.from(row.cells).slice(1,4).map(cell=>cell.textContent))'
    )==[['分叉弹','大号弹','追踪弹 / 贯穿弹 / 弹跳弹'],['支援机','连锁闪电','自动炮台']]
    assert page.locator('a[href="ui-crew.html"]').count()>0 and (site/'04-art/ui-crew.html').is_file()
    for i,name in enumerate(names):
        item=inventory.nth(i)
        item.focus()
        assert item.get_attribute('aria-pressed')=='true'
        assert page.locator('#inventory .slots [aria-pressed="true"]').count()==1
        assert page.inner_text('#inventory .readout b')==name
        lines=page.locator('#inventory .readout span').all_inner_texts()
        assert len(lines)==2 and all(s.strip() for s in lines)
    inventory.first.hover()
    assert page.inner_text('#inventory .readout b')==names[0]
    inventory.last.click()
    assert page.inner_text('#inventory .readout b')==names[-1]

    def check_tracking(active):
        note=page.inner_text('#preview-change span')
        assert note.strip() not in ('','undefined')
        if active:
            assert '70%' in note and (i!=2 or '主水龙卷' in note),note
        else:
            assert '70%' not in note,note

    page.check('#mono')
    assert 'grayscale' in page.eval_on_selector('#picker','el=>getComputedStyle(el).filter')
    page.uncheck('#mono')
    assert 'grayscale' not in page.eval_on_selector('#picker','el=>getComputedStyle(el).filter')

    effects=('has-split','has-heavy','has-homing')
    buttons=page.locator('#combos button')
    for i,tool in enumerate(TOOLS):
        page.locator('#loadout button').nth(i).click()
        for first,card in enumerate(OPENINGS):
            page.click(f'#picker [data-card="{card}"]')
            assert buttons.nth(first+1).is_disabled() and buttons.first.get_attribute('aria-pressed')=='true'
            assert tool in page.inner_text('#preview-change b')
            assert effects[first] in page.get_attribute('#path-demo','class')
            check_tracking(first==2)
            for second in range(3):
                if second==first:
                    continue
                buttons.nth(second+1).click()
                classes=page.get_attribute('#path-demo','class').split()
                assert {effects[first],effects[second]}==set(classes).intersection(effects)
                assert ('is-wind' in classes)==(i==2) and ('is-coin' in classes)==(i==1)
                assert '＋' in page.inner_text('#preview-change b')
                check_tracking(2 in (first,second))

    # A manual reload leaves target health unchanged. Only a live vortex keeps ticking.
    for i,(capacity,hit,duration) in enumerate([(18,26,'1.04'),(2,125,'1.08'),(6,56,'1.35')]):
        page.click(f'#practice [data-tool="{i}"]')
        assert page.inner_text('#demo-hp')=='300 / 300' and page.is_disabled('#demo-reload')
        page.click('#demo-fire')
        hp=300-hit
        assert page.inner_text('#demo-hp')==f'{hp} / 300'
        assert page.is_disabled('#demo-tick')==(i!=2)
        page.click('#demo-reload')
        assert page.inner_text('#demo-hp')==f'{hp} / 300'
        assert duration in page.inner_text('#demo-time') and page.is_disabled('#demo-fire')
        for tick in range(6 if i==2 else 5):
            page.click('#demo-tick')
            if i==2 and tick<4:
                hp=round(hp-36.4,1)
                assert page.inner_text('#demo-damage').endswith('−36.4')
            assert page.inner_text('#demo-hp')==f'{hp:g} / 300'
        assert page.is_disabled('#demo-tick') and page.is_disabled('#demo-reload')
        assert page.inner_text('#demo-weapon').endswith(f'{capacity} / {capacity}')
        if i==2:
            page.click('#demo-fire')
            page.click('#demo-tick')
            assert page.inner_text('#demo-hp')=='6 / 300'
            page.click('#demo-tick')
            assert page.inner_text('#demo-damage').endswith('−6') and page.is_disabled('#demo-tick')
            assert page.inner_text('#demo-hp')=='0 / 300' and page.is_disabled('#demo-fire')
        page.click('#demo-reset')
        assert page.inner_text('#demo-hp')=='300 / 300'
    page.click('#practice [data-tool="1"]')
    page.click('#demo-fire')
    page.click('#demo-fire')
    assert page.inner_text('#demo-reload-label')=='自动换弹'
    assert page.inner_text('#demo-hp')=='50 / 300'
    for _ in range(5):
        page.click('#demo-tick')
    page.click('#demo-fire')
    assert page.inner_text('#demo-hp')=='0 / 300' and page.inner_text('#demo-damage').endswith('−50')
    assert page.is_disabled('#demo-fire')


def check_feedback(page):
    # Verify the media files and readouts only. No play or listening judgement is implied.
    topics=page.locator('#topics button')
    assert topics.count()>=len(TOOLS)
    assert all(any(tool in title for title in topics.all_inner_texts()) for tool in TOOLS)
    for topic in topics.all():
        topic.click()
        assert topic.get_attribute('aria-pressed')=='true'
        frames=page.locator('#frames button')
        assert frames.count()>0
        for frame in frames.all():
            frame.click()
            assert frame.get_attribute('aria-pressed')=='true'
            source=page.inner_text('#source')
            assert topic.inner_text() in source and frame.inner_text() in source,source
            assert page.inner_text('#text').strip()
            assert page.evaluate("""async()=>{
                const img=document.getElementById('still');
                await img.decode();
                return img.src===document.getElementById('full').href && img.alt.trim().length>0
                    && img.naturalWidth>=1280 && img.naturalHeight>=720;
            }"""),source
    tracks=page.locator('#meter .track')
    assert tracks.count()>=17
    for track in tracks.all():
        label=track.locator('span').inner_text()
        reading=track.locator('output').inner_text()
        assert label.strip() and ('dB' in reading or reading=='无信号'),(label,reading)


def check_edge_pairs(page):
    """Compare all seven filters with both outcomes in each recorded pair."""
    if page.is_hidden('#edgeOutcome'):
        page.click('details:has(#edgeOutcome) > summary')
    assert page.is_visible('#edgeOutcome')
    archive=page.evaluate("""() => {
        const {edge}=JSON.parse(document.getElementById('model').textContent);
        return Object.fromEntries(Object.entries(edge).map(([name,pairs])=>[name,
            pairs.map(([a,b])=>[a.seed,a.opening,a.won,b.won,a.zone,b.zone])]));
    }""")
    versions=page.locator('#edgeVersion option').all_text_contents()
    assert versions and versions==list(archive)
    assert page.input_value('#edgeVersion')==versions[-1]
    assert page.is_disabled('#edgeVersion')==(len(versions)==1)
    for version,runs in archive.items():
        if len(versions)>1:
            page.select_option('#edgeVersion',version)
        gains={seed for seed,_,a,b,_,_ in runs if a<b}
        losses={seed for seed,_,a,b,_,_ in runs if a>b}
        conditions={key:set() for key in ('all','gain','loss','both','neither','third','mixed')}
        for seed,opening,a,b,room_a,room_b in runs:
            key=f'{seed}-{opening}'
            conditions['all'].add(key)
            conditions[('neither','gain','loss','both')[2*a+b]].add(key)
            if (room_a>3)!=(room_b>3):
                conditions['third'].add(key)
            if seed in gains and seed in losses:
                conditions['mixed'].add(key)
        assert len(conditions['all'])==len(runs)==144
        page.select_option('#edgeOutcome','all')
        for opening in [*OPENINGS,0]:
            page.select_option('#edgeOpening',str(opening))
            assert page.locator('#edgePick option').count()==(48 if opening else 144)
        page.select_option('#edgePick',index=0)
        assert page.is_disabled('#edgePrev') and not page.is_disabled('#edgeNext')
        page.click('#edgeNext')
        assert f'{version} · 第 2 / 144 对' in page.inner_text('#edgeStatus')
        page.click('#edgePrev')
        assert page.is_disabled('#edgePrev')
        page.select_option('#edgePick',index=143)
        assert page.is_disabled('#edgeNext')
        for outcome,expected in conditions.items():
            page.select_option('#edgeOutcome',outcome)
            actual=page.locator('#edgePick option').evaluate_all('opts=>opts.map(o=>o.value)')
            assert len(actual)==len(expected) and set(actual)==expected,(version,outcome)
            assert page.is_disabled('#edgePick')==(not expected)
            if expected:
                assert page.locator('#edgeCases td').count()==16
                assert not re.search('NaN|undefined|Infinity',page.inner_text('#edgeCases'))
            else:
                assert page.is_disabled('#edgePrev') and page.is_disabled('#edgeNext')
                assert '没有匹配' in page.inner_text('#edgeStatus')


def check_perk_trials(page):
    # One comparison holds five runs for the same weapon and seed.
    if page.is_hidden('#perkStrategy'):
        page.click('details:has(#perkStrategy) > summary')
    if page.is_hidden('#perkDamageRows'):
        page.click('details:has(#perkDamageRows) > summary')

    def read_summaries(size):
        read='rows=>rows.map(row=>[...row.cells].map(c=>c.textContent))'
        summaries=page.locator('#perkRows tr').evaluate_all(read)
        effects=page.locator('#perkDamageRows tr').evaluate_all(read)
        assert len(summaries)==len(effects)==4 and page.is_visible('#perkDamageRows')
        for row,values in zip(summaries,effects):
            assert len(row)==10 and len(values)==5 and row[0]==values[0] and int(row[1].split('/')[1])==size
            pairs=[v.replace(',','').split('→') for v in values[1:]]
            assert all(len(pair)==2 and all(re.fullmatch(r'\d+(?:\.\d+)?',s.strip()) for s in pair)
                       for pair in pairs),values
            assert int(pairs[0][1])==int(row[2]),values
            for active,hits,damage,average in zip(*pairs):
                assert 0<=int(active)<=min(size,int(hits)) and float(damage)>=0,values
                # Both total and mean are independently rounded to one decimal.
                assert abs(float(damage)/size-float(average))<=.05+.05/size+1e-9,values
        return summaries

    versions=page.locator('#perkVersion option').all_inner_texts()
    assert versions and page.input_value('#perkVersion')==versions[-1]
    assert page.locator('#perkStrategy option').all_inner_texts()==list(SUPPORT.values())
    assert page.is_disabled('#perkVersion')==(len(versions)==1)
    for version in versions:
        if len(versions)>1:
            page.select_option('#perkVersion',version)
        assert page.locator('#perkRows tr').count()==4
        assert version in page.inner_text('#perkGroup')
        for weapon in range(3):
            page.select_option('#perkTool',str(weapon))
            assert page.locator('#perkPick option').count()==48
            read_summaries(48)
            for opening in OPENINGS:
                page.select_option('#perkOpening',str(opening))
                assert page.locator('#perkPick option').count()==16
                assert page.locator('#perkCases tr').count()==5
                read_summaries(16)
                assert all(TOOLS[weapon] in value for value in page.locator('#perkPick option').all_text_contents())
            page.select_option('#perkOpening','0')
        page.select_option('#perkTool','-1')
        summaries=read_summaries(144)
        for i,row in enumerate(summaries):
            acquired,total=map(int,row[1].split('/'))
            assert row[0]==SUPPORT[17+i] and total==144
            assert acquired==int(row[2])+int(row[3])
            wins=list(map(int,row[6].split('→')))
            assert wins[1]-wins[0]==int(row[7])-int(row[8])
            page.select_option('#perkStrategy',index=i)
            assert page.inner_text('#perkCases strong')==row[0]
            for outcome,n in [('gain',int(row[7])),('loss',int(row[8])),('active',int(row[2])),
                              ('quiet',int(row[3])),('absent',total-acquired),('timeout',int(row[9])),('all',total)]:
                page.select_option('#perkOutcome',outcome)
                assert page.locator('#perkPick option').count()==n,(version,row[0],outcome,n)
                assert page.is_disabled('#perkPick')==(n==0)
                if n:
                    assert page.locator('#perkCases td').count()==50
                    assert not re.search('NaN|undefined|Infinity',page.inner_text('#perkCases'))
                else:
                    assert page.is_disabled('#perkPrev') and page.is_disabled('#perkNext')
                    assert '没有匹配' in page.inner_text('#perkStatus')
    page.click('#perkReset')
    assert page.is_disabled('#perkPrev') and page.input_value('#perkTool')=='-1'
    assert page.input_value('#perkOpening')=='0' and page.input_value('#perkOutcome')=='all'
    first=page.input_value('#perkPick')
    page.click('#perkNext')
    assert page.input_value('#perkPick')!=first
    page.click('#perkPrev')
    assert page.input_value('#perkPick')==first


def check_pressure(page):
    rounds=page.get_attribute('meta[name="pressure-rounds"]','content').split(',')
    assert len(rounds)==2 and page.locator('#legend b').all_inner_texts()==rounds
    prior=page.get_attribute('meta[name="pressure-prior"]','content')
    if prior:
        assert page.is_visible('#period') and page.input_value('#period')=='latest'
        sections=page.locator('#summaryRows,#stageProfile,#timingInfo,#verdict,#evidence')
        current=sections.all_text_contents()
        measured=set(page.locator('#perkVersion option').all_text_contents())
        for period,labels in [('previous',[prior,rounds[0]]),('latest',rounds)]:
            page.select_option('#period',period)
            assert page.locator('#legend b').all_inner_texts()==labels
            assert page.inner_text('#timingInfo').startswith(' → '.join(labels))
            assert page.locator('#summary button').count()==8
            assert not re.search('NaN|undefined|Infinity',page.inner_text('#summaryRows'))
            assert (sections.all_text_contents()==current)==(period=='latest')
            if measured:
                available=measured.intersection(labels)
                assert page.is_visible('#mainPerks')==bool(available)
                assert page.locator('#mainPerkRows tr').count()==4*len(available)
    if page.locator('#perkVersion').count():
        assert page.is_visible('#mainPerks')
        assert page.locator('#mainPerkRows tr').count() in (4,8)
        assert all(title in page.inner_text('#mainPerkRows') for title in SUPPORT.values())
        check_perk_trials(page)
    assert page.locator('#summary button').count()==8
    assert page.input_value('#profile')=='combined'
    page.select_option('#focus','contrast')
    assert '每组同一局号与开局' in page.inner_text('#casesInfo')
    for b in page.locator('#summary button').all():
        b.click()
        assert page.input_value('#profile')==b.get_attribute('data-profile')
        assert page.input_value('#route')==b.get_attribute('data-path')
        assert page.input_value('#room')=='3' and b.get_attribute('aria-pressed')=='true'
    page.focus('#room')
    page.keyboard.press('Home')
    assert page.is_disabled('#prev')
    for room in range(1,16):
        if room>1:
            page.click('#next')
        title=page.inner_text('#stageTitle')
        assert title.startswith(f'第 {room} 关') and ('首领' in title)==(room in BOSSES)
        assert page.get_attribute('#room','aria-valuetext')==title
    assert page.is_disabled('#next') and page.locator('#plot polyline').count()==2
    for suite,count,size,paired in [('Lineup',5,288,True),('SpecialTrials',5,48,True),
                                    ('Policies',15,48,False),('Dispatch',4,48,False)]:
        page.select_option('#suite',suite)
        assert page.locator('#profile option').count()==count and page.is_disabled('#route')!=paired
        for i in range(count):
            page.select_option('#profile',index=i)
            total=size*3 if page.input_value('#profile')=='combined' else size
            assert page.inner_text('#sample').startswith(f'{total} 对')
            assert page.locator('#rooms tr').count()==15
            assert page.locator('#kinds tr').count()==6
            groups=3 if page.input_value('#profile')=='combined' else 1
            assert page.locator('#timingRows tr').count()==groups
            assert page.locator('#specialRows tr').count()==(groups if paired else 0)
            assert not re.search('NaN|undefined|Infinity',page.inner_text('#timingRows'))
            assert page.inner_text('#timingInfo').startswith(' → '.join(rounds))
            assert page.inner_text('#timingRows').count('→')==groups*4
        for op in OPENINGS:
            page.select_option('#opening',str(op))
            assert page.inner_text('#sample').startswith(f'{total//3} 对')
        page.select_option('#opening','0')
    for span in ('early','both','all'):
        page.select_option('#span',span)
        assert not re.search('NaN|undefined|Infinity',page.inner_text('#facts')+page.inner_text('#kinds'))
    page.select_option('#focus','all')
    assert page.is_disabled('#back') and page.locator('#cases tr').count()==8
    seed=page.locator('#cases td').first.inner_text()
    page.click('#more')
    assert '第 2 /' in page.inner_text('#page')
    page.click('#back')
    page.fill('#seed',seed)
    assert page.is_disabled('#more') and page.locator('#cases td').first.inner_text()==seed
    page.fill('#seed','9999999999')
    assert page.is_disabled('#back') and '没有匹配记录' in page.inner_text('#page')
    check_edge_pairs(page)


def check_research(page):
    page.fill('#q','Returnal')
    assert not page.inner_text('#count').startswith(('0 ','87 ')),page.inner_text('#count')
    page.click('#reset')
    assert '87' in page.inner_text('#count')
    page.select_option('#group','rooms')
    assert '24' in page.inner_text('#count')


def check_sound(page):
    """Technical media decoding only. This does not assess the listening experience."""
    assert page.locator('audio').count()==3
    page.evaluate("() => document.querySelectorAll('audio').forEach(a=>{a.preload='metadata';a.load();})")
    page.wait_for_function("() => [...document.querySelectorAll('audio')].every(a=>a.readyState>=1&&a.duration>0)")
    failures=page.evaluate("""async () => {
        const keys=[...document.querySelectorAll('button[data-sample]')];
        const samples=keys.map(key=>key.dataset.sample);
        const test=src=>new Promise(resolve=>{
            const a=new Audio();
            a.onloadedmetadata=()=>resolve(a.duration>0?null:src);
            a.onerror=()=>resolve(src);
            a.preload='metadata';
            a.src=src;
        });
        return (await Promise.all(samples.map(test))).filter(Boolean);
    }""")
    assert not failures,failures


CURRENT_CHECKS = {
    '01-research/index.html': check_research,
    '02-fun/risk-gap.html': check_risk_gap,
    '03-design/concept.html': check_story,
    '03-design/kit.html': check_vortex,
    '03-design/level.html': check_level,
    '03-design/perks.html': check_draft,
    '03-design/balance.html': check_budget,
    '03-design/reload.html': check_reload,
    '04-art/ui-style.html': check_ui_style,
    '04-art/sound.html': check_sound,
    '05-qa/feedback.html': check_feedback,
    '05-qa/pressure.html': check_pressure,
}


def check(page, width, skip_video=False):
    page.set_viewport_size({'width': width, 'height': 850})
    errors = []
    count = 0
    for path in sorted(site.rglob('*.html')):
        name = path.relative_to(site).as_posix()
        page.goto(path.as_uri())
        stats = page.evaluate("""async () => {
          const imgs = [...document.images];
          imgs.forEach(i=>i.loading='eager');
          await Promise.allSettled(imgs.map(i=>i.decode()));
          await document.fonts.ready;
          return [document.documentElement.scrollWidth-innerWidth,
            imgs.filter(i=>!i.naturalWidth).map(i=>i.getAttribute('src')),
            [...document.querySelectorAll('button,select,input')].filter(e=>e.clientWidth&&e.scrollWidth>e.clientWidth+4&&e.type!='search'&&e.tagName!='SELECT').map(e=>e.id||e.textContent)];
        }""")
        count += 1
        if stats[0]>2 or stats[1] or stats[2]:
            errors.append((name,stats))
        if name in CURRENT_CHECKS or name=='index.html' or name.startswith('05-qa/'):
            page.screenshot(path=out/f'{width}_{name.replace("/","_")}.png')
        try:
            if name in CURRENT_CHECKS:
                CURRENT_CHECKS[name](page)
            elif name=='index.html' and not skip_video:
                check_preview(page)
            elif name=='02-fun/build.html':
                page.focus('#av')
                page.keyboard.press('End')
                assert '16' in page.inner_text('#avo')
            else:
                continue
            assert page.evaluate('() => document.documentElement.scrollWidth-innerWidth')<=2
        except (AssertionError,PlaywrightError) as exc:
            print(f'{width}px {name} interaction failed',flush=True)
            traceback.print_exc()
            errors.append((name,str(exc) or 'Interaction check failed'))
    print(f'{width}px: {count} pages, problems {errors}',flush=True)
    return errors


if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('--skip-video',action='store_true',
                        help='Skip only the landing-page preview while it is being assembled.')
    args=parser.parse_args()
    if args.skip_video:
        print('Skipping landing-page preview playback and poster checks.',flush=True)
    required=('index.html','05-qa/play.html','05-qa/index.html','05-qa/build.html','05-qa/feedback.html',*CURRENT_CHECKS)
    missing=[name for name in required if not (site/name).is_file()]
    if missing:
        parser.error(f'Missing handbook pages: {missing}')
    out.mkdir(parents=True,exist_ok=True)
    with sync_playwright() as api:
        browser=api.chromium.launch(channel='msedge',headless=True)
        try:
            page=browser.new_page(offline=True)
            page.set_default_timeout(5000)
            js=[]
            page.on('pageerror',lambda e:js.append((page.url,str(e))))
            failures=check(page,1440,args.skip_video) + check(page,390,args.skip_video)
        finally:
            browser.close()
        print('Page errors:',js)
        sys.exit(1 if js or failures else 0)
