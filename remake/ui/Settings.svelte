<script lang="ts">
  import { onMount } from 'svelte'

  type Config = Record<string, any>
  const editor = (window as any).busEditor
  const bridge = location.origin === 'https://editor.invalid' && (window as any).chrome?.webview
  const apply = document.querySelector<HTMLButtonElement>('#apply')!
  const defaults: Config = {
    schema: 2, revision: 1, voice_pack: 'xiaolijun', route_number: '', door_mode: 'auto',
    ticket_mode: 'auto', slogan_mode: 'alternate', volume: 65, auto_approach_m: 1000,
    auto_next: true, auto_finish: true, suffix_line: false, suffix_tourist: false,
    suffix_viewpoint: false, welcome: 'Num1', next: 'Num2', approaching: 'Num3', finish: 'Num5'
  }
  const keys = ['welcome','next','approaching','finish']
  const suggestions = ['快速公交1线车','快速公交2线车','快速公交3线车','快速公交4线车',
    '全国工人先锋号线路','工人先锋号线路','青年文明号线路','全国青年文明号线路','敬老爱老示范线路','全国敬老文明号线路']
  let dialog: HTMLDialogElement
  let picker: HTMLInputElement
  let form: Config = {...defaults}
  let pending = false, ready = !bridge, dirty = false, auto = false, online = false
  let notice = '', failure = false, serial = 0, sent = 0
  $: state = !bridge ? '网页模式' : !ready ? '等待连接' : online ? '游戏在线' : '离线编辑'
  $: apply.hidden = !bridge
  $: apply.disabled = pending || !ready

  function report(text: string, error = false) {
    failure = error
    notice = text
    editor.message(text,error)
  }
  function mark(value = true) {
    if (value) serial++
    if (value !== dirty && bridge) bridge.postMessage({op:'dirty',value})
    dirty = value
  }
  function modified() { mark(); notice = ''; failure = false }
  function collect() {
    const route = form.route_number.trim()
    if (new TextEncoder().encode(route).length>63 || /[;#\x00-\x1f\x7f]|线路$/.test(route))
      throw Error('请补全线路号，限 63 字节，不含 #、分号或控制字符。')
    if (!Number.isInteger(form.volume) || form.volume<0 || form.volume>100)
      throw Error('音量应为 0 至 100 的整数。')
    const m=form.auto_approach_m
    if (!Number.isInteger(m) || (m!==0 && (m<300 || m>25000)))
      throw Error('距离可填 0 关闭，或填写 300 至 25000 米的整数。')
    return {...form, route_number:route,...editor.read()}
  }
  function save() {
    if (!bridge || !ready || pending) return
    try {
      const all: Config = collect()
      const patch: Config = {}
      for (const key of [...Object.keys(defaults),'preset','metadata'])
        if (!['revision','schema'].includes(key)) patch[key] = all[key]
      sent=serial
      bridge.postMessage({op:'save',revision:form.revision,patch})
      pending=true
      report('正在保存…')
    } catch(e) { report((e as Error).message,true) }
  }
  function reload() {
    if (!bridge || pending || (dirty && !confirm('重新载入将丢弃当前草稿，继续吗？'))) return
    pending=true
    sent=serial
    bridge.postMessage({op:'reload'})
  }
  function receive({data:msg}: MessageEvent) {
    try {
      if (msg.op==='autoUpdate') { auto=msg.value; return }
      if (msg.op==='error') { pending=false; throw Error(msg.message) }
      if (!['loaded','saved','changed'].includes(msg.op)) return
      if (msg.op!=='changed') pending=false
      online=msg.online
      auto=msg.autoUpdate
      if (msg.op==='changed' && dirty) {
        if (form.revision!==msg.config.revision) report('游戏中的配置已变化，草稿仍保留。可先导出 JSON，再重新载入。',true)
        else report('已同步连接状态，草稿仍保留。')
        return
      }
      if (msg.op!=='changed' && serial!==sent) {
        form.revision=msg.config.revision
        ready=true
        report('仍有新修改未保存。')
        return
      }
      editor.load(msg.config)
      form={...defaults,...msg.config}
      mark(false)
      ready=true
      report((msg.op==='saved'?'已保存':'已载入')+' · 修订 '+form.revision)
    } catch(e) { report((e as Error).message,true) }
  }
  async function importFile() {
    const file=picker.files?.[0]
    if (!file) return
    picker.value=''
    try {
      if (file.size>1024*1024) throw Error('文件超过 1 MiB。')
      const config=JSON.parse(await file.text())
      if (config.schema!==2 || Object.keys(defaults).some(k=>typeof config[k]!==typeof defaults[k]))
        throw Error('配置版本或字段类型不符合要求。')
      if (dirty && !confirm('导入将替换当前草稿，继续吗？')) return
      editor.load(config)
      form={...config,revision:form.revision}
      modified()
      report('已导入草稿。'+(bridge?'保存到游戏后生效。':'可继续编辑和导出。'))
    } catch(e) { report((e as Error).message,true) }
  }
  function exportFile() {
    try {
      const a=document.createElement('a')
      a.href=URL.createObjectURL(new Blob([JSON.stringify(collect(),null,2)],{type:'application/json'}))
      a.download='settings.json'
      a.click()
      setTimeout(()=>URL.revokeObjectURL(a.href),5000)
    } catch(e) { report((e as Error).message,true) }
  }
  onMount(()=>{
    window.addEventListener('bj-modified',modified)
    apply.onclick=save
    if (bridge) {
      bridge.addEventListener('message',receive)
      reload()
    }
    return ()=>{
      editor.stop()
      window.removeEventListener('bj-modified',modified)
      if (bridge) bridge.removeEventListener('message',receive)
    }
  })
</script>

<div class="launch">
  <button on:click={()=>{editor.stop();dialog.showModal()}}>报站设置</button>
  <span class:error={failure} role="status" title={notice}>{failure ? '同步异常' : state}{dirty?' · 未保存':''}</span>
</div>

<dialog bind:this={dialog} aria-label="报站设置">
  <div class="head">
    <h2>报站设置</h2>
    <small>{state} · 修订 {form.revision}</small>
    <button class="close" on:click={()=>dialog.close()}>返回编排</button>
  </div>
  <form on:submit|preventDefault={save} on:input={modified} on:change={modified}>
    <fieldset disabled={!ready || pending}>
      <legend>车辆与线路</legend>
      <label>播报音色<select bind:value={form.voice_pack}>
        {#each editor.voices as voice}
          <option value={voice.id} title={voice.description || ''}>{voice.name}</option>
        {/each}
      </select></label>
      {#each editor.voices as voice}
        {#if voice.id === form.voice_pack && voice.description}
          <small>{voice.description}</small>
        {/if}
      {/each}
      <label>线路号<input list="routes" bind:value={form.route_number} placeholder="例如 专73路"/></label>
      <datalist id="routes">{#each suggestions as option}<option value={option}></option>{/each}</datalist>
      <label>车门数量<select bind:value={form.door_mode}><option value="auto">自动识别</option><option value="2">双门</option><option value="3">三门</option><option value="4">四门</option></select></label>
      <label>售票类型<select bind:value={form.ticket_mode}><option value="auto">跟随车门数量</option><option value="normal">无人售票</option><option value="semi">准无人售票</option></select></label>
      <label>文明标语<select bind:value={form.slogan_mode}><option value="alternate">隔站轮播</option><option value="every_stop">每站轮播</option><option value="off">关闭</option></select></label>
      <label>音量 · {form.volume}%<input type="range" min="0" max="100" bind:value={form.volume}/></label>
    </fieldset>
    <fieldset disabled={!ready || pending}>
      <legend>自动播报与站名后缀</legend>
      <label>提前距离（米）<input type="number" min="0" max="25000" bind:value={form.auto_approach_m}/></label>
      <small>0 关闭距离触发，启用范围为 300 至 25000 米。</small>
      <label><input type="checkbox" bind:checked={form.auto_next}/>起步后播报下一站</label>
      <label><input type="checkbox" bind:checked={form.auto_finish}/>终点前自动使用终到提示</label>
      <div class="wide">
        <span>站名后缀</span>
        <label><input type="checkbox" bind:checked={form.suffix_line}/>公交场站</label>
        <label><input type="checkbox" bind:checked={form.suffix_tourist}/>景区站</label>
        <label><input type="checkbox" bind:checked={form.suffix_viewpoint}/>观景台</label>
      </div>
    </fieldset>
    <fieldset disabled={!ready || pending}>
      <legend>手动报站快捷键</legend>
      {#each keys as key,i}
        <label>{['发车','下一站','到站','终点'][i]}<input bind:value={form[key]} placeholder="Off"/></label>
      {/each}
      <small class="wide">可输入 Num1、Ctrl+F2 等组合键，使用 Off 禁用。各动作请使用不同快捷键。</small>
    </fieldset>
  </form>
  {#if bridge}
    <div class="updates">
      <label><input type="checkbox" checked={auto} disabled={!ready}
        on:change={e=>{bridge.postMessage({op:'autoUpdate',value:e.currentTarget.checked});e.currentTarget.checked=auto}}/>启动游戏时自动更新正式版</label>
      <button on:click={()=>bridge.postMessage({op:'updates'})}>检查更新</button>
    </div>
  {/if}
  <p class:error={failure} role="status">{notice || (bridge?'与编排及素材说明一起保存。':'网页仅导入和导出，不连接本机游戏。')}</p>
  <div class="buttons">
    <input type="file" accept=".json" hidden bind:this={picker} on:change={importFile}/>
    <button disabled={!ready || pending} on:click={()=>picker.click()}>导入 JSON</button>
    <button disabled={!ready} on:click={exportFile}>导出 JSON</button>
    {#if bridge}
      <button class="close" disabled={pending} on:click={reload}>重新载入</button>
      <button class="primary" disabled={!ready || pending} on:click={save}>保存到游戏</button>
    {/if}
  </div>
</dialog>

<style>
  .launch{display:flex;align-items:center;gap:10px}
  .launch span{color:#8ae4c4;font-size:12px}
  .launch span.error{color:#ffc1ac}
  dialog{width:min(760px,94vw);max-height:90vh;border:0;border-radius:16px;padding:22px;color:#192e39;background:#fff}
  dialog::backdrop{background:#071e2b9c}
  dialog button,dialog select{background:white;color:#192e39;border-color:#d3dfe3}
  dialog button.primary{background:#087665;color:white}
  .head,.wide,.buttons,.updates,label{display:flex;align-items:center;gap:12px}
  .wide{grid-column:1/-1;flex-wrap:wrap}
  .updates{justify-content:space-between;margin:14px 0}
  .close{margin-left:auto}
  fieldset{margin:16px 0;padding:12px 16px;border:1px solid #dbe4e6;border-radius:10px;display:grid;grid-template-columns:1fr 1fr;gap:12px 20px}
  legend{font-weight:bold;color:#087665;padding:0 8px}
  label{min-width:0}
  label select,label input:not([type=checkbox]){width:56%;margin-left:auto}
  input{accent-color:#087665}
  p{color:#496570;margin:12px 0;overflow-wrap:anywhere}
  p.error{color:#a3351d}
  @media(max-width:680px){fieldset{grid-template-columns:1fr}.buttons,.head,.updates{flex-wrap:wrap}}
</style>
