import fs from 'node:fs'
import {join,resolve} from 'node:path'
import {execFileSync} from 'node:child_process'
import {createHash} from 'node:crypto'
import {fileURLToPath} from 'node:url'
process.chdir(fileURLToPath(new URL('../',import.meta.url)))
const args=process.argv.slice(2)
const option=k=>args.includes(k)?args[args.indexOf(k)+1]:null
const config=option('-Configuration')||'Release',game=option('-GameExe')
if(!['Release','Debug'].includes(config))throw Error('Release or Debug')
function run(bin,...argv){execFileSync(bin,argv,{stdio:'inherit'})}
const finder=join(process.env['ProgramFiles(x86)'],'Microsoft Visual Studio/Installer/vswhere.exe')
const vs=execFileSync(finder,['-latest','-products','*','-requires','Microsoft.VisualStudio.Component.VC.Tools.x86.x64','-property','installationPath','-utf8'],{encoding:'utf8'}).trim()
if(!vs)throw Error('Install MSVC x64 and Windows SDK')
const bundled=join(vs,'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe')
const cm=fs.existsSync(bundled)?bundled:'cmake.exe'
run(process.execPath,'tools/generate.mjs')
run(process.execPath,'tests/config.mjs')
if(game)run(process.execPath,'tools/analyze.mjs',game)
run(cm,'-S','.','-B','build','-A','x64')
run(cm,'--build','build','--config',config,'--clean-first')
const dll=resolve('build',config,'first_person_view.dll')
if(!fs.statSync(dll).size)throw Error('No DLL')
execFileSync(resolve('build',config,'checks.exe'),[dll,...game?[resolve(game)]:[]],{stdio:'inherit',cwd:'build'})
if(config==='Release'&&!args.includes('-SkipPackage')){
 const dir=resolve('dist','FirstPersonView-'+JSON.parse(fs.readFileSync('config/mod.json')).version+'-'+new Date().toISOString().replace(/\D/g,'').slice(0,14))
 fs.mkdirSync(join(dir,'mods'),{recursive:true})
 fs.copyFileSync(dll,join(dir,'mods/first_person_view.dll'))
 const pkg=join(dir,'first_person_view')
 fs.mkdirSync(pkg)
 fs.copyFileSync(dll,join(pkg,'first_person_view.dll'))
 fs.copyFileSync('config/mod.json',join(pkg,'mod.json'))
 fs.copyFileSync('src/Shroudtopia-LICENSE.txt',join(dir,'Shroudtopia-LICENSE.txt'))
 execFileSync(cm,['-E','tar','cf',join(dir,'FirstPersonView-Kiln.zip'),'--format=zip','first_person_view'],{cwd:dir,stdio:'inherit'})
 const files=['ConfigTool','docs','config','game_builds','LICENSE','CHANGELOG.md','INSTALL_EN.txt','INSTALL_RU.txt','LEGACY_REFERENCE_MAP.md','REBUILD_ARCHITECTURE.md']
 for(const name of [...files,'tools/analyze.mjs'])fs.cpSync(name,join(dir,name),{recursive:true})
 const desktop=resolve('build/config-win/Release/FPVConfigTool.exe')
 const configFiles=['ConfigTool/FPVConfigTool.html']
 if(fs.existsSync(desktop)){
  if(!fs.readFileSync(desktop).includes(fs.readFileSync(configFiles[0])))throw Error('Refresh the Windows app with tools/windows/build.ps1')
  fs.copyFileSync(desktop,join(dir,'ConfigTool/FPVConfigTool.exe'))
  configFiles.push('ConfigTool/FPVConfigTool.exe')
 }else console.log('HTML only. Run tools/windows/build.ps1 before packaging to include the optional desktop app.')
 const cli=fs.readFileSync('tools/migrate.mjs','utf8').replace(/^import '\.\.\/tools\/ui\/(\w+).js'$/gm,(_,id)=>fs.readFileSync('tools/ui/'+id+'.js','utf8')+';')
 fs.writeFileSync(join(dir,'tools/migrate.mjs'),cli)
 execFileSync(cm,['-E','tar','cf',join(dir,'FirstPersonView-Shroudtopia.zip'),'--format=zip','mods','ConfigTool','INSTALL_EN.txt','INSTALL_RU.txt','LICENSE','Shroudtopia-LICENSE.txt'],{cwd:dir,stdio:'inherit'})
 const packages=['FirstPersonView-Shroudtopia.zip','FirstPersonView-Kiln.zip']
 const sums=[...packages,...configFiles].map(name=>createHash('sha256').update(fs.readFileSync(join(dir,name))).digest('hex')+'  '+name+'\n')
 fs.writeFileSync(join(dir,'SHA256.txt'),sums.join(''))
 execFileSync(cm,['-E','tar','cf',dir+'.zip','--format=zip',...packages,'Shroudtopia-LICENSE.txt',...files,'tools','SHA256.txt'],{cwd:dir,stdio:'inherit'})
 console.log('Package',dir+'.zip')
}
console.log('Verified',config,'x64',dll)

