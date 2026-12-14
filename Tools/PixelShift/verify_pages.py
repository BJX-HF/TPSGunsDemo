"""Exercise the offline handbook in Edge. Install Playwright in Saved/PixelShift/PageTools or the current environment."""
from pathlib import Path
import sys

project = Path(__file__).resolve().parents[2]
site = project / 'Docs/PixelShift'
work = project / 'Saved/PixelShift'
out = work / 'PageChecks'
sys.path.insert(0, str(work / 'PageTools'))
from playwright.sync_api import sync_playwright

def check(page, width):
    page.set_viewport_size({'width': width, 'height': 850})
    errors = []
    count = 0
    for path in sorted(site.rglob('*.html')):
        url = path.as_uri()
        name = path.relative_to(site).as_posix()
        page.goto(url)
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
            errors.append((name, stats))
        if name in ('index.html','05-qa/gear.html','03-design/reload.html','01-research/index.html','05-qa/index.html','05-qa/build.html','05-qa/decisions.html','05-qa/play.html','04-art/ui-style.html','05-qa/desk295.html'):
            page.screenshot(path=out/f'{width}_{name.replace("/","_")}.png')
        if name=='index.html':
            page.wait_for_function("""() => {
                const v=document.querySelector('#clip');
                return v.readyState>=1 && v.videoWidth===1600 && v.videoHeight===900 && v.duration>15
            }""")
            assert page.evaluate("""async()=>{
                const v=document.querySelector('#clip'), list=JSON.parse(document.querySelector('#edits').textContent);
                const poster=new Image();poster.src=v.poster;await poster.decode();
                v.muted=true;
                return list.length===11 && poster.naturalWidth>=1280 &&
                    Math.abs(v.duration-list.reduce((n,k)=>n+k.end-k.start,0)/60)<.03;
            }""")
            assert page.locator('#chapters button').count()==5
            for i in [4,1,3,2,0]:
                page.locator('#chapters button').nth(i).click()
                page.wait_for_function("""i=>{
                    const v=document.querySelector('#clip'),b=document.querySelectorAll('#chapters button')[i];
                    const pos=JSON.parse(document.querySelector('#edits').textContent)[Number(b.dataset.cut)].timeline/60;
                    return !v.paused && !v.seeking && v.readyState>=2 && v.currentTime>=pos &&
                        v.currentTime<pos+1.5 && b.hasAttribute('aria-current');
                }""",arg=i)
                page.eval_on_selector('#clip','e=>e.pause()')
        elif name=='01-research/index.html':
            page.fill('#q','Returnal')
            assert not page.inner_text('#count').startswith(('0 ','87 ')), page.inner_text('#count')
            page.click('#reset')
            assert '87' in page.inner_text('#count')
            page.select_option('#group','rooms')
            assert '24' in page.inner_text('#count')
        elif name=='03-design/level.html':
            assert page.locator('#campaign button[data-room]').count()==15
            for room in range(15):
                page.click(f'#campaign button[data-room="{room}"]')
                assert page.inner_text('#zone').strip() and '只' in page.inner_text('#hostiles')
            for wave in (1,8,32,999):
                page.fill('#wave',str(wave))
                page.click('#endbutton')
                assert page.get_attribute('#endbutton','aria-pressed')=='true'
                assert 'NaN' not in page.inner_text('#hostiles') and '只' in page.inner_text('#hostiles')
        elif name=='03-design/perks.html':
            for tool in ('0','1','2'):
                page.select_option('#draftTool',tool)
                for choice in range(15):
                    assert page.locator('#draftCards button').count()==3
                    if choice==2:
                        page.click('#draftSpecial')
                        assert page.locator('#draftCards button').count()==1
                    page.locator('#draftCards button').first.click()
                page.click('#draftMore')
                assert page.locator('#draftCards button').count()==3 and '无尽' in page.inner_text('#stageName')
        elif name=='03-design/balance-4.html':
            assert page.is_disabled('#pair')
            for score, rush, paired, skip in [
                    ('6,200', False,False,False), ('5,500',False,False,True),
                    ('7,800',True,False,False), ('7,000',True,False,True),
                    ('8,000',True,True,False), ('7,200',True,True,True)]:
                page.set_checked('#rush',rush)
                if rush:
                    page.set_checked('#pair',paired)
                page.set_checked('#skip',skip)
                assert '通关 '+score+' 分' in page.inner_text('#budgetScore')
                assert page.inner_text('#split').count(' 区 ')==4
            for v in ('92','104','132','160'):
                page.click(f'#budget button[data-baseline="{v}"]')
                assert page.input_value('#v')==v
            page.click('#reset')
            assert page.is_disabled('#pair') and not page.is_checked('#pair')
            assert '6,200' in page.inner_text('#budgetScore')
        elif name=='05-qa/dispatch.html':
            assert page.locator('#seed option').count()==48
            assert page.locator('#ledger tbody tr td:nth-child(5)').all_inner_texts()==['39','29','35','26']
            for result, toggled in [('300','marked'),('500','marked'),('300','other'),
                                    ('0','clear'),('300','clear'),('0','rush')]:
                page.click('#'+toggled)
                assert page.inner_text('#paid')=='+'+result
            assert page.is_disabled('#marked') and page.is_disabled('#other')
            page.check('#rush')
            page.check('#other')
            page.select_option('#seed',index=0)
            page.click('#prev')
            assert page.eval_on_selector('#seed','s=>s.selectedIndex')==47
            page.click('#next')
            assert page.eval_on_selector('#seed','s=>s.selectedIndex')==0
            for i in range(48):
                page.select_option('#seed',index=i)
                assert page.locator('#list tbody tr').count()==4
                assert 'undefined' not in page.inner_text('#list') and 'NaN' not in page.inner_text('#diff')
            page.screenshot(path=out/f'{width}_05-qa_dispatch.html.png')
        elif name=='05-qa/lineup.html':
            for period,groups,expected in [('late',12,1152),('early',15,240)]:
                page.click('#'+period)
                assert page.locator('#matrix button').count()==groups
                total=page.evaluate('''() => {
                    let total=0;
                    for(const b of document.querySelectorAll('#matrix button')){
                        b.click(); const select=document.querySelector('#order');
                        total+=select.options.length;
                        for(const o of select.options){
                            select.value=o.value;select.dispatchEvent(new Event('change'));
                            const detail=document.querySelector('#details').textContent;
                            if(!detail.includes(o.value)||detail.includes('undefined')||detail.includes('NaN'))return -1;
                        }
                    }
                    return total;
                }''')
                assert total==expected, (period,total)
                page.locator('#examples button').nth(0).click()
                page.select_option('#outcome','gain')
                assert page.locator('#order option').count()>=1
                page.locator('#examples button').nth(1).click()
            page.screenshot(path=out/f'{width}_05-qa_lineup.html.png')
        elif name=='03-design/specializations.html':
            assert page.locator('#shotPick option').count()>=32
            for i in range(page.locator('#shotPick option').count()):
                page.select_option('#shotPick',index=i)
                assert page.evaluate("async()=>{const i=document.querySelector('#screen');await i.decode();return i.src===document.querySelector('#rawShot').href;}")
            assert page.locator('#round option').count()>=2
        elif name=='05-qa/effects.html':
            assert page.locator('#take option').count()==8
            page.click('#cuts [data-cut="split"]')
            page.focus('#slice')
            page.keyboard.press('ArrowRight')
            assert page.input_value('#slice')=='51'
            for i in range(8):
                page.select_option('#take',index=i)
                page.wait_for_function('''() => [...document.querySelectorAll('video')].every(v=>
                     v.readyState>=2 && !v.seeking && v.videoWidth===1600 && v.videoHeight===900 &&
                     Math.round(v.duration*60)===Number(document.querySelector('#scrub').max)+1)''')
                assert page.locator('#tracks tbody tr').count()>0
                page.locator('#jumps button').nth(1).click()
                start=int(page.input_value('#scrub'))
                assert start in (13,14)
                page.click('#next')
                assert int(page.input_value('#scrub'))==start+1
                page.wait_for_function('''() => [...document.querySelectorAll('video')].every(v=>
                     !v.seeking && Math.floor(v.currentTime*60)===Number(document.querySelector('#scrub').value))''')
                page.keyboard.press('ArrowLeft')
                assert int(page.input_value('#scrub'))==start
            page.select_option('#take',index=0)
            page.wait_for_function("() => [...document.querySelectorAll('video')].every(v=>v.readyState>=2&&!v.seeking)")
            page.select_option('#rate','.25')
            page.click('#go')
            page.wait_for_function("() => [...document.querySelectorAll('video')].every(v=>!v.paused&&v.playbackRate===.25&&v.currentTime>.63)")
            page.click('#go')
            page.locator('#jumps button[data-frame="44"]').click()
            page.wait_for_function("() => [...document.querySelectorAll('video')].every(v=>v.paused&&!v.seeking&&Math.floor(v.currentTime*60)===44)")
            page.click('#cuts [data-cut="old"]')
            assert page.get_attribute('#takesView','data-cut')=='old'
            page.click('#cuts [data-cut="now"]')
            assert page.get_attribute('#takesView','data-cut')=='now'
            page.screenshot(path=out/f'{width}_05-qa_effects.html.png')
        elif name=='05-qa/feedback.html':
            selector='#compare figure:visible img'
            page.focus('#before')
            page.keyboard.press('ArrowRight')
            assert page.get_attribute(selector,'src').endswith('133-0039.png')
            page.keyboard.press('Tab')
            page.keyboard.press('ArrowRight')
            assert page.get_attribute(selector,'src').endswith('133-0040.png')
            page.click('#before')
            assert page.get_attribute(selector,'src').endswith('132-0040.png')
            page.click('#impact')
            page.check('#wide')
            assert page.get_attribute(selector,'src').endswith('132-0039.png')
            assert page.locator(selector).bounding_box()['width']<=page.locator('#compare').bounding_box()['width']+1
        elif name=='03-design/play-evolution.html':
            titles=page.locator('#slips h3').all_inner_texts()
            assert '7 张' in titles[0] and '10 张' in titles[1]
            for slot in ('0','1','2','-1'):
                page.select_option('#reroll',slot)
                assert page.locator('#slips article:last-child li').count()==(3 if slot=='-1' else 4)
            page.fill('#seed','0')
            assert '请输入' in page.inner_text('#slips')
            page.click('#restore-order')
            assert page.input_value('#seed')=='740711' and page.input_value('#reroll')=='0'
            for i in range(page.locator('#scene option').count()):
                page.select_option('#scene',index=i)
                assert page.evaluate("async()=>{const a=document.querySelector('#shot');await a.decode();return a.src===document.querySelector('#fullshot').href;}")
        elif name=='04-art/feedback-design.html':
            for mode in ('front', 'object', 'impact', 'rear'):
                page.locator(f'label[for="{mode}"]').click()
                assert page.is_checked('#'+mode)
                assert page.locator('#shape .series:visible').count()==1
                assert page.locator(f'#shape .series.{mode} .crop:visible').count()>=3
                assert page.evaluate('() => document.documentElement.scrollWidth-innerWidth')<=2
            page.screenshot(path=out/f'{width}_04-art_feedback-design.html.png')
        elif name=='05-qa/desk240.html':
            assert page.locator('tbody tr').count()==62
            assert page.locator('tbody a').count()==61
            assert page.locator('#inputs').count()==1
        elif name=='05-qa/desk295.html':
            assert page.locator('tbody tr').count()==50
            assert page.locator('tbody a').count()==49
            assert page.locator('#inputs').count()==1
        elif name=='05-qa/ebb.html':
            for route, times in enumerate((
                    ('2.1333','2.2333','2.3667','2.3833','2.5000','2.8333'),
                    ('2.1333','2.1667','2.2500','2.3667','2.7000'),
                    ('2.2500','2.2833','2.3500','2.4667','3.6667'))):
                page.locator('#choices button').nth(route).click()
                assert page.locator('#beats button').count()==len(times)
                for index, time in enumerate(times):
                    page.locator('#beats button').nth(index).click()
                    assert page.inner_text('#time')==time+' 秒'
                    assert page.evaluate("""async route=>{
                        const i=document.querySelector('#still');
                        await i.decode();
                        return i.naturalWidth===1600 && i.naturalHeight===900 &&
                            i.src.includes('/ebb/'+route+'-') && i.src===document.querySelector('#raw').href &&
                            i.src===document.querySelector('#original').href;
                    }""",route)
            page.locator('#beats [data-beat="4"]').click()
            assert '普通换弹' in page.inner_text('#reading')
            page.click('#focus')
            assert page.get_attribute('#focus','aria-pressed')=='true'
            assert page.evaluate('() => document.documentElement.scrollWidth-innerWidth') <= 2
            page.locator('#bench').screenshot(path=out/f'{width}_05-qa_ebb_zoom.png')
            page.click('#focus')
            page.locator('#bench').screenshot(path=out/f'{width}_05-qa_ebb_full.png')
        elif name=='05-qa/retarget.html':
            for trial,n,result in [(0,5,'1 个敌人 / 2 层'),(1,7,'2 个敌人 / 4 层')]:
                page.click(f'#compare button[data-mode="{trial}"]')
                assert page.locator('#seq button').count()==n
                for k in range(n):
                    page.locator('#seq button').nth(k).click()
                    assert page.evaluate("""async()=>{const img=document.querySelector('#spot');await img.decode();
                        return img.src===document.querySelector('#raw').href&&img.src===document.querySelector('#still').href&&img.naturalWidth>=1280}""")
                    if k==4:
                        assert page.inner_text('#state')==result
            page.screenshot(path=out/f'{width}_05-qa_retarget.html.png')
        elif name=='04-art/ui-style.html':
            page.check('#mono')
            assert page.is_checked('#mono')
            page.uncheck('#mono')
        elif name=='03-design/reload.html':
            cases=page.locator('#case option').count()
            assert cases==10
            for i in range(cases):
                page.select_option('#case',index=i)
                for flag in (True,False):
                    page.set_checked('#fast',flag)
                    page.evaluate("""() => {
                      for(const e of document.querySelectorAll('input[type=range]')){
                        e.value = e.max;
                        e.dispatchEvent(new Event('input',{bubbles:true}));
                      }
                    }""")
                    assert page.inner_text('#setup') and 'NaN' not in page.inner_text('body')
        elif name=='05-qa/gear.html':
            boxes = []
            frames = 0
            for i in range(4):
                page.locator('#tabs button').nth(i).click()
                boxes.append(page.evaluate("()=>document.querySelector('#frame').offsetTop"))
                length = int(page.get_attribute('#film','max'))
                frames += length
                for j in range(length):
                    assert page.input_value('#film') == str(j+1)
                    assert page.evaluate("async()=>{const i=document.querySelector('#frame');await i.decode();return i.naturalWidth>=1280 && i.src===document.querySelector('#origin').href;}")
                    page.keyboard.press('ArrowRight')
                assert page.input_value('#film')=='1'
                page.click('#prev')
                assert page.input_value('#film')==str(length)
            assert len(set(boxes))==1, boxes
            assert frames==41, frames
        elif name=='02-fun/build.html':
            page.focus('#av')
            page.keyboard.press('End')
            assert '16' in page.inner_text('#avo')
        elif name=='05-qa/trials.html':
            assert page.locator('#policy option').count()==15
            for batch, length in (('base',12),('hold',36)):
                page.select_option('#sample',batch)
                assert page.input_value('#detailSample')==batch
                for i in range(15):
                    page.select_option('#policy',index=i)
                    assert page.locator('[data-profile]:visible tbody tr').count()==length
        elif name=='05-qa/gemini.html':
            assert page.locator('video').count()==2
            assert page.locator('#ordersList tr').count()==36
            assert '新增 15 胜，失去 4 胜' in page.inner_text('#paired')
            page.select_option('#batch','base')
            assert page.locator('#ordersList tr').count()==12
            page.select_option('#from','R3')
            assert '新增 0 胜，失去 0 胜' in page.inner_text('#paired')
            assert all(s=='0.00' or s=='—' for s in page.locator('#ordersList tr td:nth-child(4)').all_inner_texts())
            page.select_option('#to','R4')
            assert '两边都过 9 局' in page.inner_text('#paired')
            page.select_option('#batch','hold')
            page.evaluate("""() => document.querySelectorAll('video').forEach(a=>{a.preload='metadata';a.load();})""")
            page.wait_for_function("() => [...document.querySelectorAll('video')].every(a=>a.readyState>=1&&a.duration>1&&a.videoWidth===1600)")
            for i in range(2):
                panel=page.locator('.stepper').nth(i)
                assert int(panel.locator('input').get_attribute('max'))>60
                key=panel.locator('button[data-index]').nth(2)
                frame=int(key.get_attribute('data-index'))
                key.click()
                page.wait_for_function("() => [...document.querySelectorAll('video')].every(v=>!v.seeking)")
                assert int(panel.locator('input').input_value())==frame
                panel.locator('[data-step="1"]').click()
                assert int(panel.locator('input').input_value())==frame+1
                panel.locator('[data-step="-1"]').click()
                assert int(panel.locator('input').input_value())==frame
            page.click('button[data-rate="0.25"]')
            assert page.evaluate("() => [...document.querySelectorAll('video')].every(v=>v.playbackRate===.25)")
            page.evaluate("""async () => {
              for (const clip of document.querySelectorAll('video')){
                clip.muted=true;
                await clip.play();
                await new Promise(done=>clip.requestVideoFrameCallback(done));
                clip.pause();
              }
            }""")
            page.click('#reset')
            page.wait_for_function("() => [...document.querySelectorAll('video')].every(v=>v.paused && v.currentTime===0)")
            page.screenshot(path=out/f'{width}_05-qa_gemini.html.png')
        elif name=='04-art/sound.html':
            assert page.locator('audio').count()==3
            page.evaluate("""() => document.querySelectorAll('audio').forEach(a=>{a.preload='metadata';a.load();})""")
            page.wait_for_function("() => [...document.querySelectorAll('audio')].every(a=>a.readyState>=1&&a.duration>0)")
    print(f'{width}px: {count} pages, problems {errors}',flush=True)
    return errors

if __name__=='__main__':
    out.mkdir(parents=True,exist_ok=True)
    with sync_playwright() as api:
        browser=api.chromium.launch(channel='msedge',headless=True)
        page=browser.new_page()
        page.set_default_timeout(5000)
        js=[]
        page.on('pageerror',lambda e:js.append((page.url,str(e))))
        failures=check(page,1440) + check(page,390)
        browser.close()
        print('Page errors:',js)
        sys.exit(1 if js or failures else 0)
