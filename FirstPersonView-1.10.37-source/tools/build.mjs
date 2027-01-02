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
const cm=join(vs,'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe')
const ctest=join(vs,'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/ctest.exe')
if(!fs.existsSync(cm)||!fs.existsSync(ctest))throw Error('Install CMake tools for Windows')
run(process.execPath,'tests/legacy/config.mjs') // historical in-memory migration fixtures
run(cm,'-S','.','-B','build','-A','x64')
run(cm,'--build','build','--config',config,'--parallel','2')
run(ctest,'--test-dir','build','-C',config,'--output-on-failure')
const dll=resolve('build',config,'first_person_view.dll')
if(!fs.statSync(dll).size)throw Error('No DLL')
if(game)run(resolve('build',config,'checks.exe'),dll,resolve(game))
if(option('-HDMapReport'))run(resolve('build',config,'kiln_ready_checks.exe'),resolve(option('-HDMapReport')))
if(option('-RadianceOnReport'))run(resolve('build',config,'kiln_ready_checks.exe'),resolve(option('-RadianceOnReport')),'on')
if(option('-RadianceGuardReport'))run(resolve('build',config,'kiln_ready_checks.exe'),resolve(option('-RadianceGuardReport')),'on')
if(option('-AltarPairReport'))run(resolve('build',config,'kiln_ready_checks.exe'),resolve(option('-AltarPairReport')),'altar-pair')
if(option('-RadiancePassReport'))run(resolve('build',config,'kiln_ready_checks.exe'),resolve(option('-RadiancePassReport')),'radiance-pass')
if(option('-AltarControlReport'))run(resolve('build',config,'kiln_ready_checks.exe'),resolve(option('-AltarControlReport')),'altar')
if(option('-AltarReport'))run(resolve('build',config,'kiln_ready_checks.exe'),resolve(option('-AltarReport')),'altar')
if(option('-RadianceOffReport'))run(resolve('build',config,'kiln_ready_checks.exe'),resolve(option('-RadianceOffReport')),'off')
if(config==='Release'&&!args.includes('-SkipPackage')){
 const version=JSON.parse(fs.readFileSync('config/mod.json','utf8')).version
 if(version!=='1.10.37')throw Error('Release version mismatch')
 const stamp=new Date().toISOString().replace(/\D/g,'').slice(0,14)
 const dir=resolve('dist','FirstPersonView-'+version+'-RELEASE-'+stamp)
 const stage=resolve('out','packaging-staging-1.10.37-'+stamp)
 const m=join(stage,'manual'),k=join(stage,'kiln')
 fs.mkdirSync(join(m,'mods'),{recursive:true})
 fs.mkdirSync(join(k,'first_person_view'),{recursive:true})
 fs.mkdirSync(join(dir,'Manual'),{recursive:true})
 fs.mkdirSync(join(dir,'Kiln'),{recursive:true})
 fs.copyFileSync(dll,join(m,'mods','first_person_view.dll'))
 fs.copyFileSync(dll,join(k,'first_person_view','first_person_view.dll'))
 fs.copyFileSync('config/mod.json',join(k,'first_person_view','mod.json'))
 fs.copyFileSync('config/mod-icon.png',join(k,'first_person_view','mod-icon.png'))
 for(const d of [m,k]){
  fs.copyFileSync('LICENSE',join(d,'LICENSE.txt'))
  fs.copyFileSync('NOTICE',join(d,'NOTICE.txt'))
  fs.copyFileSync('THIRD_PARTY_NOTICES.md',join(d,'THIRD_PARTY_NOTICES.md'))
  fs.copyFileSync('src/Shroudtopia-LICENSE.txt',join(d,'Shroudtopia-LICENSE.txt'))
  fs.copyFileSync('docs/INSTALL_PANEL_RU_EN.md',join(d,'README.md'))
  fs.copyFileSync('CHANGELOG.md',join(d,'CHANGELOG.md'))
 }
 const packages=['Manual/FirstPersonView-'+version+'-Manual.zip','Kiln/FirstPersonView-'+version+'-Kiln.zip']
 execFileSync(cm,['-E','tar','cf',join(dir,packages[0]),'--format=zip','mods','README.md','CHANGELOG.md','LICENSE.txt','NOTICE.txt','THIRD_PARTY_NOTICES.md','Shroudtopia-LICENSE.txt'],{cwd:m,stdio:'inherit'})
 execFileSync(cm,['-E','tar','cf',join(dir,packages[1]),'--format=zip','first_person_view','README.md','CHANGELOG.md','LICENSE.txt','NOTICE.txt','THIRD_PARTY_NOTICES.md','Shroudtopia-LICENSE.txt'],{cwd:k,stdio:'inherit'})
 for(const p of packages){
  const files=execFileSync(cm,['-E','tar','tf',join(dir,p)],{encoding:'utf8'}).trim().split(/\r?\n/)
  if(files.some(x=>/\.(?:exe|html?)$/i.test(x)||/ConfigTool/i.test(x)))throw Error('Unexpected config helper in package: '+p)
  if(files.filter(x=>x.endsWith('/first_person_view.dll')).length!==1)throw Error('Expected exactly one FPV DLL: '+p)
  if(p.startsWith('Kiln/')&&!files.includes('first_person_view/mod-icon.png'))throw Error('Missing official Kiln image')
 }
 const source='FirstPersonView-'+version+'-source.zip'
 const sourceItems=['.gitignore','README.md','LICENSE','NOTICE','THIRD_PARTY_NOTICES.md','CHANGELOG.md','BUILD.bat','BUILD.ps1','CMakeLists.txt','src','config','game_builds','docs/INSTALL_PANEL_RU_EN.md','tools/build.mjs','tools/generate.mjs','tests/checks.cpp','tests/kiln_ready.cpp','tests/panel_hotkey.cpp','tests/panel_settings.cpp','tests/panel_profiles.cpp','tests/panel_ui_smoke.cpp','tests/stair_cases.hpp','tests/steep_cases.hpp','tests/stability_cases.hpp','tests/adjustable_ascent_cases.hpp','tests/legacy']
 execFileSync(cm,['-E','tar','cf',join(dir,source),'--format=zip',...sourceItems],{cwd:process.cwd(),stdio:'inherit'})
 const sourceFiles=execFileSync(cm,['-E','tar','tf',join(dir,source)],{encoding:'utf8'}).trim().split(/\r?\n/)
 if(sourceFiles.some(x=>/\.(?:exe|dll|pdb|log|csv|zip|html?)$/i.test(x)||/^build[^/]*\//i.test(x)||/^dist\//i.test(x)||/^out\//i.test(x)||/ConfigTool|DEV_HANDOFF|tools\/windows/i.test(x)))throw Error('Unexpected generated/private output in source: '+source)
 const sums=[...packages,source].map(name=>createHash('sha256').update(fs.readFileSync(join(dir,name))).digest('hex')+'  '+name+'\n')
 fs.writeFileSync(join(dir,'SHA256.txt'),sums.join(''))
 console.log('Packages',dir)
}
console.log('Verified',config,'x64',dll)
