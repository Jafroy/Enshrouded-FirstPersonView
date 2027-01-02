'use strict'
const $=s=>document.querySelector(s), fields=Object.entries(schema.properties)
const tabs=['main','camera','diag','about']
const waterFields=fields.filter(([,f])=>f.group===4)
const categories=[
 ['position','pivot forward'],
 ['altitude','height vertical gap limit stairHeight stairSprint attackDrop lookDrop lookReach'],
 ['squat','lower crouchTrim ease lean walk pitch'],
 ['motion',fields.filter(([,f])=>f.group===3||f.id==="run").map(([,f])=>f.id).join(' ')],
 ['waterTab',waterFields.map(([,f])=>f.id).join(' ')]
]
const directions={
 height:'up down',crouchTrim:'up down',forward:'rear front',pivot:'farther',gap:'up',limit:'stronger',
 x:'right',y:'down',rate:'faster',threshold:'wider',ease:'longer',radius:'stronger',stairHeight:'up',stairSprint:'up',
 swimDrop:'down up',diveDrop:'down up',swimSide:'right left',diveSide:'right left',
 swimReach:'front',diveReach:'front',lower:'down',lean:'front',walk:'front',pitch:'down',run:'down',
 attackDrop:'down',lookDrop:'down',lookReach:'front',backWalk:'front',backRun:'front',backDrop:'down',
 rise:'up',travel:'front',drop:'down',start:'later',full:'later',slow:'later',fast:'later'
}
const expected='189a2b130a91ebcd87a5735c48e54ec6f6e29f8c91db6d49c3fece672add8478'
const filename='shroudtopia.json'
let lang=0,tab=0,doc=migrate.load('{}'),v={...doc.values},preset='normal'
let binding=false, directory,handle,changed=false,timer,writing=false,compat='unchecked',notice=window.showDirectoryPicker?'ready':'fallback',badNotice=false
const custom=new Map()
try{lang=Number(localStorage.language)||0;for(const [k,x] of JSON.parse(localStorage.fpv2||'[]'))custom.set(k,x)}catch{}
const t=k=>messages[k][lang]
function el(tag,txt='',cls=''){
 const e=document.createElement(tag);e.className=cls;e.textContent=txt;return e
}
function on(id,fn){
 $('#'+id).onclick=async()=>{try{await fn()}catch(err){failure(err)}}
}
let detail=''
function display(key,bad=false,info=''){
 detail=info
 if(bad)$('#foot').textContent=info
 if(kilnMode&&['ready','rebindHelp'].includes(key))key=bridge?'kDeskHelp':'kHelp'
 notice=key;badNotice=bad
 $('#notice').textContent=t(key);$('#notice').className=bad?'bad':''
}
function failure(e){
 if(e.name==='AbortError'&&!e.bindStage)return
 if(e.bindStage){
  const key=Object.hasOwn(messages,e.message)?e.message:e.name==='SyntaxError'?'format':
   ['NotAllowedError','SecurityError'].includes(e.name)?'permission':'error'
  return display(key==='error'?'linkError':key,true,e.bindStage+' · '+e.name+(key==='error'?' · '+e.message:''))
 }
 if(e.name==='NotFoundError')return display('missing',true)
 if(['NotAllowedError','SecurityError'].includes(e.name))return display('permission',true)
 display(Object.hasOwn(messages,e.message)?e.message:e.name==='SyntaxError'?'format':'error',true)
}
// The Windows host serves only this embedded page. No web server is required.
const bridge=window.fpvDesktop===true?window.chrome.webview:null
let kilnMode=!!bridge,profile=null,copyMode=false,hintPath=''
let pending=null
function nativeCall(op,text){
 if(pending)return Promise.reject(Error('error'))
 return new Promise((resolve,reject)=>{
  pending={resolve,reject}
  try{bridge.postMessage({op,kiln:kilnMode,text})}catch(e){pending=null;reject(e)}
 })
}
if(bridge)bridge.addEventListener('message',({data})=>{
 if(data.quit){
  if(writing||binding)return
  if(!changed||confirm(t('kQuit'))){changed=false;bridge.postMessage({op:'exit'})}
  return
 }
 const req=pending
 if(!req)return
 pending=null
 if(data.error)req.reject(Error(data.error))
 else req.resolve(data)
})

