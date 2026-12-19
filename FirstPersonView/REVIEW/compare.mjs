// Optional, read-only comparison. Run from the source root after both Release builds.
// Supply the directory containing the three original files, with no subdirectories.
import { readFileSync } from 'node:fs'
import { join } from 'node:path'
import { createHash } from 'node:crypto'
import assert from 'node:assert/strict'

const originals = process.argv[2]
assert(originals, 'Usage: node REVIEW/compare.mjs <directory-of-originals>')
const sums = new Map(readFileSync('REVIEW/release-sha256.txt','utf8').trim().split(/\r?\n/).map(row => {
  const [hash, name] = row.split(/  /)
  return [name, hash]
}))
const sha = data => createHash('sha256').update(data).digest('hex')
const html = readFileSync('ConfigTool/FPVConfigTool.html')
for (const [name, dir, stamps] of [
  ['FPVConfigTool.html', 'ConfigTool', []],
  ['first_person_view.dll', 'build/Release', [0x118, 0x1dad4]],
  ['FPVConfigTool.exe', 'build/config-win/Release', [0x128, 0x4ace4]]
]) {
  const original = readFileSync(join(originals, name))
  const rebuilt = readFileSync(join(dir, name))
  assert.equal(sha(original), sums.get(name), name + ' original SHA-256 mismatch')
  assert.equal(rebuilt.length, original.length, name + ' file size mismatch')
  if (name.endsWith('.exe')) {
    assert(original.includes(html) && rebuilt.includes(html), 'HTML resource mismatch')
  }
  // These offsets are specific to the reviewed x64 release. Check their PE locations.
  for (const data of stamps.length ? [original, rebuilt] : []) {
    const pe = data.readUInt32LE(60)
    assert.equal(data.readUInt32LE(pe), 0x4550)
    assert.equal(data.readUInt16LE(pe+24), 0x20b)
    assert.equal(pe+8, stamps[0])
    const debugRva = data.readUInt32LE(pe+24+112+6*8)
    const sections = pe+24+data.readUInt16LE(pe+20)
    let debugOffset
    for (let i=0; i<data.readUInt16LE(pe+6); ++i) {
      const section = sections+40*i
      const delta = debugRva-data.readUInt32LE(section+12)
      if (delta>=0 && delta<data.readUInt32LE(section+16))
        debugOffset = data.readUInt32LE(section+20)+delta
    }
    assert.equal(debugOffset+4, stamps[1])
  }
  let count = 0
  for (let i=0; i<original.length; ++i) {
    if (original[i]===rebuilt[i]) continue
    const location = '0x'+i.toString(16)
    assert(stamps.some(offset => i>=offset && i<offset+4), name+' unexpected difference at '+location)
    console.log(name, 'timestamp difference at', location, original[i], '->', rebuilt[i])
    ++count
  }
  console.log('PASS', name, original.length, 'bytes,', count, 'timestamp bytes differ')
}
