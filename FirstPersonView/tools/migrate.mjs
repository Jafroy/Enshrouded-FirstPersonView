import fs from 'node:fs'
import path from 'node:path'
import '../tools/ui/schema.js'
import '../tools/ui/migrate.js'
const [file,dest]=process.argv.slice(2)
if(!file)throw Error('node tools/migrate.mjs input [new-shroudtopia.json]')
const raw=fs.readFileSync(file)
const doc=migrate.load(new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(raw))
console.log(JSON.stringify(doc.report,null,2))
if(doc.report.invalid.length)process.exitCode=2
else if(dest){
 if(path.resolve(file)===path.resolve(dest))throw Error('Select a new output file')
 const output=doc.serialize(doc.values)
 fs.writeFileSync(dest+'.bak',raw,{flag:'wx'})
 fs.writeFileSync(dest,output,{flag:'wx'})
}