const defaults=()=>({...migrate.defaults(),...(kilnMode?{toggle_key:'DELETE'}:{})})
function loadConfig(source){
 const data=migrate.load(source)
 if(kilnMode&&!data.report.imported.includes('toggle_key'))data.values.toggle_key='DELETE'
 return data
}
const readJson=async(dir,name)=>JSON.parse((await read(await (await existing(dir,name)).getFile())).replace(/^\uFEFF/,''))
async function subdir(dir,...parts){
 for(const part of parts){
  if(!part||/[\\/:]/.test(part)||part==='.'||part==='..')throw Error('kFolder')
  dir=await dir.getDirectoryHandle(part)
 }
 return dir
}
async function resolveProfile(root){
 if(!root.getDirectoryHandle||['library','shroudtopia'].includes(root.name.toLowerCase()))throw Error('kFolder')
 let active,base,meta,mods,path,manual=false,installed=false
 try{
  const installs=await root.getDirectoryHandle('installs')
  const candidates=[]
  for await(const f of installs.values()){
   if(f.kind!=='file'||!f.name.endsWith('.active.json'))continue
   const ref=await readJson(installs,f.name)
   if(!ref.profileId||f.name!==ref.gameId+'.active.json')continue
   const game=await readJson(installs,ref.gameId+'.json')
   if(game.install?.kind==='client'&&game.install.id===ref.gameId)candidates.push(ref)
  }
  if(candidates.length!==1)throw Error('kChoose')
  active=candidates[0]
  if(!['native','z'].includes(active.pathMode))throw Error('kCopy')
  base=await subdir(root,'profiles',active.profileId)
  path=root.name+'/profiles/'+active.profileId+'/config'
 }catch(e){
  if(e.name!=='NotFoundError')throw e
  if(active)throw Error('kFolder')
  let runtime
  try{runtime=await readJson(root,'profile.json')}catch(ex){if(ex.name!=='NotFoundError')throw ex}
  if(runtime){
   if(runtime.pathMode!=='copy'||runtime.configDir!=='profiles/'+runtime.id+'/config')throw Error('kNative')
   base=await subdir(root,'profiles',runtime.id);mods=runtime.mods?.shroudtopia||[]
   active={profileId:runtime.id,generation:runtime.generation,pathMode:'copy'}
   path=root.name+'/'+runtime.configDir
  }else{
   manual=true;base=root
   try{meta=await readJson(root,'meta.json')}catch{throw Error('kFolder')}
   if(meta.id!==root.name)throw Error('kFolder')
   active={profileId:meta.id,pathMode:'manual'}
   path=root.name+'/config'
  }
 }
 if(!mods){
  meta=meta||await readJson(base,'meta.json')
  if(meta.id!==active.profileId||meta.format!==1||!meta.mods)throw Error('kFolder')
  mods=meta.mods.shroudtopia||[]
 }
 const entry=mods.find(m=>m.id==='first_person_view')
 if(!manual&&active.pathMode==='native'&&entry&&/^kdh1:[0-9a-f]{64}$/.test(entry.hash)){
  try{
   const pkg=await subdir(root,'library','shroudtopia',entry.id,entry.version+'+'+entry.hash.slice(5,13))
   const manifest=await readJson(pkg,'mod.json')
   installed=manifest.id===entry.id&&manifest.version===entry.version
  }catch{}
 }
 let dir
 try{dir=await subdir(base,'config','shroudtopia');await existing(dir,filename)}
 catch(e){if(e.name==='NotFoundError')throw Error('kFirst');throw e}
 const stamp=JSON.stringify([active,meta?.generation,mods])
 return {root,dir,stamp,path:path+'/shroudtopia/'+filename,id:active.profileId,manual,installed,
         listed:!!entry,allowed:!!entry&&entry.enabled!==false,version:entry?.version||''}
}
async function verifyProfile(){
 if(!profile)return
 const root=profile.root
 if(root.queryPermission&&await root.queryPermission({mode:'readwrite'})!=='granted')throw Error('permission')
 const now=await resolveProfile(root)
 if(now.stamp!==profile.stamp||directory.isSameEntry&&!await directory.isSameEntry(now.dir))throw Error('kSwitch')
}
function kilnPanel(){
 $('#environment').disabled=binding||writing
 $('#environment').value=kilnMode?'kiln':'classic'
 $('#folder').textContent=t(kilnMode?'kBind':'folder')
 $('#rebind').textContent=t(kilnMode&&bridge?'kAuto':'rebind')
 $('#example').textContent=t(kilnMode?(bridge?'kDesk':'kHelp'):'example')
 $('#rebindHint').textContent=t(kilnMode?(bridge?'kDeskHelp':'kReconnect'):'rebindHelp')
 $('#kFiles').hidden=!kilnMode||!!bridge||!!directory
 $('#kHint').textContent=hintPath||'%LOCALAPPDATA%\\Kiln\\profiles\\<id>\\config\\shroudtopia\\shroudtopia.json'
 $('#save').hidden=copyMode
 $('#download').classList.toggle('copy-mode',copyMode)
 const panel=$('#kStatus')
 panel.hidden=!kilnMode
 if(!kilnMode)return
 if(!profile||!directory){panel.hidden=!copyMode;panel.textContent=copyMode?t('kCopyOnly'):'';return}
 const json=JSON.parse(doc.source.replace(/^\uFEFF/,''))
 const yn=x=>t(x?'kYes':'kNo')
 panel.textContent=[
  'Kiln · '+t(profile.manual?'kManual':'kProfile')+' · '+(profile.name?profile.name+' ('+profile.id+')':profile.id),
  'first_person_view '+profile.version+' · '+t('kInstall')+' '+(profile.installed?t('kYes'):'—'),
  t('kListed')+' '+yn(profile.listed)+' · '+t('kAllow')+' '+yn(profile.allowed),
  'Shroudtopia · '+yn(json.active===true)+' · FirstPersonView · '+yn(json.mods?.FirstPersonView?.active===true),
  t('kWrite')+' · '+t('kRuntime'),profile.path,
  ['INSERT','INS'].includes(v.toggle_key)?t('kInsert'):''
 ].filter(Boolean).join('\n')
}
$('#environment').onchange=e=>{
 if(binding||writing||changed&&!confirm(t('confirm'))){kilnPanel();return}
 clearTimeout(timer)
 kilnMode=e.target.value==='kiln'
 directory=handle=profile=null;copyMode=false;hintPath=''
 changed=false;doc=migrate.load('{}');v=defaults();preset='normal';compat='unchecked'
 display('ready');render()
 if(bridge&&kilnMode)bind(false).catch(failure)
}
function inform(){
 kilnPanel()
 const invalid=migrate.errors(v),found=doc.report.unknown
 $('#path').textContent=directory?t('linked')+' · '+(profile?.path||directory.path||directory.name+'/'+filename):copyMode?filename+' · '+t('kLoadedFile'):''
 $('#folder').disabled=$('#rebind').disabled=writing||binding
 $('main').inert=$('aside').inert=binding
 $('#foot').textContent=badNotice?detail:invalid.length?t('invalid')+' · '+invalid.map(k=>t(schema.properties[k].id)).join(', '):
  found.length?t('unknown')+' · '+found.join(', '):notice==='saved'?t('restart'):''
 $('#compat').textContent=t(compat)
 $('#compat').style.color=compat==='mismatch'?'#ffb088':''
 $('#save').disabled=(!changed&&!doc.report.normalize)||binding||!directory||!!invalid.length||writing
 $('#download').disabled=$('#export').disabled=$('#add').disabled=!!invalid.length
 $('#backup').disabled=!handle
 $('#remove').disabled=!preset.startsWith('u:')
 for(const row of document.querySelectorAll('.row'))row.classList.toggle('bad',invalid.includes(row.dataset.key))
}
function edit(){
 changed=true;preset='custom';$('#preset').value=preset
 display('dirty');inform();clearTimeout(timer)
 if(directory&&!binding&&!migrate.errors(v).length)timer=setTimeout(()=>save().catch(failure),850)
}
function setting(k,f){
 const water=f.group===4,scale=water||f.display==='cm'?100:1
 const units=n=>scale===100?Math.round(n*scale):n
 const title=water?t(f.id.endsWith('Reach')?'waterForward':f.id.endsWith('Drop')?'waterLower':'waterLateral'):t(f.id)
 const row=el('div','','row'),label=el('label',title),control=el('div','','control')
 row.dataset.key=k;label.htmlFor=f.id+'-input'
 const hint=['x','y','hud'].includes(f.id)?'hudHelp':['turn','rate','threshold'].includes(f.id)?'turnHelp':
  ['start','full','slow','fast'].includes(f.id)?'speed':f.id==='ease'?'hint':f.id==='pivot'?'zoom':''
 const direction=(directions[f.id]||'').split(' ').filter(Boolean).map((d,i)=>(i?'− ':d==='wider'&&lang===0?'+':'+ ')+t(d)).join(' / ')
 const description=t('normal')+' '+units(f.default)+' · '+t('range')+' '+units(f.minimum)+'…'+units(f.maximum)+(direction?' · '+direction:'')
 if(f.type==='number')label.append(el('small',description))
 else if(hint)label.append(el('small',t(hint)))
 row.title=title+' · '+(hint?t(hint):f.type==='number'?description:k)
 const input=el(f.enum?'select':'input');input.id=label.htmlFor
 if(f.enum){
  for(const opt of f.enum)input.add(new Option(opt,opt))
  input.value=v[k];input.onchange=()=>{v[k]=input.value;edit()}
 }else if(f.type==='number'){
  const slider=el('input');slider.type='range';input.type='number';input.className='number'
  slider.setAttribute('aria-label',title)
  for(const a of [input,slider]){a.min=units(f.minimum);a.max=units(f.maximum);a.step=units(f.step);a.value=units(v[k])}
  slider.oninput=()=>{input.value=slider.value;v[k]=slider.valueAsNumber/scale;edit()}
  input.oninput=()=>{v[k]=input.valueAsNumber/scale;slider.value=input.value;edit()}
  control.append(slider)
 }else{
  input.type='checkbox';input.checked=v[k]===true
  input.onchange=()=>{v[k]=input.checked;edit()}
 }
 const reset=el('button','↺','reset');reset.title=t('reset');reset.setAttribute('aria-label',t('reset')+' · '+t(f.id))
 reset.onclick=()=>{v[k]=defaults()[k];edit();render()}
 control.append(input,reset);row.append(label,control);return row
}
function render(){
 document.documentElement.lang=['ru','en','fr','de','ja','zh-CN'][lang]
 $('#lang').selectedIndex=lang
 document.querySelectorAll('[data-t]').forEach(x=>x.textContent=t(x.dataset.t))
 $('nav').replaceChildren()
 tabs.forEach((key,i)=>{
  const b=el('button',t(key),i===tab?'chosen':'')
  b.prepend(el('span','0'+(i+1)));b.onclick=()=>{tab=i;render()};$('nav').append(b)
 })
 const select=$('#preset');select.replaceChildren()
 for(const k of ['normal','custom'])select.add(new Option(t(k),k))
 for(const k of custom.keys())select.add(new Option(k,'u:'+k))
 select.value=preset
 const page=tabs[tab]
 $('h1').textContent=t(page)
 $('#dev').hidden=page!=='diag'
 $('#intro').textContent=page==='about'?'':t(['help','speed','readOnly'][tab])
 const list=$('#list');list.replaceChildren()
 function rows(entries){
  let box
  for(const [k,f] of entries){
   if(f.id==='head')continue
   if(!box||['hud','turn','swimReach','diveReach','attackDrop','backWalk','lift','track'].includes(f.id)){
    box=el('div','','card');list.append(box)
    if(f.id==='attackDrop')box.append(el('h3',t('combat')))
    if(f.id==='backWalk')box.append(el('h3',t('reverseTitle')),el('small',t('reverseHelp')))
    if(f.group===4){
     const mode=k.split('_')[0],head=el('div','','water-head')
     const reset=el('button','↺  '+t('reset'))
     reset.onclick=()=>{
      for(const [key,field] of waterFields)if(key.startsWith(mode+'_'))v[key]=field.default
      edit();render()
     }
     head.append(el('h2',t(mode==='swim'?'surfaceTitle':'diveTitle')),reset)
     box.append(head)
    }
   }
   box.append(setting(k,f))
  }
 }
 if(page==='camera'){
  const jump=el('div','','jump');list.append(jump)
  for(const [name,ids] of categories){
   const heading=el('h2',t(name),'category'),link=el('button',t(name))
   link.onclick=()=>heading.scrollIntoView({block:'start'})
   jump.append(link);list.append(heading)
   rows(ids.split(' ').map(id=>fields.find(([,f])=>f.id===id)))
  }
 }else if(page==='about'){
  list.append(el('pre','FirstPersonView 2.0.0-preview.3 · fpv2-6b2124ef-r21\n'+t('author')+' · Jafroy and GPT 6.3 Astra'))
 }else if(page==='main')rows(fields.filter(([,f])=>f.group===0))
 $('#diagnostics').hidden=tabs[tab]!=='diag'
 display(notice,badNotice,detail);inform()
}

