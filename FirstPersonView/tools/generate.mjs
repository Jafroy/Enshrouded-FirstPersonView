import fs from 'node:fs'
const read=f=>JSON.parse(fs.readFileSync(f))
const db=read('game_builds/6b2124ef.json'), schema=read('config/schema.json'), keys=read('config/keys.json')
const write=(f,v)=>fs.writeFileSync(f,v+'\n')
const fields=Object.entries(schema.properties)
const json=JSON.stringify
write('config/defaults.json',json(Object.fromEntries(fields.map(([k,f])=>[k,f.default])),null,2))
write('tools/ui/schema.js','globalThis.schema='+json(schema))
const rows=fields.map(([k,f])=>[f.id,json(k),json(f.alias||''),json(f.default),f.minimum||0,f.maximum||0].join(','))
write('src/fields.inc',rows.map(r=>'FIELD('+r+')').join('\n'))
write('src/keys.inc',Object.entries(keys).map(([k,v])=>'{'+json(k)+','+v+'},').join('\n'))
const checks=[...db.checks,...db.registry.map(x=>({at:x.fn,hex:x.entry})),...db.calls.flatMap(x=>[{at:x.at-12,hex:x.context},{at:x.fn,hex:x.entry}])]
write('src/build.hpp',`#pragma once
namespace build {
constexpr char hash[]="${db.sha256}";
constexpr unsigned stamp=${db.timestamp}, imageSize=${db.size};
struct Code {unsigned at; const char* hex;};
constexpr Code evidence[]={
${checks.map(x=>'{'+x.at+','+json(x.hex)+'},').join('\n')}
};
struct Entry {unsigned at,str,id,fn; const char* name;};
constexpr Entry symbols[]={
${[...db.registry,...db.cameras,...db.stanceFields,...db.renderFields].map(x=>[x.at,x.str,x.id??x.name.length,x.fn||0,json(x.name)]).map(a=>'{'+a.join(',')+'},').join('\n')}
};
struct Call {unsigned at,fn; const char* name;};
constexpr Call sites[]={
${db.calls.map(x=>'{'+[x.at,x.fn,json(x.name)].join(',')+'},').join('\n')}
};
}`)

const ui=name=>fs.readFileSync('tools/ui/'+name,'utf8')
const scripts=['schema','locale','migrate','app'].map(id=>'<script id="'+id+'-code">\n'+ui(id+'.js')+'\n</script>').join('\n')
const html=ui('index.html').replace('/*STYLE*/',()=>ui('style.css')).replace('<!--SCRIPTS-->',()=>scripts)
fs.mkdirSync('ConfigTool',{recursive:true})
const {version}=read('config/mod.json')
if(!/^\d+\.\d+\.\d+-\d+$/.test(version))throw Error('Invalid release version')
write('ConfigTool/FPVConfigTool.html',html.replaceAll('@FPV_VERSION@',version))
