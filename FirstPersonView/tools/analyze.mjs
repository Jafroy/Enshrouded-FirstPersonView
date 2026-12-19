import fs from 'node:fs'
import {createHash} from 'node:crypto'
import {fileURLToPath} from 'node:url'
const db = new URL('../game_builds/6b2124ef.json',import.meta.url)
const known = '189a2b130a91ebcd87a5735c48e54ec6f6e29f8c91db6d49c3fece672add8478'
function requireThat(ok,s){if(!ok) throw Error(s)}
export function inspect(file) {
 const b=fs.readFileSync(file), u=i=>b.readUInt32LE(i), p=u(60), o=p+24
 requireThat(b.readUInt16LE()===0x5a4d && u(p)===17744 && b.readUInt16LE(p+4)===0x8664 && b.readUInt16LE(o)===523,'Invalid x64 PE')
 const base=Number(b.readBigUInt64LE(o+24)), size=u(o+56)
 requireThat(size>0 && size<256*1024*1024,'Image size')
 const image=Buffer.alloc(size)
 for(let i=0;i<b.readUInt16LE(p+6);i++){
  const h=o+b.readUInt16LE(p+20)+40*i, addr=u(h+12), len=u(h+16), start=u(h+20)
  requireThat(start+len<=b.length && addr+len<=size,'Section range')
  b.copy(image,addr,start,start+len)
 }
 const sha256=createHash('sha256').update(b).digest('hex')
 const meta={sha256,timestamp:u(p+8),size,base}
 const bytes=(r,n)=>image.subarray(r,r+n).toString('hex')
 function lookup(name,descriptor=false){
  let str=image.indexOf(name+'\0')
  const ref=Buffer.alloc(8)
  while(str>=0){
   ref.writeBigUInt64LE(BigInt(base+str))
   for(let at=image.indexOf(ref);at>=0;at=image.indexOf(ref,at+1)){
    if(at%8)continue
    const id=Number(image.readBigUInt64LE(at+8))
    if(descriptor && id===name.length){
     const fn=Number(image.readBigUInt64LE(at+16))-base
     if(fn>0 && fn<size)return {name,str,at,fn,entry:bytes(fn,18)}
    }
    if(!descriptor && id<=255)return {name,str,at,id}
   }
   str=image.indexOf(name+'\0',str+1)
  }
  return {name,missing:true}
 }
 const registry=['player_camera_control','player_camera_transform','local_player_hide','local_visual_equipment_hide','render_equipment_models_ag2','actor_rotation','locomotion_animation','render_transform','render_transform_with_teleport'].map(n=>lookup(n,true))
 const names=[...new Set(Array.from(image.toString('latin1').matchAll(/\( uint8 \)CameraId::\w+(?=\0)/g),m=>m[0]))]
 const cameras=names.map(n=>lookup(n)).sort((a,b)=>a.id-b.id)
 if(sha256!==known)return {...meta,registry,cameras,verified:false}
 const calls=Object.entries({select:0x2ba7e2,pivot:0x2baa12,pose:0x2bb03a,mesh:0x38d7ec,gear:0x38dc9d,entity:0x38de46,slots:0x38e619,hud:0xbd7468,commit:0x2ba7f5,stanceAnimation:0x442560,bodyTurn:0x276569,renderHistory:0x3184df,renderNormal:0x31852c,renderLocal:0x318fe3,headUpload:0x117d18,entityIdReadOnly:0x43d36a,requestIdReadOnly:0x2ba5e4,rotationIdReadOnly:0x270c7a,rotationAccess:0x27634b}).map(([name,at],i)=>{
  const fn=at+5+image.readInt32LE(at+1)
  requireThat(image[at]===232 && fn===[0xec0e00,0xeb9ef0,0x9c94b0,0x49c6a0,0xec4340,0x38e520,0x388dc0,0xd4cae0,0xee6320,0x9c94b0,0x9c94b0,0x2ffff0,0x2f8df0,0x2f8df0,0xada30,0x9c6710,0x9c6710,0x9c6710,0x25e500][i],name)
  return {name,at,fn,context:bytes(at-12,29),entry:bytes(fn,20)}
 })
 const locomotion=0x1a8f5f0
 requireThat(image.readUInt32LE(locomotion+32)===0x70 && image.readUInt16LE(locomotion+40)===29 &&
  Number(image.readBigUInt64LE(locomotion+56))===base+0x1962ba0,'ClientLocomotion layout')
 const stanceFields=[['lastAnimationInputSpeed',0x1962fc0,0x64],['inCombatStance',0x19630b0,0x6c]].map(([name,at,offset])=>{
  const str=Number(image.readBigUInt64LE(at))-base
  requireThat(image.toString('ascii',str,str+name.length)===name && image[str+name.length]===0 &&
   image.readBigUInt64LE(at+8)===BigInt(name.length) && image.readBigUInt64LE(at+24)===BigInt(offset),name)
  return {name,at,str,offset}
 })
 const render=0x1711200
 requireThat(image.readUInt32LE(render+64)===128 && image.readUInt16LE(render+72)===17 &&
  Number(image.readBigUInt64LE(render+88))===base+0x170f2e0,'RenderInstanceData layout')
 const renderFields=[[0,'packedTransform',0],[4,'flagsAndEmissiveFactor',44],[5,'dissolveParameters',48],
  [7,'alphaClip',68],[12,'skinMatrixOffset',108],[15,'modelIndex',120],[16,'groupMask',124]].map(([i,name,offset])=>{
  const at=0x170f2e0+i*48,str=Number(image.readBigUInt64LE(at))-base
  requireThat(image.toString('ascii',str,str+name.length)===name && image[str+name.length]===0 &&
   image.readBigUInt64LE(at+8)===BigInt(name.length) && image.readBigUInt64LE(at+24)===BigInt(offset),name)
  return {name,at,str,offset}
 })
 const checks=[[render+64,16],...renderFields.map(f=>[f.at+24,8]),
  [0x38e53c,8],[0x3c0000,22],[0x38e7ae,11],[0x38eb9b,95],[0xf8e00,12],[0xf99a0,48],
  [0x100c50,66],[0xfa3f0,7],[0x1175c0,31],[0x11760d,14],[0x117666,17],[0x1178e3,41],
  [0x1179d9,7],[0x1179f5,82],[0x117ad2,17],[0x117b85,119],[0x117bfc,39],[0x117ccb,84],[0xada7a,82],[0x318ef3,34],[0x318f9c,16],[0x3184d2,18],[0x318522,15],[0x31855c,96],[0x319013,100],
  [0x2f8e13,24],[0x2f8e89,47],[0x2f9070,54],[0x300029,12],[0x30009f,72],[0x300822,11],[0x2ba9c0,38],[0x9c94b0,27],[0x9c9779,6],[0x270b60,18],[0x270c70,50],[0x27655c,24],
  [0x275d1d,72],[0x27632e,62],[0x2764b3,25],[0x276555,33],[0x25e500,61],[0x2b8fc0,40],[0x3c0aa0,7],[0x2ba5e4,33],[0x9c6710,42],[0x2b9a3c,10],[0x43d263,36],[0x43d497,18],
  [0x43d530,42],[0x43d68f,11],[0x43f2ed,60],[0x43f366,53],[0x442546,31],[0x44257f,8],
  [locomotion+32,16],
  ...stanceFields.map(f=>[f.at+24,8]),[0xee6422,18],[0xee6aa1,38],[0x2b9801,18],[0x2b9968,46],[0x2b9a10,35],[0x2b9aeb,6],[0x2ba5b7,20],[0x2ba784,20],[0xec0e20,17],[0x2ba9f5,29],[0xeba101,34],[0x1402acc,4],[0x2baac4,40],[0x38d826,32],[0x38dcfa,9],[0x38e570,19],[0x38e630,33],[0x38e7a2,12],[0x1dcbba8,27],[0xbd7491,22]].map(([at,n])=>({at,hex:bytes(at,n)}))
 requireThat(cameras.length===42 && ![...registry,...cameras].some(x=>x.missing),'Missing metadata')
 return {...meta,registry,cameras,stanceFields,renderFields,calls,checks,verified:true}
}
if(process.argv[1]===fileURLToPath(import.meta.url)){
 const [file,action]=process.argv.slice(2)
 if(!file)throw Error('node tools/analyze.mjs enshrouded.exe [previous.exe]')
 const result=inspect(file)
 if(action==='--record' && result.verified)fs.writeFileSync(db,JSON.stringify(result,null,2))
 const ref=action && action!=='--record'?inspect(action):JSON.parse(fs.readFileSync(db))
 const match=result.verified && JSON.stringify(result)===JSON.stringify(JSON.parse(fs.readFileSync(db)))
 const changes=[...result.registry,...result.cameras].filter(x=>![...ref.registry,...ref.cameras].some(y=>JSON.stringify(y)===JSON.stringify(x)))
 console.log(JSON.stringify({match,sha256:result.sha256,timestamp:result.timestamp,size:result.size,registry:result.registry.length,cameras:result.cameras.length,calls:result.calls?.length,changes},null,2))
 if(!match)process.exitCode=2
}