const read=async f=>new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(await f.arrayBuffer())
function pick(accept){
 return new Promise((resolve,reject)=>{
  const input=el('input');input.type='file';input.accept=accept
  input.onchange=()=>resolve(input.files[0]);input.oncancel=()=>reject(new DOMException('','AbortError'));input.click()
 })
}
async function inspect(file){
 const hash=[...new Uint8Array(await crypto.subtle.digest('SHA-256',await file.arrayBuffer()))].map(x=>x.toString(16).padStart(2,'0')).join('')
 compat=hash===expected?'match':'mismatch';inform()
}
// Store the capability itself. A displayed path never grants file access.
function folderStore(dir){
 return new Promise((resolve,reject)=>{
  const req=indexedDB.open('FirstPersonView',1)
  req.onupgradeneeded=()=>req.result.createObjectStore('folders')
  req.onerror=req.onblocked=()=>reject(Error('memory'))
  req.onsuccess=()=>{
   const db=req.result
   try{
    const tx=db.transaction('folders',dir?'readwrite':'readonly')
    const store=tx.objectStore('folders')
    const op=dir?store.put(dir,kilnMode?'kiln':'game'):store.get(kilnMode?'kiln':'game')
    tx.oncomplete=()=>{db.close();resolve(op.result)}
    tx.onabort=()=>{db.close();reject(Error('memory'))}
   }catch(e){db.close();reject(e)}
  }
 })
}
// Browsers can restrict direct lookup of executable filenames. Only
// existing entries are considered, and the config is never created here.
async function existing(dir,name){
 try{return await dir.getFileHandle(name)}
 catch(error){
  if(error.name==='TypeError'&&dir.values){
   for await(const entry of dir.values()){
    if(entry.kind==='file'&&entry.name.toLowerCase()===name)return entry
   }
  }
  throw error
 }
}
async function gameFiles(dir){
 try{
  await dir.getFileHandle('enshrouded_000.dat')
  await dir.getFileHandle('enshrouded_001.dat')
  return null
 }catch{
  try{return await dir.getFileHandle('enshrouded.exe')}
  catch(e){
   if(e.name==='NotFoundError')throw Error('wrongFolder')
   throw e
  }
 }
}
async function desktopBind(manual){
 clearTimeout(timer);binding=true;inform()
 try{
  const result=await nativeCall(manual?'browse':'open')
  if(result.cancel){if(changed&&directory)timer=setTimeout(()=>save().catch(failure),850);return}
  const next=loadConfig(result.source)
  directory={path:result.path};profile=kilnMode?result:null
  handle=true;doc=next;v={...doc.values};changed=copyMode=false
  compat='unchecked';preset=fields.every(([k])=>v[k]===defaults()[k])?'normal':'custom'
  display('opened');render()
 }catch(e){directory=profile=null;throw e}
 finally{binding=false;inform()}
}
async function openKilnFile(locate){
 if(binding||writing||directory||!kilnMode||bridge||changed&&!confirm(t('confirm')))return
 binding=true;inform()
 try{
  const file=await pick('.json')
  if(!file||file.size>16*1024*1024)throw Error('format')
  const raw=await read(file)
  const json=JSON.parse(raw.replace(/^\uFEFF/,''))
  if(locate){
   if(file.name.toLowerCase()!=='profile.json'||json?.format!==1||typeof json.configDir!=='string'||
      !json.id||!Array.isArray(json.mods?.shroudtopia)||/[\r\n]/.test(json.configDir))throw Error('kFolder')
   const dir=json.configDir.replaceAll('/','\\').replace(/\\+$/,'')
   hintPath=(json.pathMode==='copy'?'Enshrouded\\kiln\\':'')+dir+'\\shroudtopia\\'+filename
   display('kSteps');return
  }
  if(file.name.toLowerCase()!==filename||!json?.mods||!Object.hasOwn(json.mods,'FirstPersonView')&&typeof json.active!=='boolean')throw Error('kFileError')
  const next=loadConfig(raw)
  clearTimeout(timer);doc=next;v={...doc.values};preset='custom';changed=false
  handle=file;profile=directory=null;copyMode=true
  display('kLoadedFile');render()
 }finally{binding=false;inform()}
}
on('kOpenFile',()=>openKilnFile(false))
on('kLocate',()=>openKilnFile(true))
async function bind(manual){
 if(writing||binding||changed&&!confirm(t('confirm')))return
 if(bridge)return desktopBind(manual)
 if(typeof window.showDirectoryPicker!=='function')return display('fallback',true)
 clearTimeout(timer);binding=true;inform()
 let stage=manual?'showDirectoryPicker':'IndexedDB'
 try{
  const mode={mode:'readwrite'}
  let dir
  if(manual){
   try{dir=await window.showDirectoryPicker(mode)}
   catch(e){
    if(e.name!=='TypeError')throw e
    dir=await window.showDirectoryPicker()
   }
  }
  else{
   try{dir=await folderStore()}catch{throw Error('memory')}
   if(!dir)throw Error('rebindHelp')
   if(dir.kind&&dir.kind!=='directory')throw Error('memory')
  }
  stage='requestPermission'
  if(dir.queryPermission&&await dir.queryPermission(mode)!=='granted'){
   if(!dir.requestPermission||await dir.requestPermission(mode)!=='granted')throw Error('permission')
  }
  stage='Enshrouded · .dat / .exe'
  const root=dir
  stage=kilnMode?'Kiln':'Enshrouded'
  profile=kilnMode?await resolveProfile(dir):null
  if(profile&&!dir.queryPermission)throw Error('permission')
  if(profile)dir=profile.dir
  const exe=kilnMode?null:await gameFiles(dir)
  stage=filename
  let file
  try{file=await (await existing(dir,filename)).getFile()}
  catch(e){if(e.name==='NotFoundError')throw Error('missing');throw e}
  stage=filename+' · UTF-8'
  const text=await read(file)
  stage=filename+' · JSON'
  const next=loadConfig(text)
  stage='IndexedDB'
  let status='opened'
  if(manual)try{await folderStore(root)}catch{status='temporary'}
  copyMode=false;hintPath='';directory=dir;handle=file;doc=next;v={...doc.values};changed=false;preset=fields.every(([k,f])=>v[k]===defaults()[k])?'normal':'custom'
  stage='Config Tool'
  compat='unchecked';display(status);render()
  if(kilnMode)return
  // Hash verification is independent of permission to edit the JSON.
  try{
   const binary=exe||await dir.getFileHandle('enshrouded.exe')
   await inspect(await binary.getFile())
  }catch{compat='unchecked'}
 }catch(e){
  if(e.name==='AbortError'&&stage==='showDirectoryPicker'){if(changed)edit();return}
  directory=handle=profile=null;compat='unchecked'
  const problem=Error(e.message||String(e))
  problem.name=e.name||'Error';problem.bindStage=stage
  throw problem
 }finally{binding=false;inform()}
}
async function write(f,text,expectedSource){
 const w=await f.createWritable({mode:'exclusive'})
 try{
  await w.write(text)
  if(expectedSource!==undefined&&await read(await f.getFile())!==expectedSource)throw Error('changed')
  await w.close()
 }catch(err){await w.abort().catch(()=>{});throw err}
}
async function save(){
 if(writing||binding||!directory)return
 clearTimeout(timer)
 if(migrate.errors(v).length)throw Error('invalid')
 if(!changed&&!doc.report.normalize)return
 const output=doc.serialize(v)
 if(output===doc.source){changed=false;inform();return display('opened')}
 writing=true;inform()
 try{
  if(bridge)await nativeCall('save',output)
  else{
  await verifyProfile()
  const file=await existing(directory,filename)
  if(await read(await file.getFile())!==doc.source)throw Error('changed')
  const bak=await directory.getFileHandle(filename+'.fpv-'+Date.now()+'-'+crypto.randomUUID().slice(0,6)+'.bak',{create:true})
  await write(bak,doc.source,'')
  if(await read(await bak.getFile())!==doc.source)throw Error('error')
  await verifyProfile()
  await write(file,output,doc.source)
  }
  doc=loadConfig(output)
  changed=fields.some(([key])=>v[key]!==doc.values[key])
  if(changed)edit();else display('saved')
 }catch(err){if((kilnMode&&!bridge)||['kSwitch','changed','kFirst','missing'].includes(err.message)||err.name==='NotFoundError')directory=profile=null;throw err}finally{writing=false;inform()}
}
function download(name,data){
 const a=el('a')
 a.href=URL.createObjectURL(new Blob([typeof data==='string'?data:JSON.stringify(data,null,2)],{type:'application/json'}))
 a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(a.href),5000)
}
on('folder',()=>bind(true));on('rebind',()=>bind(false))
on('save',save);on('backup',()=>download(filename+'.bak',doc.source))
on('download',()=>{
 download(filename,doc.serialize(v))
 if(copyMode){display('kDownloaded');inform()}
})
on('check',async()=>inspect(await pick('.exe')))
on('log',async()=>{$('#preview').textContent=(await (await pick('.log,.txt')).text()).slice(-18000)})
on('report',()=>download('FPV-report.json',{build:'fpv2-6b2124ef-r21',environment:kilnMode?'Kiln':'Shroudtopia',profile:profile?.id,config:profile?.path,listed:profile?.listed,allowed:profile?.allowed,runtime:null,compatibility:compat,expectedSHA256:expected,source:doc.report,invalid:migrate.errors(v),settings:v,bodyTurn:v.body_turn_to_camera_enabled?'enabled':'disabled'}))
$('#lang').onchange=e=>{lang=e.target.selectedIndex;try{localStorage.language=lang}catch{}render()}

