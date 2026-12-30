// Historical external-configurator UI retained only as a regression fixture.
// Assemble its original markup in memory; no standalone application is built
// or distributed. Native in-game F8 is the sole supported editor.
import fs from 'node:fs'
const root=new URL('./ui/',import.meta.url)
const read=name=>fs.readFileSync(new URL(name,root),'utf8')
const scripts=['schema','locale','migrate','app'].map(id=>'<script id="'+id+'-code">\n'+read(id+'.js')+'\n</script>').join('\n')
export const html=read('index.template.txt').replace('/*STYLE*/',()=>read('style.css')).replace('<!--SCRIPTS-->',()=>scripts)+'\n'
