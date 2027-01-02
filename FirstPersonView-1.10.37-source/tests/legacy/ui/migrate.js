// Track JSON source ranges. Unknown values (including 64-bit numbers) never round-trip through JS.
globalThis.migrate=(()=>{
 const fields=Object.entries(schema.properties)
 const own=(o,k)=>Object.hasOwn(o,k)
 const defaults=()=>Object.fromEntries(fields.map(([k,f])=>[k,f.default]))
 function tree(text){
  JSON.parse(text)
  const tokens=text.matchAll(/"(?:\\.|[^"\\])*"|[{}\[\],:]|[^\s{}\[\],:"]+/g)
  let t
  function next(){t=tokens.next().value}
  function read(depth){
   if(depth>128)throw Error('format')
   const start=t.index, kind=t[0], map=new Map()
   if(kind==='{'||kind==='['){
    next()
    while(t[0]!=='}'&&t[0]!==']'){
     if(kind==='{'){
      const key=JSON.parse(t[0])
      if(map.has(key))throw Error('duplicate')
      next();next()
      map.set(key,read(depth+1))
     }else read(depth+1)
     if(t[0]===',')next()
    }
   }
   const end=t.index+t[0].length
   next()
   return {start,end,map,kind}
  }
  next()
  return read(0)
 }
 function errors(values){
  const bad=[]
  for(const [k,f] of fields){
   const v=values[k]
   if(typeof v!==f.type||f.enum&&!f.enum.includes(v)||f.type==='number'&&(!Number.isFinite(v)||v<f.minimum||v>f.maximum))bad.push(k)
  }
  for(const [a,b] of [['sprint_speed_start_mps','sprint_speed_full_mps'],['body_lean_follow_start_mps','body_lean_follow_full_mps']])
   if(values[a]>=values[b])bad.push(b)
  return bad
 }
 function load(source){
  const text=source.replace(/^\uFEFF/,'')
  const root=tree(text),mods=root.map.get('mods'),section=mods?.map.get('FirstPersonView')
  for(const o of [root,mods,section])if(o&&o.kind!=='{')throw Error('format')
  const raw=section?JSON.parse(text.slice(section.start,section.end)):{}
  if(own(raw,'fpv_schema')&&raw.fpv_schema!==2)throw Error('version')
  const values=defaults(),imported=[],aliases=[],unknown=new Set(Object.keys(raw))
  unknown.delete('fpv_schema')
  for(const [k,f] of fields){
   const from=own(raw,k)?k:f.alias
   if(!from||!own(raw,from))continue
   unknown.delete(from);imported.push(from)
   if(from!==k)aliases.push([from,k])
   values[k]=raw[from]
  }
  values.hide_head=true
  unknown.delete('hideHead')
  // Recognize retired settings without rewriting them in existing files.
  for(const key of ["diagnostics_enabled", "log_level", "diagnostics_camera", "diagnostics_profiles", "diagnostics_body_turn", "diagnostics_water"])unknown.delete(key)
  if(typeof values.toggle_key==='string')values.toggle_key=values.toggle_key.trim().toUpperCase()
  function serialize(v){
   if(errors(v).length)throw Error('invalid')
   const data={fpv_schema:2,...Object.fromEntries(fields.map(([k])=>[k,v[k]]))}
   data.hide_head=true
   if(own(raw,"hideHead"))data.hideHead=true
   const node=section||mods||root
   const set=section?data:mods?{FirstPersonView:data}:{mods:{FirstPersonView:data}}
   const edits=[],add=[]
   for(const [k,x] of Object.entries(set)){
    const old=node.map.get(k),value=JSON.stringify(x,null,2)
    if(old)edits.push([old.start,old.end,value])
    else add.push(JSON.stringify(k)+': '+value)
   }
   const stop=node.end-1
   if(add.length)edits.push([stop,stop,(node.map.size?',':'')+'\n      '+add.join(',\n      ')+'\n    '])
   let result=text
   for(const [a,b,v] of edits.sort((a,b)=>b[0]-a[0]))result=result.slice(0,a)+v+result.slice(b)
   JSON.parse(result)
   return (source.startsWith('\uFEFF')?'\uFEFF':'')+result
  }
  return {values,source,serialize,report:{normalize:raw.hideHead===false||raw.hide_head===false,version:raw.fpv_schema??1,imported,aliases,unknown:[...unknown],invalid:errors(values)}}
 }
 return {load,errors,defaults}
})()
