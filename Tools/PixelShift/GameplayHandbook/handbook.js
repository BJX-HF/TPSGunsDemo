'use strict';
const $ = id => document.getElementById(id);
const json = id => JSON.parse($(id).textContent);
const cfg = json('configuration'), pages = json('library-data'), skin = json('skin'), evidence = json('evidence');
const fmt = n => String(+n.toFixed(4));
function updateScenario(){
  const g=$('weapon').selectedIndex, s=$('shot').selectedIndex, p=$('path').selectedIndex;
  const {b,v}=cfg;
  const max=[v.MaxDrones,v.MaxArcs,v.MaxTurrets][p];
  const rank=Math.min(+$('rank').value||1,max);
  $('rank').replaceChildren(...Array.from({length:max},(_,i)=>new Option((i+1)+' 级',String(i+1))));
  $('rank').value=String(rank);
  $('bossVolley').hidden=p!==2;
  if (p===2){
    const cover=$('coveredTurrets'), blocked=Math.min(+cover.value,rank);
    if (cover.options.length!==rank+1) {
      cover.replaceChildren(...Array.from({length:rank+1},(_,i)=>new Option(i+' 座',String(i))));
      cover.value=String(blocked);
    }
    const count=rank-blocked, volley=b.TurretDamage*count;
    const period=b.TurretPeriod*($('fastTurrets').selectedIndex?.78:1);
    $('bossOutput').textContent=count>0
      ?count+' 座可命中，各打一发合计 '+fmt(volley)+' 点。每座间隔 '+fmt(period)+' 秒，合计每秒约 '+(volley/period).toFixed(2)+' 点。'
      :'全部被挡住，对首领造成 0 点伤害。';
    if (blocked) $('bossOutput').textContent+=blocked+' 座转向 '+fmt(v.TurretRange/100)+' 米内其他可见敌人。';
  }
  const amount=[b.DroneDamage,cfg.weapons[g][4]*b.ArcScale,b.TurretDamage][p];
  const hit=fmt(amount), extra=fmt(amount*v.SplitDamageScale);
  const formation=['左肩后方一架','外侧上方加入第二架','外侧上下各一架','内列上方加入第四架','内列三架、外列两架'];
  const name=[rank+' 架支援机固定在左后方，'+formation[rank-1]+'。每架每次命中 '+hit+' 点，全部命中共 '+fmt(rank*amount)+' 点',
    '最多连跳 '+rank+' 次，每跳 '+hit+' 点', '可同时部署 '+rank+' 座炮台，每座每次命中 '+hit+' 点'][p];
  const added=s===2?'仅在有合适来弹时生效，每次最多拦一发，不附加伤害。':
    (s===0?'分路多打一个范围内未命中的目标，附加 '+extra+' 点。':
      '半径 '+fmt(v.ThunderRadius/100)+' 米内，每个额外目标受 '+extra+' 点伤害。');
  const title=document.createElement('strong');
  title.textContent=cfg.hits[s*3+p];
  $('scenario').replaceChildren(title,name+'。'+added+(p===1&&s!==2?'闪电至少完成一次正常跳跃才有这项附加攻击。':''));
}
for(const id of ['weapon','shot','path','rank','coveredTurrets','fastTurrets'])$(id).addEventListener('change',updateScenario);
updateScenario();
function calculateWave(){
  const el=$('endwave'), n=Math.min(999,Math.max(1,Math.trunc(+el.value)||1));
  const count=Math.min(48,30+3*(n-1)), hp=1+14*cfg.b.HealthPerRoom+cfg.b.EndlessHealthLinear*n+cfg.b.EndlessHealthQuadratic*n*n, attack=1.22+.035*n;
  const f=Math.fround, mult=f(f(f(1+f(14*f(cfg.b.HealthPerRoom)))+f(f(cfg.b.EndlessHealthLinear)*n))+f(f(f(cfg.b.EndlessHealthQuadratic)*n)*n));
  const life=i=>Math.floor(f(f(cfg.b.Life[i]*mult)+.5)).toLocaleString('zh-CN');
  $('endout').innerHTML='<strong>第 '+n+' 波　·　'+['仓库前院','冷藏仓库','货运月台'][(n-1)%3]+'　·　'+count+' 只</strong>生命 × '+fmt(hp)+'　　攻击 × '+fmt(attack)+'<br>跑单仔 '+life(0)+' 生命　·　破门牛 '+life(8)+' 生命';
  return n;
}
$('endwave').oninput=calculateWave;
$('endwave').onchange=()=>{$('endwave').value=calculateWave()};
document.querySelectorAll('[data-wave]').forEach(el=>el.onclick=()=>{$('endwave').value=el.dataset.wave;calculateWave()});
calculateWave();
function filterCards(filter){
  document.querySelectorAll('[data-filter]').forEach(b=>b.setAttribute('aria-pressed',String(b.dataset.filter===filter)));
  document.querySelectorAll('.perk').forEach(c=>c.hidden=filter!=='全部'&&c.dataset.type!==filter);
}
document.querySelectorAll('[data-filter]').forEach(b=>b.onclick=()=>filterCards(b.dataset.filter));
const parts=[...document.querySelectorAll('main>section')], navLinks=[...$('nav').querySelectorAll('a[href^="#"]:not([href^="#read/"])')];
function locate(){
  if(innerWidth<=920)$('nav').style.top=document.querySelector('.top').getBoundingClientRect().height+'px';
  else $('nav').style.top='';
  const curr=parts.filter(el=>el.getBoundingClientRect().top<=parseInt(getComputedStyle(document.documentElement).getPropertyValue('--offset'))+12).pop()||parts[0];
  const a=navLinks.find(l=>l.hash==='#'+curr.id);
  if(!a||a.hasAttribute('aria-current'))return;
  navLinks.forEach(l=>l.removeAttribute('aria-current'));
  a.setAttribute('aria-current','location');
  if(innerWidth<=920)$('nav').scrollLeft=a.offsetLeft-12;
}
document.addEventListener('scroll',locate,{passive:true});
window.addEventListener('resize',locate);
locate();

