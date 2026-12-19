import assert from 'node:assert/strict'
import fs from 'node:fs'
import vm from 'node:vm'
const html=fs.readFileSync('ConfigTool/FPVConfigTool.html','utf8')
assert.deepEqual(fs.readdirSync('ConfigTool'),['FPVConfigTool.html'])
assert.doesNotMatch(html,/<script[^>]+src=|<link\b|fetch\s*\(|@import|\bid="(?:file|auto|schema)"|water-summary/i)
assert.equal(JSON.parse(fs.readFileSync('config/mod.json')).version,'1.10.34-1')
assert.doesNotMatch(html,/fpv2-|2\.0\.0-preview|@FPV_VERSION@/)
const scripts=Object.fromEntries([...html.matchAll(/<script id="(\w+)-code">([\s\S]*?)<\/script>/g)].map(m=>[m[1],m[2]]))
for(const key of ['schema','locale','migrate'])vm.runInThisContext(scripts[key])
const fresh=migrate.defaults()
assert.ok(!Object.keys(fresh).some(k=>k.startsWith('diagnostics_')||k==='log_level'))
const retired=migrate.load('{"mods":{"FirstPersonView":{"diagnostics_enabled":true,"log_level":"TRACE","diagnostics_camera":true}}}')
assert.deepEqual(retired.values,fresh)
assert.deepEqual(retired.report.unknown,[])
assert.ok(retired.serialize(fresh).includes('"diagnostics_enabled":true,"log_level":"TRACE","diagnostics_camera":true'))
assert.deepEqual(fresh,JSON.parse(fs.readFileSync('config/defaults.json')))
for(const [k,f] of Object.entries(schema.properties)){
 assert.equal(messages[f.id].length,6)
 assert.equal(typeof fresh[k],f.type)
 assert.ok(migrate.errors({...fresh,[k]:null}).includes(k))
 if(f.type==='number'){
  for(const x of [NaN,Infinity,-Infinity,f.minimum-0.01,f.maximum+0.01])assert.ok(migrate.errors({...fresh,[k]:x}).includes(k))
 }
 if(f.alias)assert.equal(migrate.load(JSON.stringify({mods:{FirstPersonView:{[f.alias]:f.default}}})).report.aliases.length,1)
}
for(const v of Object.values(messages))assert.ok(v.length===6&&v.every(s=>s.length>0))
const source='\ufeff{"steam":1234567890123456789012,"mods":{"abc":{"x":"\\"{}"},"FirstPersonView":{"unknown":[{},2,1.00],"eye_forward_offset":0.1,"toggle_key":"ins"}}}'
let doc=migrate.load(source)
assert.equal(doc.values.camera_eye_forward_offset,.1)
assert.equal(doc.values.toggle_key,'INS')
assert.equal(doc.values.crouch_eye_height_offset_m,-.05)
assert.equal(migrate.load(doc.serialize({...doc.values,crouch_eye_height_offset_m:0})).values.crouch_eye_height_offset_m,0)
const output=doc.serialize(doc.values)
assert.ok(output.includes('1234567890123456789012')&&output.includes('"unknown":[{},2,1.00]'))
assert.equal(migrate.load(output).serialize(doc.values),output)
for(const text of ['{}','{"mods":{}}','{"mods":{"Other":1}}']){
 const raw=migrate.load(text).serialize(fresh)
 assert.deepEqual(migrate.load(raw).values,fresh)
}
for(const text of ['\n','{','{"mods":0}','{"mods":[]}','{"mods":null}','{"mods":{"FirstPersonView":false}}','{"mods":{},"mods":{}}','{"mods":{"FirstPersonView":{"fpv_schema":99}}}'])assert.throws(()=>migrate.load(text))
assert.throws(()=>doc.serialize({...fresh,toggle_key:'bad-key'}))
for(const file of process.argv.slice(2)){
 const data=migrate.load(fs.readFileSync(file,'utf8'))
 assert.deepEqual(data.report.invalid,[])
 assert.deepEqual(migrate.load(data.serialize(data.values)).values,data.values)
 console.log('OK supplied config, imported',data.report.imported.length,'preserved',data.report.unknown.length)
}
console.log('OK settings, schema, aliases, invalid JSON, lossless editing, six locales')

// Exercise view logic and a file-handle double with no browser privileges.
class Element {
 constructor(){this.dataset={};this.style={};this.classList={toggle(){}};this.children=[]}
 add(x){this.children.push(x)}
 append(...x){this.children.push(...x)}
 prepend(x){this.children.unshift(x)}
 replaceChildren(){this.children=[]}
 setAttribute(){}
}
const nodes=new Map()
function q(key){if(!nodes.has(key))nodes.set(key,new Element());return nodes.get(key)}
const document={querySelector:q,querySelectorAll:()=>[],documentElement:{},createElement:()=>new Element()}
const legacy=migrate.load('{"mods":{"FirstPersonView":{"hideHead":false,"hide_head":false}}}')
assert.equal(legacy.values.hide_head,true)
assert.deepEqual([...(Object.entries(JSON.parse(legacy.serialize({...fresh,hide_head:false})).mods.FirstPersonView).filter(([k])=>k.startsWith('hide')).map(([,v])=>v))],[true,true])
const filename='shroudtopia.json'
const files=new Map([[filename,source],['enshrouded.exe','test']])
let permission='granted',requests=0,picks=0,stored,selected
function folder(name,files){
 return {name,queryPermission:async()=>permission,requestPermission:async()=>{requests++;return permission==='prompt'?'granted':'denied'},
 async getFileHandle(name,opts){
  if(!files.has(name)){
   if(!opts?.create)throw new DOMException('missing','NotFoundError')
   files.set(name,'')
  }
  return {getFile:async()=>new File([files.get(name)],name),
   createWritable:async()=>{let content;return {async write(data){content=data},async close(){files.set(name,content)},async abort(){}}}}
 }}
}
selected=folder('Enshrouded',files)
const indexedDB={open(){
 const req={result:{close(){},transaction(){
  const tx={objectStore:()=>({get:()=>({result:stored}),put:v=>{stored=v;return {}}})}
  queueMicrotask(()=>tx.oncomplete());return tx
 }}}
 queueMicrotask(()=>req.onsuccess());return req
}}
let ctx
const run=s=>vm.runInContext(s,ctx)
function boot(){
 nodes.clear()
 ctx=vm.createContext({document,schema,migrate,messages,Option:class{},localStorage:{},confirm:()=>true,indexedDB,
 window:{showDirectoryPicker:async()=>{picks++;return selected}},TextDecoder,crypto,setTimeout,clearTimeout})
 run(scripts.app)
}
boot()
assert.doesNotMatch(html,/id="compare"|Сравнить с балансом|'balanced'|'immersive'|'minimal'/)
assert.equal(fresh.body_turn_to_camera_enabled,true)
assert.equal(fresh.stamina_hud_pin_left_enabled,true)
assert.equal(run('preset'),'normal')
const explicit=migrate.load('{"mods":{"FirstPersonView":{"stamina_hud_pin_left_enabled":false,"body_turn_to_camera_enabled":false}}}')
assert.ok(!explicit.values.body_turn_to_camera_enabled&&!explicit.values.stamina_hud_pin_left_enabled)
run("custom.set('local',{...v,body_turn_to_camera_enabled:false,stamina_hud_pin_left_enabled:false,toggle_key:'F9',dive_camera_side_m:.12});render()")
q('#preset').onchange({target:{value:'u:local'}})
assert.equal(run('v.toggle_key'),'F9')
q('#preset').onchange({target:{value:'normal'}})
assert.deepEqual(JSON.parse(run('JSON.stringify(v)')),fresh)
assert.ok(run("custom.has('local')"))
const rows=()=>q('#list').children.flatMap(b=>b.children).filter(r=>r.dataset?.key)
for(let i=0;i<6;i++){
 q('#lang').onchange({target:{selectedIndex:i}})
 assert.equal(q('nav').children.length,4)
 for(const [index,b] of [...q('nav').children].entries()){
  b.onclick()
  assert.equal(q('#dev').hidden,index!==2)
  if(index===3){
   assert.match(q('#list').children[0].textContent,/^FirstPersonView 1\.10\.34-1\n.*Jafroy and GPT 6.3 Astra/)
   continue
  }
  const expected=Object.entries(schema.properties).filter(([,f])=>f.id!=='head'&&(index===0?f.group===0:index===1?f.group>=1&&f.group<=4:f.group===5)).map(([k])=>k)
  assert.deepEqual(rows().map(r=>r.dataset.key).sort(),expected.sort())
  if(index===1)assert.equal(q('#list').children.filter(e=>e.className==='category').length,5)
  for(const row of rows()){
   const f=schema.properties[row.dataset.key]
   if(f.type==='number'){
    assert.ok(run('directions.'+f.id))
    assert.ok(row.children[0].children[0].textContent.includes(messages.range[i]))
   }
  }
 }
}
await q('#rebind').onclick();assert.equal(run('notice'),'rebindHelp')
await q('#folder').onclick();assert.equal(run('notice'),'opened')
assert.equal(files.size,2)
assert.equal(run('compat'),'mismatch')
if(process.env.FPV_TEST_EXE){
 ctx.exe=new File([fs.readFileSync(process.env.FPV_TEST_EXE)],'enshrouded.exe')
 await run('inspect(exe)')
 assert.equal(run('compat'),'match')
}
assert.equal(run('v.toggle_key'),'INS')
q('nav').children[1].onclick()
const edits={}
for(const row of rows()){
 const key=row.dataset.key,f=schema.properties[key],input=row.children[1].children.at(-2)
 if(f.type==='number'){
  const cm=f.group===4||f.display==='cm'
  const value=Number(input.value)+(f.default===f.maximum?-1:1)*Number(input.step)
  input.valueAsNumber=value;input.value=String(value);input.oninput()
  edits[key]=value/(cm?100:1)
 }else{input.checked=!input.checked;input.onchange();edits[key]=input.checked}
}
await new Promise(r=>setTimeout(r,950))
assert.equal(run('notice'),'saved')
assert.equal([...files.values()][2],source)
const saved=migrate.load(files.get(filename))
for(const [k,v] of Object.entries(edits))assert.equal(saved.values[k],v,k)
assert.ok(saved.source.includes('1234567890123456789012'))
boot();permission='prompt';await q('#rebind').onclick()
assert.equal(picks,1);assert.equal(requests,1);assert.equal(run('notice'),'opened')
assert.equal(run('v.backward_run_forward_m'),edits.backward_run_forward_m)
q('nav').children[1].onclick()
const water=q('#list').children.filter(b=>b.children[0]?.className==='water-head')
water[0].children[0].children[1].onclick()
assert.equal(run('v.swim_camera_forward_m'),.85)
assert.equal(run('v.dive_camera_side_m'),edits.dive_camera_side_m)
files.set(filename,'{}');await q('#save').onclick()
assert.equal(run('notice'),'changed');assert.equal(files.get(filename),'{}')
permission='denied';await q('#rebind').onclick();assert.equal(run('notice'),'permission')
permission='granted';files.set(filename,'{');await q('#folder').onclick()
assert.equal(run('notice'),'format');assert.ok(q('#save').disabled)
files.delete(filename);await q('#folder').onclick();assert.equal(run('notice'),'missing');assert.ok(!files.has(filename))
files.delete('enshrouded.exe');await q('#folder').onclick();assert.equal(run('notice'),'wrongFolder')
const realFiles=new Map([[filename,source],['enshrouded_000.dat',''],['enshrouded_001.dat','']])
const gameFolder=folder('Enshrouded',realFiles)
selected={...gameFolder,async getFileHandle(name,opts){
 if(name.endsWith('.exe'))throw new TypeError('Name is not allowed')
 return gameFolder.getFileHandle(name,opts)
}}
await q('#folder').onclick()
assert.equal(run('notice'),'opened');assert.equal(run('compat'),'unchecked')
assert.equal(run('v.toggle_key'),'INS')
boot();await q('#rebind').onclick()
assert.equal(run('notice'),'opened')
run('v.stamina_hud_position_x=719;edit()')
await q('#save').onclick()
assert.equal(migrate.load(realFiles.get(filename)).values.stamina_hud_position_x,719)
selected={...gameFolder,async getFileHandle(name,opts){
 if(name===filename)throw new TypeError('fixture failure')
 return gameFolder.getFileHandle(name,opts)
}}
await q('#folder').onclick()
assert.match(q('#foot').textContent,/shroudtopia.json.*TypeError.*fixture failure/)
assert.ok(!q('#foot').textContent.includes(messages.restart[0]))
selected=folder('Other',new Map([['enshrouded.exe','test'],[filename,'{}']]))
await q('#folder').onclick();boot();await q('#rebind').onclick()
assert.ok(q('#path').textContent.includes('Other/shroudtopia.json'))
run("download=(name,data)=>globalThis.received={name,data}")
await q('#report').onclick();assert.equal(ctx.received.data.build,'1.10.34-1')
await q('#export').onclick();assert.equal(ctx.received.data.schema,2)
ctx.incoming=new File([JSON.stringify({schema:2,settings:{hide_head:false,stamina_hud_position_x:815}})],'profile.json')
run('pick=async()=>incoming')
await q('#import').onclick()
assert.ok(run('v.hide_head&&v.stamina_hud_position_x===815'))
await q('#save').onclick()
ctx.incoming=new File([source],filename)
await q('#import').onclick()
assert.equal(run('v.camera_eye_forward_offset'),.1)
await q('#save').onclick()
run('window.showDirectoryPicker=null');await q('#folder').onclick();assert.equal(run('notice'),'fallback')
console.log('OK standalone HTML, 24 localized tabs, all camera fields, manual/reconnect, permissions, autosave, backup, conflict and missing files')

// Real files in an isolated fixture. Only the picker and handles are adapters.
if(process.argv[2]){
 const tmp=fs.mkdtempSync('build/config-test-')
 const target=tmp+'/'+filename
 fs.copyFileSync(process.argv[2],target)
 const original=fs.readFileSync(target)
 fs.writeFileSync(tmp+'/enshrouded.exe','fixture')
 selected={name:'Fixture',async getFileHandle(name,options){
  const path=tmp+'/'+name
  if(options?.create)fs.writeFileSync(path,'',{flag:'wx'})
  return {getFile:async()=>new File([fs.readFileSync(path)],name),
   createWritable:async()=>{let content;return {async write(data){content=data},async close(){fs.writeFileSync(path,content)},async abort(){}}}}
 }}
 boot();await q('#folder').onclick()
 assert.equal(run('notice'),'opened')
 assert.deepEqual(fs.readFileSync(target),original)
 run('v.camera_eye_height_offset=.17;v.stamina_hud_position_x=742;v.stamina_hud_position_y=531;edit()')
 await new Promise(r=>setTimeout(r,1000))
 assert.equal(run('notice'),'saved')
 const bak=fs.readdirSync(tmp).find(name=>name.endsWith('.bak'))
 assert.deepEqual(fs.readFileSync(tmp+'/'+bak),original)
 boot();await q('#rebind').onclick()
 assert.ok(run('v.camera_eye_height_offset===.17&&v.stamina_hud_position_x===742&&v.stamina_hud_position_y===531'))
 console.log('OK disk fixture: read, autosave, exact backup, coordinates, restart')
}

// Kiln permissions and profile isolation, using directory handles only.
function treeFolder(name,docs={},children={}){
 const files=new Map(Object.entries(docs))
 return {...folder(name,files),files,
  async *values(){for(const key of files.keys())yield {name:key,kind:'file'}},
  async getDirectoryHandle(key){
   if(Object.hasOwn(children,key))return children[key]
   throw new DOMException('missing','NotFoundError')
  }}
}
const first='first_person_view'
const pkg={id:first,enabled:true,version:'1.10.34-1',hash:'kdh1:'+'0'.repeat(64)}
const meta={format:1,id:'fpv-test',generation:2,mods:{shroudtopia:[pkg]}}
const active={profileId:'fpv-test',gameId:'client',generation:5,pathMode:'native'}
const targetSettings='{"active":true,"mods":{"Extra":{"number":123456789012345678901},"FirstPersonView":{"active":false,"toggle_key":"F10","future":1.00}}}'
const kdir=treeFolder('shroudtopia',{[filename]:targetSettings})
const pdir=treeFolder('fpv-test',{'meta.json':JSON.stringify(meta)},{config:treeFolder('config',{},{shroudtopia:kdir})})
const installs=treeFolder('installs',{'client.active.json':JSON.stringify(active),'client.json':'{"install":{"kind":"client","id":"client"}}'})
const manifest=treeFolder(pkg.version+'+00000000',{'mod.json':JSON.stringify(pkg)})
const library=treeFolder('library',{[filename]:'never touch'},{
 shroudtopia:treeFolder('shroudtopia',{},{[first]:treeFolder(first,{},{[manifest.name]:manifest})})
})
selected=treeFolder('Kiln',{},{installs,library,profiles:treeFolder('profiles',{},{'fpv-test':pdir})})
permission='granted';boot()
function changeMode(value){q('#environment').onchange({target:{value}})}
changeMode('kiln')
await q('#folder').onclick()
assert.equal(run('notice'),'opened')
assert.equal(run('profile.id'),'fpv-test')
assert.equal(run('profile.allowed'),true)
assert.equal(run('profile.installed'),true)
assert.equal(run('loadConfig("{}").values.toggle_key'),'DELETE')
assert.equal(run('v.toggle_key'),'F10')
assert.equal(run('v.active'),false)
for(let i=0;i<6;i++){
 q('#lang').onchange({target:{selectedIndex:i}})
 assert.ok(q('#kStatus').textContent.includes(messages.kRuntime[i]))
}
run('v.toggle_key="DELETE";edit()');await q('#save').onclick()
assert.equal(run('notice'),'saved')
assert.equal([...kdir.files.values()][1],targetSettings)
assert.ok(kdir.files.get(filename).includes('123456789012345678901')&&kdir.files.get(filename).includes('1.00'))
assert.equal(JSON.parse(kdir.files.get(filename)).mods.FirstPersonView.active,false)
const kept=kdir.files.get(filename)
installs.files.set('client.active.json',JSON.stringify({...active,generation:6}))
run('v.active=true;edit()');await q('#save').onclick()
assert.equal(run('notice'),'kSwitch');assert.equal(kdir.files.get(filename),kept)
const setEntry=entry=>pdir.files.set('meta.json',JSON.stringify({...meta,mods:{shroudtopia:entry?[entry]:[]}}))
setEntry({...pkg,enabled:false})
await q('#folder').onclick()
assert.ok(run('profile.installed&&profile.listed&&!profile.allowed'))
setEntry(null);await q('#folder').onclick()
assert.ok(run('!profile.listed&&!profile.allowed'))
setEntry(pkg)
kdir.files.delete(filename);await q('#folder').onclick()
assert.equal(run('notice'),'kFirst');assert.ok(!kdir.files.has(filename))
kdir.files.set(filename,'{');await q('#folder').onclick()
assert.equal(run('notice'),'format');assert.equal(kdir.files.get(filename),'{')
kdir.files.set(filename,kept);await q('#folder').onclick()
assert.equal(run('v.toggle_key'),'DELETE')
assert.ok(run('profile.allowed&&profile.installed'))
selected=library;await q('#folder').onclick();assert.equal(run('notice'),'kFolder')
assert.equal(library.files.get(filename),'never touch')
selected=pdir;await q('#folder').onclick();assert.ok(run('profile.manual'))
permission='denied';run('v.active=true;edit()');await q('#save').onclick()
assert.equal(run('notice'),'permission');assert.equal(kdir.files.get(filename),kept)
permission='granted'
selected=treeFolder('kiln',{'profile.json':JSON.stringify({...meta,pathMode:'copy',configDir:'profiles/fpv-test/config'})},
 {profiles:treeFolder('profiles',{},{'fpv-test':pdir})})
await q('#folder').onclick();assert.equal(run('notice'),'opened')
assert.equal(run('profile.path'),'kiln/profiles/fpv-test/config/shroudtopia/shroudtopia.json')
changeMode('classic');assert.equal(run('directory'),null);assert.equal(run('v.toggle_key'),'INSERT')
console.log('OK Kiln native, manual, copy, six languages, user-disabled, permission loss, profile change, backups, Library isolation')

// A standard input opens one file without a directory grant or write capability.
boot();changeMode('kiln')
ctx.chosenFile=new File([JSON.stringify({format:1,id:'a',pathMode:'native',configDir:'C:\\Data\\profiles\\a\\config',mods:{shroudtopia:[]}})],'profile.json')
run('pick=async()=>chosenFile')
await q('#kLocate').onclick()
assert.equal(run('hintPath'),'C:\\Data\\profiles\\a\\config\\shroudtopia\\shroudtopia.json')
assert.equal(run('directory'),null)
ctx.chosenFile=new File([targetSettings],filename)
await q('#kOpenFile').onclick()
assert.equal(run('notice'),'kLoadedFile')
assert.equal(run('copyMode&&!directory&&v.toggle_key==="F10"'),true)
assert.ok(q('#save').disabled&&q('#save').hidden)
run('v.toggle_key="DELETE";edit();download=(name,text)=>{globalThis.copyText=text}')
await q('#download').onclick()
assert.ok(run('copyText.includes("123456789012345678901")&&copyText.includes("1.00")&&doc.source!==copyText'))
assert.equal(run('doc.source'),targetSettings)
ctx.chosenFile=new File([targetSettings],'wrong.json')
await q('#kOpenFile').onclick()
assert.equal(run('notice'),'kFileError')
assert.equal(run('doc.source'),targetSettings)
changeMode('classic');assert.equal(run('copyMode'),false)
console.log('OK file-only Kiln mode, path hint, safe copy, no direct writes')

// Simulate the restricted Windows host. It chooses the target, never the web page.
nodes.clear()
let receive, written='', errorKey
const host={addEventListener(_,fn){receive=fn},postMessage(msg){
 assert.ok(!('path' in msg))
 const data=msg.op==='open'?{source:targetSettings,id:'test',name:'Test',path:'x/profile/shroudtopia.json',allowed:true,listed:true,version:'v'}:errorKey?{error:errorKey}:{}
 if(msg.op==='save'&&!errorKey)written=msg.text
 queueMicrotask(()=>receive({data}))
}}
ctx=vm.createContext({document,schema,migrate,messages,Option:class{},localStorage:{},confirm:()=>true,indexedDB,
 window:{fpvDesktop:true,chrome:{webview:host}},TextDecoder,crypto,setTimeout,clearTimeout})
run(scripts.app)
await new Promise(r=>setTimeout(r,5))
assert.equal(run('notice'),'opened');assert.equal(run('profile.id'),'test')
assert.equal(written,'')
run('v.toggle_key="DELETE";edit()')
await new Promise(r=>setTimeout(r,960))
assert.equal(run('notice'),'saved');assert.ok(written.includes('123456789012345678901')&&written.includes('DELETE'))
errorKey='kRunning';run('v.toggle_key="F9";edit()');await q('#save').onclick()
assert.equal(run('notice'),'kRunning');assert.ok(run('!!directory&&changed'))
errorKey='kSwitch';await q('#save').onclick()
assert.equal(run('notice'),'kSwitch');assert.equal(run('directory'),null)
assert.ok(!written.includes('F9'))
console.log('OK Windows auto-open, autosave, game running, stale profile and restart safety')
