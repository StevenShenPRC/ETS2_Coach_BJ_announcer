'use strict';
const $ = id => document.getElementById(id);
const el = (tag, cls, text) => {
  const node = document.createElement(tag);
  node.className = cls;
  if (text != null) node.textContent = text;
  return node;
};
function button(label, title, handler) {
  const b = el('button','',label);
  b.title = title;
  b.setAttribute('aria-label',title);
  b.onclick = handler;
  return b;
}
function message(text, error=false) {
  $('status').textContent = text;
  $('status').className = error ? 'err' : '';
}
const scenes = {welcome:'发车欢迎语', next:'下一站提示', approaching:'到站提示', finish:'终点站提示'};
const labels = {...scenes,arriving:'到站提示',outer:'车外广播',generic:'通用提示',slogans:'文明标语',doors:'车门提示',route_tokens:'线路号',route_numbers:'线路数字',tickets:'售票类型',suffix:'站名后缀',stations_base:'纯站名',stations_zh:'旧版站名',chime:'提示音'};
const vars = {
  '@route':['线路号','读取线路设置，未指定时使用默认客车称呼'],
  '@from':['本车由','有首站时播放'],
  '@lastflag':['终点站提示','仅末段发车时播放'],
  '@origin':['线路首站','合同首段起点，缺失时跳过'],
  '@next':['下一站','随客运合同更新'],
  '@terminal':['线路末站','随客运合同更新，试听使用赫尔辛基'],
  '@station':['本次到站','本次广播的目标站名'],
  '@ticket':['售票类型','双门无人售票，三、四门准无人售票，可在设置中覆盖'],
  '@off':['下车门','随车型或指定门数切换'],
  '@on':['上车门','随车型或指定门数切换'],
  '@slogan':['文明标语轮播','发车时按游戏设置隔站、每站或关闭']
};
const english = {'beijing-en-arriving':'We are arriving at…','beijing-en-next_stop':'The next stop is…'};
const voices = library.voices || [...$('voice').options].map(o=>({id:o.value,name:o.text}));
const voiceById = new Map(voices.map(v=>[v.id,v]));
if (library.voices?.length) {
  const regions = new Set(voices.map(v=>v.region).filter(Boolean));
  for (const name of regions) $('region').add(new Option(name,name));
  $('region').hidden = regions.size < 2;
  $('speaker').replaceChildren(new Option('全部音色',''));
  $('voice').replaceChildren();
  for (const v of voices) {
    const option = new Option([v.region,v.name].filter(Boolean).join(' · '),v.id);
    option.title = v.description || '';
    $('speaker').add(option);
    if (!v.shared) $('voice').add(option.cloneNode(true));
  }
}
const clips = new Map(library.clips.map(([id,text,seconds])=>{
  const parts = id.split('/'), name = parts.at(-1), group = parts.at(-2);
  const speaker = voiceById.get(parts[0])?.name || (parts[0]==='bj-en'?'北京英语':parts[0]);
  const type = group === 'bj-en' ? (/arriving/.test(name)?scenes.approaching:/next/.test(name)?scenes.next:'英语提示')
      : labels[group] || labels[name.split('-')[0]] || '其他片段';
  return [id,{name,text:text || english[name] || name,type,speaker,seconds}];
}));
function resolve(id) {
  const v = $('voice').value;
  if (id==='@ticket') {
    const part='/parts/tickets/'+($('doors').value==='2'?'normal':'semi');
    return clips.has(v+part)?v+part:'xiaolijun'+part;
  }
  const doors = v+'/parts/doors/door_'+id.slice(1)+'_';
  const fixed = {'@from':'xiaolijun/parts/carriers/welcome-04','@lastflag':'xiaolijun/parts/carriers/next-02','@route':'xiaoyuan/parts/route_tokens/default_coach','@slogan':v+'/parts/slogans/01',
    '@origin':'xiaolijun/stations_zh/tallinn','@station':'xiaolijun/stations_zh/dover','@next':$('last').checked?'xiaolijun/stations_zh/helsinki':'xiaolijun/stations_zh/dover','@terminal':'xiaolijun/stations_zh/helsinki'};
  if (id==='@off'||id==='@on') return doors+(clips.has(doors+$('doors').value)?$('doors').value:'2');
  if (fixed[id]) {
    const local=fixed[id].replace(/^xiaolijun\//,v+'/').replace('/stations_zh/','/stations_base/');
    if (clips.has(local)) return local;
  }
  if (id==='@voice/parts/carriers/finish-05' && !clips.has(v+'/parts/carriers/finish-05')) return 'xiaolijun/parts/carriers/finish-05';
  return fixed[id] || id.replace(/^@voice\//,v+'/');
}
let metadata = Object.create(null);
function info(id) {
  const key=resolve(id), original=clips.get(key);
  const c=original && Object.hasOwn(metadata,key) ? {...original,text:metadata[key]} : original;
  if (Object.hasOwn(vars,id)) return {...c,name:vars[id][0],type:'动态字段',speaker:'',text:vars[id][1]+' · '+(c?.text||'')};
  if (!c) return {type:'缺失素材',name:id,text:'请切换音色或更换片段',seconds:0};
  return id.startsWith('@voice/') ? {...c,speaker:'跟随音色'} : c;
}
const bank = [...Object.keys(vars), ...[...clips.keys()].filter(x=>x.startsWith('xiaolijun/parts/carriers/')&&clips.has(x.replace('xiaolijun','xiaoyuan'))).map(x=>x.replace('xiaolijun','@voice')),
    ...[...clips.keys()].sort((a,b)=>{
      const parts=a.split('/'), other=b.split('/');
      if (parts[0]===other[0] && parts[2]==='route_numbers' && other[2]==='route_numbers')
        return Number(parts.at(-1))-Number(other.at(-1));
      return Number(a.includes('stations_'))-Number(b.includes('stations_'));
    })];
const types = new Set(['动态字段',...Object.values(scenes),'文明标语',...bank.map(id=>info(id).type)]);
$('category').add(new Option('全部类型',''));
for (const type of types) $('category').add(new Option(type,type));
function parse(text) {
  if (text.length>262144) throw Error('文件过大');
  const lines = text.trim().split(/\r?\n/);
  if (lines.shift()!=='BJ-1') throw Error('不支持的预设版本');
  const data = {};
  for (const line of lines) {
    const [key,content,...rest] = line.split('=');
    if (!Object.hasOwn(scenes,key)||content===undefined||rest.length||data[key]) throw Error('场景格式错误');
    data[key] = !content.trim() ? [] : content.trim().split(/\s+/).map(t=>{
      const [ms,id,...extra] = t.split(':');
      if (!/^\d+$/.test(ms)||+ms>60000||extra.length||!id||(!Object.hasOwn(vars,id)&&!clips.has(resolve(id))))
        throw Error('未知片段或无效停顿 '+t);
      return {ms:+ms,id};
    });
  }
  if (Object.keys(data).length!==4) throw Error('预设需包含四个场景');
  return data;
}
function encode() {
  const text = ['BJ-1',...Object.keys(scenes).map(k=>k+'='+data[k].map(x=>x.ms+':'+x.id).join(' '))].join('\n')+'\n';
  parse(text);
  for (const k in scenes) if (seconds(data[k])>60) throw Error(scenes[k]+' 试听超过 60 秒，请缩短。');
  return text;
}
function example(seq) {return seq.filter(x=>x.id!=='@lastflag'||$('last').checked);}
function seconds(seq) {return example(seq).filter(x=>x.id!=='@route'||!seq.some(s=>s.id==='@ticket')).reduce((n,x,i)=>n+(i?x.ms/1000:0)+(info(x.id).seconds||0),0);}
let scene='welcome',data=parse(library.preset),historyStack=[],drag=null,player,timer,playing=false;
let saved = new Map();
try {saved = new Map(JSON.parse(localStorage.getItem('bj-presets-v1')||'[]'));} catch {}
const defaultName='北京公交 · 默认';
function refreshNames(selected) {
  $('presets').replaceChildren(...[defaultName,...saved.keys()].map(n=>new Option(n,n)));
  $('presets').value=selected;
}
refreshNames(defaultName);
function modified() {
  window.dispatchEvent(new Event('bj-modified'));
}
function change(edit) {
  modified();
  stop();
  historyStack.push([scene,structuredClone(data)]);
  if (historyStack.length>80) historyStack.shift();
  edit(data[scene]);
  draw();
  message('有未保存的修改。可撤销、另存预设或直接应用到游戏。');
}
function move(from,to) {
  change(seq=>seq.splice(to,0,seq.splice(from,1)[0]));
}
function insert(index) {
  if (!drag) return;
  const {from,id}=drag;
  drag=null;
  if (from<0) change(seq=>seq.splice(index,0,{id,ms:100}));
  else move(from,index-(from<index?1:0));
}
function clearMarks() {
  document.querySelectorAll('.before,.after').forEach(n=>n.classList.remove('before','after'));
}
function row(id,i=-1) {
  const c=info(id), item=el('div','row'), detail=el('div','grow');
  item.draggable=true;
  item.dataset.id=id;
  item.ondragstart=e=>{
    drag={from:i,id};
    e.dataTransfer.setData('text/plain',id);
    e.dataTransfer.effectAllowed=i<0?'copy':'move';
  };
  item.ondragend=()=>{drag=null;clearMarks();};
  const badge=el('span','badge',c.type);
  if (c.type==='动态字段') badge.style='--bg:#e9edff;--fg:#444f9d';
  if (c.speaker==='北京英语') badge.style='--bg:#e1f2ff;--fg:#256397';
  if (c.type==='文明标语') badge.style='--bg:#fff0d5;--fg:#8c5717';
  detail.append(badge,el('span','name',c.name),el('div','meta',c.text),
    el('small','',[c.speaker,(c.seconds||0).toFixed(1)+' s'].filter(Boolean).join(' · ')));
  item.append(el('span',i<0?'grip':'num',i<0?'⠿':String(i+1).padStart(2,'0')),detail);
  if (i>=0 && ['@origin','@station','@next','@terminal'].includes(id)) {
    const select=el('select','');
    select.setAttribute('aria-label','切换站名');
    for (const key of ['@station','@next','@origin','@terminal']) select.add(new Option(vars[key][0],key));
    select.value=id;
    select.onchange=()=>change(seq=>seq[i].id=select.value);
    detail.querySelector('.name').replaceWith(select);
  }
  const buttons=el('div','actions');
  buttons.append(button('▶','试听片段',()=>preview([{id,ms:0}],[item])));
  if (i<0) {
    if (clips.has(id)) buttons.append(button('✎','编辑素材说明',()=>{
      const text=prompt('编辑素材说明（不改写 WAV）。清空可恢复原文。',c.text);
      if (text===null) return;
      if (text.length>1024) return message('说明最多 1024 个字符。',true);
      if (text.trim()) metadata[id]=text.trim(); else delete metadata[id];
      modified(); filter(); draw();
      message('说明已修改，请保存到游戏或导出 JSON。');
    }));
    buttons.append(button('＋','追加片段',()=>{
      change(seq=>seq.push({id,ms:100}));
      $('list').scrollTop=$('list').scrollHeight;
    }));
  } else {
    const gap=el('div','flex'),input=el('input','');
    input.type='number'; input.min=0; input.max=60000; input.step=10; input.value=data[scene][i].ms;
    input.title='片段前停顿（毫秒），首段忽略';input.disabled=i===0;
    input.onchange=()=>change(seq=>seq[i].ms=Math.min(60000,Math.max(0,Math.round(+input.value||0))));
    gap.append(input,el('small','','ms'));item.append(gap);
    const up=button('↑','上移',()=>move(i,i-1)),down=button('↓','下移',()=>move(i,i+1));
    up.disabled=i===0;down.disabled=i===data[scene].length-1;
    buttons.append(up,down,button('⧉','复制',()=>change(seq=>seq.splice(i,0,{...seq[i]}))),
      button('×','移除',()=>change(seq=>seq.splice(i,1))));
    const after=e=>e.clientY>item.getBoundingClientRect().top+item.offsetHeight/2;
    item.ondragover=e=>{
      e.preventDefault();e.stopPropagation();clearMarks();item.classList.add(after(e)?'after':'before');
    };
    item.ondrop=e=>{e.preventDefault();e.stopPropagation();clearMarks();insert(i+Number(after(e)));};
  }
  item.append(buttons);
  return item;
}
$('list').ondragover=e=>{e.preventDefault();clearMarks();};
$('list').ondrop=e=>{e.preventDefault();insert(data[scene].length);};
function filter() {
  const q=$('search').value.trim().toLowerCase();
  const ids=bank.filter(id=>{
    if (!q && !$('category').value && id.includes('/route_numbers/')) return false;
    const c=info(id);
    const voice=voiceById.get(id.split('/')[0]);
    if ($('region').value && voice?.region !== $('region').value) return false;
    const speakerValue = library.voices?.length ? voice?.id : c.speaker;
    return (!$('category').value||c.type===$('category').value)&&(!$('speaker').value||speakerValue===$('speaker').value)
      &&[id,c.text,c.type,c.name,c.speaker,voice?.region,voice?.description,id.includes('/route_numbers/')?c.name+'路':''].join(' ').toLowerCase().includes(q);
  });
  $('count').textContent=ids.length+' 项';
  const results=$('bank');
  results.replaceChildren();
  // Render a page at a time instead of creating thousands of draggable rows on startup.
  function more(start) {
    results.append(...ids.slice(start,start+48).map(id=>row(id)));
    if (start+48<ids.length) {
      const next=button('显示更多','显示更多',()=>{next.remove();more(start+48);});
      results.append(next);
    }
  }
  more(0);
  $('bank').scrollTop=0;
}
function draw() {
  const seq=data[scene],total=seconds(seq);
  $('tabs').replaceChildren(...Object.entries(scenes).map(([key,label],i)=>{
    const tab=button(label,label,()=>{stop();scene=key;draw();$('list').scrollTop=0;});
    tab.prepend(el('b','','0'+(i+1)));
    if (key===scene) tab.className='active';
    return tab;
  }));
  $('scene').textContent=scenes[scene];
  $('duration').textContent=!seq.length?'留空时此场景静音':seq.length+' 段 · 示例约 '+total.toFixed(1)+' 秒'+(total>60?' · 超出播放上限':'');
  $('clear').disabled=!seq.length;
  $('play').disabled=!seq.length;
  $('undo').disabled=!historyStack.length;
  $('list').replaceChildren(...seq.map((x,i)=>row(x.id,i)),el('div','hint','＋ 拖到这里追加，拖到片段之间插入'));
}
function stop() {
  clearTimeout(timer);
  if (player) {player.onerror=null;player.onended=null;player.pause();}
  playing=false;
  $('play').textContent='▶ 试听整段';
  document.querySelectorAll('.playing').forEach(n=>n.classList.remove('playing'));
}
function preview(seq,items) {
  stop();playing=true;$('play').textContent='■ 停止试听';
  function start(i) {
    if (i===seq.length) return stop();
    const play=()=>{
      if (seq[i].id==='@route' && seq.some(s=>s.id==='@ticket')) return start(i+1);
      const id=resolve(seq[i].id);
      items[i].classList.add('playing');
      items[i].scrollIntoView({block:'nearest'});
      player=new Audio(id+'.wav');
      player.onended=()=>{items[i].classList.remove('playing');start(i+1);};
      const current=player;
      player.play().catch(()=>{if (current===player&&playing) {stop();message('无法播放 '+id,true);}});
    };
    if (!i) play(); else timer=setTimeout(play,seq[i].ms);
  }
  start(0);
}
$('play').onclick=()=>playing?stop():preview(example(data[scene]),[...$('list').querySelectorAll('.row')].filter((_,i)=>example([data[scene][i]]).length));
$('undo').onclick=()=>{modified();stop();[scene,data]=historyStack.pop();draw();};
$('clear').onclick=()=>change(seq=>seq.splice(0));
$('reset').onclick=()=>change(()=>data[scene]=parse(library.preset)[scene]);
$('search').oninput=$('category').onchange=$('speaker').onchange=filter;
$('region').onchange=()=>{
  $('speaker').value='';
  for (const option of $('speaker').options) {
    option.hidden=Boolean(option.value && $('region').value && voiceById.get(option.value)?.region!==$('region').value);
  }
  filter();
};
$('last').onchange=$('voice').onchange=$('doors').onchange=()=>{stop();filter();draw();};
$('presets').onchange=()=>{
  try {const next=parse(saved.get($('presets').value)||library.preset);change(()=>data=next);message('已载入预设。点击应用到游戏后生效。');}
  catch(e){message(e.message,true);}
};
$('save').onclick=()=>{
  try {
    const text=encode(),name=prompt('预设名称','我的北京公交')?.trim();
    if (!name||name===defaultName) return;
    if (saved.has(name)&&!confirm('覆盖已保存的同名预设？')) return;
    const next=new Map(saved).set(name,text);
    localStorage.setItem('bj-presets-v1',JSON.stringify([...next]));
    saved=next;refreshNames(name);message('预设已保存在当前浏览器，导出后可跨设备使用。');
  } catch(e){message(e.message,true);}
};
$('exportBtn').onclick=()=>{
  try {
    const a=el('a','');
    a.href=URL.createObjectURL(new Blob([encode()],{type:'text/plain'}));a.download='active.bjp';a.click();
    setTimeout(()=>URL.revokeObjectURL(a.href),5000);
    message('已导出 BJP。请在桌面设置中导入，并保存到游戏。');
  } catch(e){message(e.message,true);}
};
$('importBtn').onclick=()=>$('file').click();
$('file').onchange=async()=>{
  try {
    const f=$('file').files[0];if (!f) return;
    const next=parse(await f.text());change(()=>data=next);message('已导入 '+f.name);
  } catch(e){message(e.message,true);}
  $('file').value='';
};
window.busEditor = {
  voices: voices.filter(v=>!v.shared),
  read:()=>({preset:encode(),metadata:{...metadata}}),
  load(config) {
    const next=parse(config.preset||library.preset);
    const notes=config.metadata||{};
    if (Array.isArray(notes)||typeof notes!=='object'||Object.values(notes).some(v=>typeof v!=='string'||v.length>1024))
      throw Error('素材说明格式错误。');
    stop();
    data=next;
    historyStack=[];
    metadata=Object.assign(Object.create(null),notes);
    $('voice').value=config.voice_pack||'xiaolijun';
    $('doors').value=['2','3','4'].includes(config.door_mode)?config.door_mode:'2';
    refreshNames(defaultName);
    filter();draw();
  },
  stop,message
};
filter();draw();
if (location.origin==='https://editor.invalid')
  message('正在载入设置。若无响应，请检查安装包内的 settings.js。');