const frame=$('chapter'), reader=$('reader'), originalTitle=document.title;
const groups={};
for(const [id,p] of Object.entries(pages)){
  if(!groups[p.cat]){
    const opt=document.createElement('optgroup');
    opt.label=p.cat; $('toc').append(opt);groups[p.cat]=opt;
  }
  groups[p.cat].append(new Option(p.name,id));
}
$('toc').onchange=()=>location.hash='read/'+$('toc').value;
const routeFor=key=>key.startsWith('03-design/')?'#chapters':'#records';
let resumeHash=location.hash.startsWith('#read/')?'':location.hash, resumeY=null;
let opened='',seq=0;
function closeReader(){
  const dest=resumeHash||(resumeY===null?routeFor(opened):'#loop'), y=resumeY;
  history.pushState(null,'',dest);
  render();
  if(y!==null)window.scrollTo(0,y);
}
$('back').onclick=closeReader;
function scrollToText(doc,q){
  if(!q)return;
  const walker=doc.createTreeWalker(doc.body,NodeFilter.SHOW_TEXT);
  while(walker.nextNode()){
    const n=walker.currentNode;
    if(!n.parentElement||n.parentElement.closest('style,script,nav,footer,svg,option,noscript'))continue;
    const i=n.textContent.toLowerCase().indexOf(q.toLowerCase());
    if(i<0)continue;
    showParent(n.parentElement);
    if(!n.parentElement.getClientRects().length)continue;
    const range=doc.createRange();
    range.setStart(n,i);range.setEnd(n,i+q.length);
    const sel=doc.getSelection();sel.removeAllRanges();sel.addRange(range);
    n.parentElement.scrollIntoView({block:'center'});return;
  }
}
function showParent(el){
  for(let d=el;d;d=d.parentElement)if(d.tagName==='DETAILS')d.open=true;
}
function fragment(anchor){
  const doc=frame.contentDocument;
  if(!doc||!doc.body)return;
  if(anchor.startsWith('find=')){
    doc.defaultView.scrollTo(0,0);scrollToText(doc,anchor.slice(5));return;
  }
  if(/^room-\d+$/.test(anchor)){
    doc.querySelector('[data-room="'+Number(anchor.slice(5))+'"]')?.click();
    anchor='campaign';
  }
  const el=doc.getElementById(anchor);
  if(el){showParent(el);el.scrollIntoView({block:'start'})}
  else doc.defaultView.scrollTo(0,0);
}
async function inflate(text){
  if(!window.DecompressionStream)throw Error('当前浏览器无法解压旧版表格，请使用新版 Edge、Chrome、Firefox 或 Safari。');
  const data=Uint8Array.from(atob(text),ch=>ch.charCodeAt(0));
  return await new Response(new Blob([data]).stream().pipeThrough(new DecompressionStream('gzip'))).text();
}
function linkArticle(doc,key){
  // Keep relative links in the book. Resolve optional raw evidence relative to the project copy.
  const virtual='https://offline.invalid/';
  const base=virtual+(key.startsWith('archive/')?'Saved/PixelShift/'+key.slice(8):'Docs/PixelShift/'+key)+'.html';
  doc.querySelectorAll('a[href]').forEach(a=>{
    const href=a.getAttribute('href');
    if(!href||href.startsWith('#'))return;
    const url=new URL(href,base);
    if(!url.href.startsWith(virtual)){
      a.target='_blank';a.rel='noopener noreferrer';return;
    }
    const path=decodeURI(url.pathname.slice(1));
    const local=path.replace(/^Docs\/PixelShift\//,'').replace(/^Saved\/PixelShift\//,'archive/').replace(/\.html$/,'');
    let hash='';
    if(Object.hasOwn(pages,local))hash='#read/'+local+(url.hash?'!'+url.hash.slice(1):'');
    else if(local==='index'||local==='gameplay')hash='#loop';
    else if(local==='03-design/index')hash='#chapters';
    else if(local==='04-art/index'||local==='05-qa/index')hash='#records';
    if(hash){a.setAttribute('href',hash);a.dataset.book='yes';}
    else{
      a.setAttribute('href',new URL('../../'+path+url.hash,location.href).href);
      a.title='项目原始文件，需本地工作区';a.target='_blank';a.rel='noopener';
      a.classList.add('project-only');
    }
  });
  doc.addEventListener('click',e=>{
    const a=e.target.closest('a[href]');if(!a||e.defaultPrevented)return;
    const href=a.getAttribute('href');
    if(href.startsWith('#')){
      e.preventDefault();
      const hash=a.dataset.book?href:'#read/'+key+(href.length>1?'!'+href.slice(1):'');
      if(location.hash===hash)render();else location.hash=hash;
    }
  });
  doc.addEventListener('keydown',e=>{if(e.key==='Escape'&&!e.defaultPrevented)closeReader()});
}
async function render(){
  const run=++seq, hash=location.hash;
  const [key,token='']=hash.substring(6).split('!',2), anchor=decodeURIComponent(token);
  if(!hash.startsWith('#read/')||!Object.hasOwn(pages,key)){
    const old=!reader.hidden;
    reader.hidden=true;
    $('book').inert=false;
    document.body.style.overflow='';
    document.title=originalTitle;
    resumeHash=hash;
    const el=$(hash.slice(1));
    if(el?.classList.contains('perk')&&el.hidden)filterCards('全部');
    if(el)showParent(el);
    if(el&&(old||hash.startsWith('#card-')))el.scrollIntoView();
    if(old){frame.onload=null;frame.srcdoc='';opened='';resumeY=null}
    locate();return;
  }
  $('results').hidden=true;
  if(reader.hidden && (resumeHash||run>1))resumeY=scrollY;
  $('book').inert=true;document.body.style.overflow='hidden';reader.hidden=false;
  $('toc').value=key;
  const p=pages[key];
  $('kind').textContent=p.cat==='历史数据'?'历史数据 · 非现行结果':p.cat==='演出与操作'?'演出与操作 · 文字摘编':p.cat;
  $('reading').textContent=p.name;
  document.title=p.name+' · 夜班退货';
  if(opened===key){fragment(anchor);return}
  frame.style.visibility='hidden';
  opened='';
  let raw;
  try{raw=p.archive?await inflate(evidence[p.archive]):p.zip?await inflate(p.raw):p.raw}
  catch(e){raw='<body><main><p>'+e.message+'</p></main></body>'}
  if(run!==seq)return;
  raw=raw.replace(/<link\b[^>]*site\.css[^>]*>/gi,()=>'<style>'+skin+'</style>')
    .replace(/<\/head>/i,'<style>html{scroll-padding-top:12px}body{overflow-wrap:anywhere}.project-only::after{content:" ↗";font-size:.8em}main{min-width:0}pre,table{max-width:100%}pre{white-space:pre-wrap}img{max-width:100%} @media(max-width:720px){main{width:93%}article{min-width:0}table{display:block;overflow-x:auto}}</style></head>');
  frame.onload=()=>{
    if(seq!==run||reader.hidden)return;
    const doc=frame.contentDocument;
    linkArticle(doc,key);opened=key;frame.style.visibility='';
    fragment(anchor);
  };
  frame.srcdoc=raw;
}
window.addEventListener('hashchange',render);
render();

const search=$('q'), results=$('results');
const entries=[
  ...document.querySelectorAll('.perk')
].map(el=>({url:'#'+el.id, name:el.querySelector('a').textContent, text:el.textContent, cat:'强化图鉴'}));
for(const section of parts){
  const h=section.querySelector('h2');
  entries.push({url:'#'+section.id,name:h.textContent,text:section.innerText,cat:'手册速查'});
}
for(const [id,p] of Object.entries(pages))entries.push({url:'#read/'+id,name:p.name,text:p.text,cat:p.cat});
function find(){
  const q=search.value.trim().toLowerCase().slice(0,64);
  results.replaceChildren();results.hidden=!q;
  if(!q)return;
  const priority=['强化图鉴','手册速查','设计正文','演出与操作','乐趣拆解','游戏参考','历史数据'];
  const hits=entries.map(e=>{
    const i=e.text.toLowerCase().indexOf(q),title=e.name.toLowerCase();
    const rank=(title===q?-30:title.includes(q)?-10:i<0?100:0)+priority.indexOf(e.cat);
    return {e,i,rank};
  }).filter(x=>x.rank<100).sort((a,b)=>a.rank-b.rank);
  const count=document.createElement('span');
  count.textContent=hits.length?'找到 '+hits.length+' 项':'没有找到相关内容，试试“炮台”“红蜂”或“换弹”。';
  results.append(count);
  for(const {e,i} of hits){
    const a=document.createElement('a'), small=document.createElement('small');
    a.href=e.url+(i>=0&&e.url.startsWith('#read/')?'!find='+encodeURIComponent(q).replace(/!/g,'%21'):'');
    a.textContent=e.cat+'　/　'+e.name;
    if(i>=0){
      const mark=document.createElement('mark');
      mark.textContent=e.text.slice(i,i+q.length);
      small.append((i>22?'…':'')+e.text.slice(Math.max(i-22,0),i),mark,e.text.slice(i+q.length,i+q.length+32)+'…');a.append(small);
    }
    a.onclick=()=>{results.hidden=true;search.blur();if(e.url===location.hash)render()};
    results.append(a);
  }
}
search.addEventListener('input',find);
search.addEventListener('focus',find);
$('finder').addEventListener('keydown',e=>{
  const links=[...results.querySelectorAll('a')],i=links.indexOf(document.activeElement);
  if(e.key==='Enter'&&e.target===search&&links.length){e.preventDefault();links[0].click()}
  if(e.key==='ArrowDown'&&links.length){e.preventDefault();links[(i+1)%links.length].focus()}
  if(e.key==='ArrowUp'&&links.length){e.preventDefault();if(i<=0)search.focus();else links[i-1].focus()}
});
document.addEventListener('keydown',e=>{
  if(e.key==='Escape'){if(!reader.hidden)closeReader();else{results.hidden=true;search.blur()}}
  if(e.key==='/'&&reader.hidden&&!e.ctrlKey&&!e.metaKey&&!/INPUT|SELECT|TEXTAREA/.test(e.target.tagName)){
    e.preventDefault();search.focus();search.select();
  }
});
document.addEventListener('click',e=>{if(!$('finder').contains(e.target))results.hidden=true});
