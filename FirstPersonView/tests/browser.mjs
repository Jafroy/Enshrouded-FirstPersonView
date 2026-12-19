import fs from 'node:fs'
import {pathToFileURL} from 'node:url'
import {resolve} from 'node:path'
import {execFileSync} from 'node:child_process'
import assert from 'node:assert/strict'
const edge=process.argv[2]||'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'
const original=resolve('ConfigTool/FPVConfigTool.html')
const folder=fs.mkdtempSync(resolve('build/edge-test-'))
function dom(path){
 return execFileSync(edge,['--headless=new','--disable-gpu','--no-first-run','--disable-background-networking','--no-default-browser-check','--user-data-dir='+folder,'--virtual-time-budget=240000','--dump-dom',pathToFileURL(path).href],{encoding:'utf8',windowsHide:true,timeout:30000,maxBuffer:3000000})
}
const initial=dom(original)
assert.ok(initial.includes('class="row"')&&initial.includes('Привязать папку игры'))
console.log('Edge file:// original OK')
async function probe(){
 const result=document.createElement('output')
 document.body.prepend(result)
 const keepAlive=setInterval(()=>result.getBoundingClientRect(),1)
 try{
  document.querySelector('#lang').selectedIndex=0
  document.querySelector('#lang').dispatchEvent(new Event('change'))
  const opts=document.querySelector('#preset')
  if(opts.options.length!==2||opts.options[0].text!=='По умолчанию')throw Error('presets')
  const label=document.querySelector('label[for="threshold-input"]')
  if(label.firstChild.textContent!=='Угол начала поворота тела за камерой, °'||label.querySelector('small').textContent!=='По умолчанию 45 · Диапазон 5…179 · +больше запас при повороте')throw Error('threshold')
  for(const id of ['turn','hud'])document.querySelector('#'+id+'-input').click()
  opts.value='normal';window.confirm=()=>true;opts.dispatchEvent(new Event('change'))
  for(const id of ['turn','hud'])if(!document.querySelector('#'+id+'-input').checked)throw Error(id)
  for(let i=0;i<6;i++){
   document.querySelector('#lang').selectedIndex=i
   document.querySelector('#lang').dispatchEvent(new Event('change'))
   for(let j=0;j<4;j++){
    document.querySelectorAll('nav button')[j].click()
    if(document.documentElement.scrollWidth>innerWidth+2)throw Error('overflow '+i+' '+j)
    if(j===1&&document.querySelectorAll('.row').length!==36)throw Error('camera')
   }
  }
  const mode=document.querySelector('#environment')
  mode.value='kiln';mode.dispatchEvent(new Event('change'))
  if(!kilnMode||v.toggle_key!=='DELETE')throw Error('Kiln defaults')
  const inputClick=HTMLInputElement.prototype.click
  HTMLInputElement.prototype.click=function(){
   if(this.type!=='file')return inputClick.call(this)
   const f=new DataTransfer()
   f.items.add(new File(['{"active":true,"mods":{"FirstPersonView":{"toggle_key":"F10"}}}'],'shroudtopia.json'))
   this.files=f.files;this.dispatchEvent(new Event('change'))
  }
  await document.querySelector('#kOpenFile').onclick()
  HTMLInputElement.prototype.click=inputClick
  if(!copyMode||directory||v.toggle_key!=='F10'||!document.querySelector('#save').hidden)throw Error('file mode')
  for(let i=0;i<6;i++){
   document.querySelector('#lang').selectedIndex=i
   document.querySelector('#lang').dispatchEvent(new Event('change'))
   if(document.documentElement.scrollWidth>innerWidth+2||!document.querySelector('#kStatus').textContent.includes(messages.kCopyOnly[i]))throw Error('file layout '+i)
  }
  const dir=(name,files={},dirs={})=>({name,kind:'directory',queryPermission:async()=>'granted',
    async getDirectoryHandle(k){if(dirs[k])return dirs[k];throw new DOMException('missing','NotFoundError')},
    async getFileHandle(k){if(files[k])return {getFile:async()=>new File([JSON.stringify(files[k])],k)};throw new DOMException('missing','NotFoundError')}
  })
  const cfg=dir('shroudtopia',{'shroudtopia.json':{active:true,mods:{FirstPersonView:{active:true}}}})
  const p=dir('play',{'meta.json':{format:1,id:'play',mods:{shroudtopia:[{id:'first_person_view',enabled:true}]}}},{config:dir('config',{},{shroudtopia:cfg})})
  window.showDirectoryPicker=async()=>p
  await document.querySelector('#folder').onclick()
  if(directory!==cfg||!profile.allowed||v.toggle_key!=='DELETE')throw Error('Kiln profile '+notice)
  for(let i=0;i<6;i++){
   document.querySelector('#lang').selectedIndex=i
   document.querySelector('#lang').dispatchEvent(new Event('change'))
   if(document.documentElement.scrollWidth>innerWidth+2||!document.querySelector('#kStatus').textContent.includes(messages.kRuntime[i]))throw Error('Kiln panel '+i)
  }
  mode.value='classic';mode.dispatchEvent(new Event('change'))
  result.textContent='tabs OK, Kiln OK, picker='+typeof window.showDirectoryPicker
  const source='{"mods":{"FirstPersonView":{"camera_eye_height_offset":0.23}}}'
  const testDir={name:'Enshrouded',queryPermission:async()=>'granted',
   async getFileHandle(name){
    if(name.endsWith('.exe'))throw new TypeError('Name is not allowed')
    if(name.endsWith('.dat'))return {kind:'file'}
    return {getFile:async()=>new File([source],name)}
   }}
  window.showDirectoryPicker=async()=>testDir
  await document.querySelector('#folder').onclick()
  if(directory!==testDir||v.camera_eye_height_offset!==.23)throw Error('bind '+notice+' '+detail)
  result.textContent+=' bind OK'
  if((await folderStore())?.test==='roundtrip')result.textContent+=' restart OK'
  await folderStore({test:'roundtrip'})
  if((await folderStore()).test==='roundtrip')result.textContent+=' IndexedDB OK'
 }catch(e){result.textContent+=' '+e}finally{clearInterval(keepAlive)}
}
const copy=folder+'/test.html'
fs.writeFileSync(copy,fs.readFileSync(original,'utf8').replace('</body>','<script>('+probe.toString()+')()</script></body>'))
const output=dom(copy).match(/<output>(.*?)<\/output>/)?.[1]
console.log(output)
assert.ok(output?.includes('bind OK')&&output.includes('IndexedDB OK'))
const restart=dom(copy).match(/<output>(.*?)<\/output>/)?.[1]
console.log(restart)
assert.ok(restart?.includes('restart OK'))