function replace(values,name='custom'){
 values.hide_head=true
 if(migrate.errors(values).length)throw Error('invalid')
 v={...values};edit();preset=name;render()
}
$('#preset').onchange=e=>{
 const id=e.target.value
 if(id==='custom'){preset=id;inform();return}
 if(!confirm(t('confirm'))){render();return}
 if(id.startsWith('u:'))return replace({...defaults(),...custom.get(id.slice(2))},id)
 if(id==='normal')replace(defaults(),id)
}
function persist(){localStorage.fpv2=JSON.stringify([...custom]);render()}
on('add',()=>{
 const name=prompt(t('name'))?.trim()
 if(!name||custom.has(name)&&!confirm(t('confirm')))return
 custom.set(name,{...v});preset='u:'+name;persist()
})
on('remove',()=>{if(confirm(t('confirm'))){custom.delete(preset.slice(2));preset='custom';persist()}})
on('export',()=>download('FirstPersonView.json',{schema:2,settings:v}))
on('import',async()=>{
 const raw=await read(await pick('.json'))
 const p=JSON.parse(raw.replace(/^\uFEFF/,''))
 if(p?.mods?.FirstPersonView){
  const legacy=loadConfig(raw)
  if(legacy.report.invalid.length)throw Error('invalid')
  if(confirm(t('confirm'))){
   if(!directory){doc=legacy;handle=true;copyMode=kilnMode&&!bridge}
   replace(legacy.values)
  }
  return
 }
 if(p?.schema!==2||!p.settings||typeof p.settings!=='object'||Array.isArray(p.settings)||!fields.some(([k])=>Object.hasOwn(p.settings,k)))throw Error('invalid')
 const imported=Object.fromEntries(fields.map(([k,f])=>[k,Object.hasOwn(p.settings,k)?p.settings[k]:['stairHeight','stairSprint'].includes(f.id)?f.default:v[k]]))
 if(migrate.errors(imported).length)throw Error('invalid')
 if(confirm(t('confirm')))replace(imported)
})
on('all',()=>{if(confirm(t('confirm')))replace(defaults(),'normal')})
if(!bridge)window.onbeforeunload=e=>{if(changed||writing){e.preventDefault();e.returnValue=''}}
render()
if(bridge){v=defaults();display('kDeskHelp');bind(false).catch(failure)}
