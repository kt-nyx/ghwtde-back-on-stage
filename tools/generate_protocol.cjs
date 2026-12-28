// SPDX-License-Identifier: GPL-3.0-or-later
const fs = require('node:fs');
const path = require('node:path');
const root = path.resolve(__dirname, '..');
function key(value) { let crc=0xffffffff; for(const byte of Buffer.from(value.toLowerCase().replaceAll('/','\\'))) {crc ^= byte;for(let i=0;i<8;i++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);}return crc>>>0; }
function writeIfChanged(file,text) { if(fs.existsSync(file)&&fs.readFileSync(file,'utf8')===text)return;const temp=file+'.'+process.pid+'.tmp';fs.writeFileSync(temp,text);fs.renameSync(temp,file); }
function generate() {
 const schema=JSON.parse(fs.readFileSync(path.join(root,'config/protocol.json'),'utf8'));
 const fields=[...schema.native,...schema.script];
 if(new Set(fields).size!==fields.length)throw Error('Protocol field has multiple owners');
 const candidates=Array.from({length:schema.candidate_capacity},(_,i)=>Object.fromEntries(schema.candidate_fields.map(n=>[n,`c${String(i).padStart(2,'0')}_${n}`])));
 const all=[...fields,...candidates.flatMap(Object.values)];
 const defaults=n=>n==='schema'?schema.schema:/request_slot|proposal_slot|p\d_sio|p\d_controller/.test(n)?-1:0;
 const h=['// Generated from config/protocol.json. Run tools/generate_protocol.cjs.','#pragma once','#include <array>','#include <cstdint>','namespace gcr::protocol {',`inline constexpr std::int32_t schema_version = ${schema.schema};`,`inline constexpr std::size_t candidate_capacity = ${schema.candidate_capacity};`,'namespace field {',...all.map(n=>`inline constexpr std::uint32_t ${n} = 0x${key(n).toString(16).padStart(8,'0')}u;`),'}',`inline constexpr std::uint32_t bridge_key = 0x${key('gcr_bridge').toString(16)}u;`];
 for(const [group,name] of [['requests','Request'],['results','Result'],['phases','Phase'],['ui_phases','UiPhase'],['challenge_stages','ChallengeStage']]) if(schema[group])h.push(`enum class ${name} : std::int32_t { ${Object.entries(schema[group]).map(([k,v])=>`${k} = ${v}`).join(', ')} };`);
 h.push(`struct CandidateKeys { ${schema.candidate_fields.map(n=>`std::uint32_t ${n};`).join(' ')} };`,`inline constexpr std::array<CandidateKeys, candidate_capacity> candidate_keys = {{`,...candidates.map(c=>`  { ${Object.values(c).map(n=>`field::${n}`).join(', ')} },`),'}};','struct FieldDefinition { std::uint32_t key; std::int32_t initial; };',`inline constexpr std::array<FieldDefinition, ${all.length}> fields = {{`,...all.map(n=>`  { field::${n}, ${defaults(n)} },`),'}};','}');
 const q=['// Generated protocol globals. Only gcr_bridge crosses the native/script boundary.','gcr_bridge = {',...all.map(n=>`    ${n} = ${defaults(n)}`),'}'];
 for(const [group,prefix] of [['requests','req'],['results','result'],['phases','phase'],['ui_phases','ui'],['challenge_stages','challenge']])for(const [n,v]of Object.entries(schema[group]??{}))q.push(`gcr_${prefix}_${n} = ${v}`);
 q.push('','// Change StructureName modifies one field per native call. Never pass a batch to it.','script gcr_apply_bridge_fields');
 const scriptWriteOrder=[...schema.script.filter(f=>!['script_seq','request_seq'].includes(f)),'script_seq','request_seq'];
 for(const f of scriptWriteOrder)q.push(`    if GotParam ${f}`,`        if NOT ($gcr_bridge.${f} = <${f}>)`,`            Change StructureName = gcr_bridge ${f} = <${f}>`,'        endif','    endif');
 q.push('endscript');
 q.push('','script gcr_candidate_snapshot',`    return { candidate_view = { ${candidates.flatMap(c=>Object.values(c).map(f=>`${f} = ($gcr_bridge.${f})`)).join(' ')} } }`,'endscript');
 q.push('','script gcr_read_candidate','    switch <index>');
 for(let i=0;i<candidates.length;i++)q.push(`    case ${i}`,`        return { ${schema.candidate_fields.map(n=>`candidate_${n} = ($gcr_bridge.${candidates[i][n]})`).join(' ')} }`);
 q.push('    endswitch','    return { candidate_token = 0 candidate_route = 0 candidate_compatible_mask = 0 candidate_generation = 0 candidate_challenge = 0 }','endscript','','script gcr_mask_has','    switch <slot>');
 for(let i=0;i<4;i++)q.push(`    case ${i}`,`        if (${Array.from({length:16},(_,n)=>n).filter(n=>n&(1<<i)).map(n=>`<mask> = ${n}`).join(' || ')})`,'            return true','        endif');
 q.push('    endswitch','    return FALSE','endscript');
 fs.mkdirSync(path.join(root,'include/gcr'),{recursive:true});fs.mkdirSync(path.join(root,'scripts'),{recursive:true});
 writeIfChanged(path.join(root,'include/gcr/protocol.hpp'),h.join('\n')+'\n');writeIfChanged(path.join(root,'scripts/protocol.generated.q'),q.join('\n')+'\n');
 return {schema,all,candidates};
}
if(require.main===module)console.log(JSON.stringify({generated:generate().all.length}));
module.exports={generate,key,root};
