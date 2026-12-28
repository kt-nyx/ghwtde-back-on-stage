// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';
// A bounded executor for the shipped integer adapter and selected read-only
// guard expressions. This is not a QB engine: no loops, UI, device APIs or game
// binaries execute. Every tested field, argument and guard comes from QB AST.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const {root,key}=require('./generate_protocol.cjs');
const {loadCompiler}=require('./build_scripts.cjs');
const norm=v=>/^0x[0-9a-f]+$/i.test(String(v))?Number(v):key(String(v));
const isKey=n=>n?.constructor.name==='QBCQBKey';
const isCondition=n=>n?.constructor.name==='QBScriptConditional';
function lines(nodes){const out=[];let line=[];for(const n of nodes){if(n.value==='newline'){if(line.length)out.push(line);line=[];}else line.push(n);}if(line.length)out.push(line);return out;}
function walk(n){return [n,...(n.children??[]).flatMap(walk)];}
function context(bridge={}){return {globals:new Map([[key('gcr_bridge'),new Map(Object.entries(bridge).map(([k,v])=>[key(k),v]))]]),locals:new Map(),elements:new Set(),bridgePresent:true};}
function setGlobal(c,k,v){c.globals.set(key(k),v);}
function setLocal(c,k,v){c.locals.set(key(k),v);}
function bridge(c){return c.globals.get(key('gcr_bridge'));}
function expression(nodes,c){
 let at=0;
 const valueOf=(o,k)=>o instanceof Map?o.get(k):o?.[k];
 function primary(){
  const n=nodes[at++];assert.ok(n,'Missing expression atom');
  if(n.value==='NOT')return !primary();
  if(n.value==='('){const v=binary(0);assert.equal(nodes[at++]?.value,')');return v;}
  let v;
  if(n.value==='$'){
   let k=nodes[at++];
   if(k?.value==='argument')k=c.locals.get(norm(nodes[at++].value));else{k=norm(k.value);}
   v=c.globals.get(k);
  }else if(n.value==='argument'){v=c.locals.get(norm(nodes[at++].value));}
  else if(isKey(n)){
   const k=norm(n.value);
   if(k===key('gcr_bridge_valid'))return c.bridgePresent&&bridge(c)?.get(key('schema'))===1;
   v=k;
  }else if(['QBCInteger','QBCFloat','QBCString','QBCWideString'].includes(n.constructor.name)){v=n.value;}
  else throw Error('Unsupported bounded expression node '+n.constructor.name+':'+n.value);
  while(nodes[at]?.value==='.'){
   ++at;v=valueOf(v,norm(nodes[at++].value));
  }
  return v;
 }
 const precedence={'||':1,'&&':2,'=':3,'!=':3,'<':3,'>':3,'<=':3,'>=':3,'+':4,'-':4};
 function binary(min){let v=primary();for(;;){const op=nodes[at]?.value,p=precedence[op];if(p===undefined||p<min)break;++at;const r=binary(p+1);switch(op){case'||':v=Boolean(v)||Boolean(r);break;case'&&':v=Boolean(v)&&Boolean(r);break;case'=':v=v===r;break;case'!=':v=v!==r;break;case'<':v=v<r;break;case'>':v=v>r;break;case'<=':v=v<=r;break;case'>=':v=v>=r;break;case'+':v=v+r;break;case'-':v=v-r;break;}}return v;}
 const value=binary(0);assert.equal(at,nodes.length,'The bounded evaluator must consume the whole production expression');return value;
}
function condition(n,c){const head=lines(n.children)[0];const negated=head[0]?.value==='NOT',at=negated?1:0;let result;if(isKey(head[at])&&norm(head[at].value)===key('ScreenElementExists')){assert.equal(norm(head[at+1].value),key('id'));assert.equal(head[at+2].value,'=');result=c.elements.has(norm(head[at+3].value));}else if(isKey(head[at])&&norm(head[at].value)===key('GotParam')){assert.equal(head.length,at+2);result=c.locals.has(norm(head[at+1].value));}else return Boolean(expression(head,c));return negated?!result:result;}
function calls(script,name){const out=[];function scan(n){for(const l of lines(n.children??[])){if(isKey(l[0])&&norm(l[0].value)===key(name))out.push(l);for(const child of l)if(child.children?.length)scan(child);}}scan(script);return out;}
function argumentsOf(line,c){const result=new Map();let at=1;while(at<line.length){const f=line[at++];assert.ok(isKey(f),'Named argument expected');assert.equal(line[at++].value,'=');const start=at;let depth=0;while(at<line.length){const n=line[at];if(n.value==='(')depth++;if(n.value===')')depth--;if(at>start&&depth===0&&isKey(n)&&line[at+1]?.value==='=')break;at++;}result.set(norm(f.value),expression(line.slice(start,at),c));}return result;}
function run(output,qbcPath){
 const schema=JSON.parse(fs.readFileSync(path.join(root,'config/protocol.json')));
 const file=path.join(output,'DATA/MODS/GHWTDEControllerRecovery/Scripts/GHWTDEControllerRecovery.qb.xen');
 const compiler=loadCompiler(qbcPath),job=compiler.SpawnJob();let checks=0;
 const check=(v,m)=>{assert.ok(v,m);checks++;};
 try{
  job.Decompile(fs.readFileSync(file),null,{game:'ghwt'});assert.ok(!job.errors?.length);
  const script=name=>{const s=job.qbCore.children.find(n=>norm(n.id)===key(name));assert.ok(s,'Missing shipped script '+name);return s;};
  const compiledAdapter=script('gcr_apply_bridge_fields');
  const branches=compiledAdapter.children.filter(isCondition);
  function apply(c,params,onWrite=()=>{}){
   const before=c.locals;c.locals=params;const writes=[];
   try{for(const b of branches){const head=lines(b.children)[0];assert.equal(norm(head[0].value),key('GotParam'));const f=norm(head[1].value);if(!params.has(f))continue;const inner=b.children.find(isCondition);if(!condition(inner,c))continue;const call=calls(inner,'Change')[0],p=argumentsOf(call,c);assert.equal(p.get(key('StructureName')),key('gcr_bridge'));p.delete(key('StructureName'));assert.equal(p.size,1);for(const [k,v]of p){bridge(c).set(k,v);writes.push(k);onWrite(k,v,c);}}}finally{c.locals=before;}return writes;
  }
  let random=0x4b1d5eed;const next=()=>{random^=random<<13;random^=random>>>17;random^=random<<5;return random|0;};
  for(const f of schema.script){const c=context({schema:1,[f]:0});const w=apply(c,new Map([[key(f),-2147483648]]));check(w.length===1&&bridge(c).get(key(f))===-2147483648,'Every shipped field can update independently: '+f);check(apply(c,new Map([[key(f),-2147483648]])).length===0,'Unchanged values do no write: '+f);}
  let randomWrites=0;
  for(let i=0;i<2048;i++){
   const old=Object.fromEntries([...schema.native,...schema.script].map(f=>[f,next()]));old.schema=1;const c=context(old),p=new Map();
   for(const f of schema.script)if((next()&3)!==0)p.set(key(f),next());
   for(const f of schema.native)p.set(key(f),next());p.set(key('unknown_extra'),42);
   const expected=new Map(bridge(c));for(const f of schema.script)if(p.has(key(f)))expected.set(key(f),p.get(key(f)));
   const writes=apply(c,p,(f)=>{if(f===key('request_seq'))for(const n of schema.script)if(n!=='request_seq'&&p.has(key(n)))assert.equal(bridge(c).get(key(n)),p.get(key(n)),'Commit marker observes all prior metadata');});
   assert.deepEqual(bridge(c),expected);assert.equal(apply(c,p).length,0);randomWrites+=writes.length;checks+=2;
  }
  // Every shipped call-site expression must bind an actual integer argument;
  // this covers heartbeat, context, UI phases, requests and resume completion.
  const typed=context(Object.fromEntries([...schema.native,...schema.script].map((f,i)=>[f,i+1])));bridge(typed).set(key('schema'),1);
  for(const n of job.qbCore.children)if(n.constructor.name==='QBCInteger')typed.globals.set(norm(n.id),n.value);
  for(const [n,v]of Object.entries({playing_song:1,is_network_game:0,practice_enabled:1,current_num_players:4}))setGlobal(typed,n,v);
  for(const [n,v]of Object.entries({kind:2,slot:3,token:55,seq:123,phase:1,eligible:1,safe:1,c0:0,c1:5,c2:8,c3:13,b0:0,b1:1,b2:0,b3:1}))setLocal(typed,n,v);
  const covered=new Set();let callSites=0;
  for(const s of job.qbCore.children.filter(n=>n.constructor.name==='QBCScript'))for(const call of calls(s,'gcr_change_bridge')){const args=argumentsOf(call,typed);for(const [f,v]of args){check(Number.isInteger(v)&&v>=-2147483648&&v<=2147483647,'Every production mutation expression supplies an integer');covered.add(f);}callSites++;}
  check(schema.script.every(f=>covered.has(key(f))),'All27script fields have covered production argument bindings');
  const heartbeat=calls(script('gcr_monitor'),'gcr_change_bridge').map(l=>argumentsOf(l,typed)).find(p=>p.has(key('script_cookie')));check(heartbeat.get(key('script_cookie'))===bridge(typed).get(key('native_cookie'))&&heartbeat.get(key('observed_native_seq'))===bridge(typed).get(key('native_seq'))&&heartbeat.get(key('script_seq'))===123,'Compiled heartbeat echoes the correct native session/sequence');
  // Read actual request calls/arguments: the final marker must follow pending
  // UI phase and every captured proposal version, rather than refreshed ones.
  const request=script('gcr_send_request'),requestCalls=calls(request,'gcr_change_bridge');
  const reqContext=context({schema:1,loss_seq:10,topology_seq:20,candidate_list_seq:30});setLocal(reqContext,'kind',2);setLocal(reqContext,'slot',3);setLocal(reqContext,'token',77);setLocal(reqContext,'seq',40);
  for(const [n,v]of Object.entries({gcr_proposal_loss:4,gcr_proposal_topology:5,gcr_proposal_list:6}))setGlobal(reqContext,n,v);
  const metadata=argumentsOf(requestCalls[0],reqContext);check(metadata.get(key('ui_phase'))===4,'Pending UI phase belongs to pre-commit metadata');check(metadata.get(key('request_slot'))===3&&metadata.get(key('request_token'))===77,'Selected slot/token survive compiled parameter binding');
  const proposal=argumentsOf(requestCalls[1],reqContext);check(proposal.get(key('request_loss_seq'))===4&&proposal.get(key('request_topology_seq'))===5&&proposal.get(key('request_candidate_list_seq'))===6,'Commit uses captured proposal versions');
  const commit=argumentsOf(requestCalls.at(-1),reqContext);check(commit.size===1&&commit.get(key('request_seq'))===40,'Separate final request marker');
  // Execute production resume guard expressions against adversarial ACKs.
  const finish=script('gcr_finish_resume'),resumeGuards=finish.children.filter(isCondition).filter(n=>walk(n).some(x=>x.value==='return'));
  function canResume(c){return !resumeGuards.some(g=>condition(g,c));}
  const ready=()=>{const c=context({schema:1,native_cookie:3,script_cookie:3,request_kind:3,request_seq:9,ack_seq:9,ack_result:1,request_loss_seq:5,loss_seq:5,missing_mask:0,ambiguous_mask:0,pause_owned:1});setGlobal(c,'gcr_ui_open',1);setGlobal(c,'gcr_req_resume',3);setGlobal(c,'gcr_result_success',1);setLocal(c,'array_size',0);return c;};
  check(canResume(ready()),'Current deliberate resume reaches native unpause branch');
  for(const [f,v]of [['native_cookie',4],['ack_seq',8],['request_kind',1],['ack_result',8],['loss_seq',6],['missing_mask',1],['ambiguous_mask',2]]){const c=ready();bridge(c).set(key(f),v);check(!canResume(c),'Resume rejects changed '+f);}
  let c=ready();setGlobal(c,'gcr_ui_open',0);check(!canResume(c),'An ACK after UI exit cannot resume');c=ready();c.bridgePresent=false;check(!canResume(c),'Missing bridge cannot resume');c=ready();setLocal(c,'array_size',1);check(!canResume(c),'Other hardware warning blocks resume');
  // Execute the shipped top-level close assignments, then deliver a late ACK.
  const deinit=script('ui_deinit_gcr_recovery');c=ready();setGlobal(c,'gcr_pending_kind',3);setGlobal(c,'gcr_input_active',1);setGlobal(c,'gcr_input_locked',1);
  for(const l of lines(deinit.children)){if(isKey(l[0])&&norm(l[0].value)===key('change')&&isKey(l[1])&&['gcr_ui_open','gcr_pending_kind','gcr_input_active','gcr_input_locked'].some(n=>norm(l[1].value)===key(n))){assert.equal(l[2].value,'=');c.globals.set(norm(l[1].value),expression(l.slice(3),c));}}
  check(c.globals.get(key('gcr_pending_kind'))===0&&!canResume(c),'Actual UI deinit abandons pending resume before a late acknowledgement');
  const closeGuard=deinit.children.filter(isCondition).find(n=>lines(n.children)[0].some(x=>isKey(x)&&norm(x.value)===key('gcr_resume_wait')));assert.ok(closeGuard);
  for(const countdown of [0,1]){const c=context({schema:1,ui_phase:5,resume_loss_seq:7});setGlobal(c,'gcr_resume_wait',countdown);if(condition(closeGuard,c))for(const call of calls(closeGuard,'gcr_change_bridge'))apply(c,argumentsOf(call,c));check(bridge(c).get(key('ui_phase'))===(countdown?5:0)&&bridge(c).get(key('resume_loss_seq'))===(countdown?7:0),'Close revokes intent except an already-started normal countdown');}
  // Use the compiled native-widget ownership predicates, not a parallel model.
  const destroy=script('gcr_destroy_popup');function destroyEvents(n,c){let result=0;for(const l of lines(n.children??[])){if(isCondition(l[0])){if(condition(l[0],c))result+=destroyEvents(l[0],c);}else if(isKey(l[0])&&norm(l[0].value)===key('destroy_popup_warning_menu'))result++;}return result;}
  for(const owned of [0,1])for(const marker of [false,true]){const c=context({schema:1});setGlobal(c,'gcr_popup_owned',owned);if(marker)c.elements.add(key('gcr_popup_marker'));check(destroyEvents(destroy,c)===(owned&&marker?1:0),'Cleanup requires both flag and actual popup-child marker');}
  // A vanished bridge must not make abort wait for its own popup forever.
  const abortScript=script('gcr_abort_open'),abortLines=lines(abortScript.children);const cleanupIndex=abortLines.findIndex(l=>isKey(l[0])&&norm(l[0].value)===key('gcr_destroy_popup'));assert.ok(cleanupIndex>=0);const waitCondition=walk(abortScript).filter(isCondition).find(n=>{const h=lines(n.children)[0];return h[0]?.value==='NOT'&&isKey(h[1])&&norm(h[1].value)===key('ScreenElementExists');});assert.ok(waitCondition);const cleanupGuard=abortLines.slice(0,cleanupIndex).map(l=>l[0]).filter(isCondition).at(-1);assert.ok(cleanupGuard);
  for(const ownsMarker of [false,true]){const c=context({schema:1});c.bridgePresent=false;setGlobal(c,'gcr_ui_open',1);setGlobal(c,'gcr_ui_session',9);setLocal(c,'session',9);setGlobal(c,'gcr_popup_owned',1);c.elements.add(key('popup_warning_container'));if(ownsMarker)c.elements.add(key('gcr_popup_marker'));check(!condition(cleanupGuard,c),'Current abort is allowed to clean without a bridge');const events=destroyEvents(destroy,c);if(events){c.elements.delete(key('popup_warning_container'));c.elements.delete(key('gcr_popup_marker'));}check(condition(waitCondition,c)===ownsMarker,'Abort proceeds after own cleanup but waits for an unowned warning');}
  const backScript=script('gcr_popup_back');const unavailable=backScript.children.filter(isCondition).find(n=>lines(n.children)[0].some(x=>isKey(x)&&norm(x.value)===key('gcr_bridge_valid')));assert.ok(unavailable);c=context({schema:1});c.bridgePresent=false;check(condition(unavailable,c)&&calls(unavailable,'SpawnScriptNow').some(l=>isKey(l[1])&&norm(l[1].value)===key('gcr_abort_open')),'Invalid-bridge Back bypasses the cancellation protocol');
  // Stale widget events must not use newly rebuilt rows, and pages cannot move
  // while an acknowledgement is pending.
  const choose=script('gcr_popup_choose').children.filter(isCondition),page=script('gcr_popup_page').children.filter(isCondition)[0];
  for(let size=0;size<=33;size++)for(let index=-1;index<=size;index++){const c=context({schema:1});setGlobal(c,'gcr_ui_open',1);setGlobal(c,'gcr_dialog_generation',8);setLocal(c,'dialog_generation',8);setLocal(c,'array_size',size);setLocal(c,'row_index',index);check(!choose.some(g=>condition(g,c))===(index>=0&&index<size),'Bounded current row event');setLocal(c,'dialog_generation',7);check(choose.some(g=>condition(g,c)),'Old widget generation rejected');}
  c=context({schema:1});setGlobal(c,'gcr_ui_open',1);setGlobal(c,'gcr_dialog_generation',8);setLocal(c,'dialog_generation',8);setGlobal(c,'gcr_pending_kind',1);check(condition(page,c),'Pending requests block page mutation');
  const backGuard=script('gcr_popup_back').children.filter(isCondition)[0];c=context({schema:1});setGlobal(c,'gcr_ui_open',1);setGlobal(c,'gcr_dialog_generation',9);setLocal(c,'dialog_generation',8);check(condition(backGuard,c),'Old Back events cannot dismiss a later dialog');
  const abortConditions=walk(script('gcr_abort_open')).filter(isCondition);const oldSession=abortConditions.find(n=>lines(n.children)[0].some(x=>isKey(x)&&norm(x.value)===key('session')));assert.ok(oldSession);c=context();setGlobal(c,'gcr_ui_open',1);setGlobal(c,'gcr_ui_session',12);setLocal(c,'session',11);check(condition(oldSession,c),'Deferred abort from a closed UI cannot navigate a newly opened UI');setLocal(c,'session',12);check(!condition(oldSession,c),'Current failed-open session retains its escape path');
  // The single production stack predicate retains native "above gameplay"
  // semantics while avoiding seven stack captures per frame.
  const publisher=script('gcr_publish_players'),conditions=walk(publisher).filter(isCondition);const blocked=conditions.find(n=>lines(n.children)[0].some(x=>x.value==='fail_song'));const boundary=conditions.find(n=>lines(n.children)[0].some(x=>x.value==='gameplay'));assert.ok(blocked&&boundary);
  const allowed=stack=>{const c=context({schema:1});for(const state of stack){setLocal(c,'state',state);if(condition(blocked,c))return false;if(condition(boundary,c))break;}return true;};
  for(const state of ['fail_song','song_breakdown','controller_disconnect','options_calibrate_lag','options_calibrate_lag_warning','encore_confirmation','pausemenu_quit_warning']){check(!allowed(['pausemenu',state,'gameplay']),'Conflicting state above gameplay: '+state);check(allowed(['gameplay',state]),'A state below gameplay does not block: '+state);}
  check(allowed([])&&allowed(['pausemenu','gameplay']),'Empty/ordinary native stack does not invent a conflict');
  // Exercise actual compiled slot assignment expressions and the final context
  // batch across 1..4 human/bot rosters and menu/online/practice mode flags.
  const selection=walk(publisher).find(n=>n.constructor.name==='QBScriptSwitch'),tokens=selection.children;const cases=new Map();let index=null;for(const l of lines(tokens)){if(l[0]?.value==='case'){index=l[1].value;cases.set(index,[]);}else if(index!==null&&isKey(l[0])&&l[1]?.value==='=')cases.get(index).push(l);}
  const batch=calls(publisher,'gcr_change_bridge')[0];const botOverride=conditions.find(n=>{const h=lines(n.children)[0];return h.some((v,i)=>isKey(v)&&norm(v.value)===key('bot')&&h[i+1]?.value==='='&&h[i+2]?.value===1);});assert.ok(botOverride);
  for(let count=1;count<=4;count++)for(const network of [0,1])for(const practice of [0,1])for(const playing of [0,1]){
   const c=context({schema:1});for(const [n,v]of Object.entries({current_num_players:count,is_network_game:network,practice_enabled:practice,playing_song:playing}))setGlobal(c,n,v);setLocal(c,'eligible',playing&&!network?1:0);setLocal(c,'safe',playing&&!network?1:0);
   for(let i=0;i<4;i++){setLocal(c,'c'+i,-1);setLocal(c,'b'+i,0);if(i<count){setLocal(c,'controller',[0,5,8,13][i]);setLocal(c,'bot',i%2);const status=key('player'+(i+1)+'_status');setLocal(c,'status',status);c.globals.set(status,new Map([[key('bot_original_controller'),100+[0,5,8,13][i]]]));if(condition(botOverride,c)){const assignment=lines(botOverride.children).find(l=>isKey(l[0])&&norm(l[0].value)===key('controller')&&l[1]?.value==='=');setLocal(c,'controller',expression(assignment.slice(2),c));}for(const l of cases.get(i)){c.locals.set(norm(l[0].value),expression(l.slice(2),c));}}}
   const args=argumentsOf(batch,c);apply(c,args);for(let i=0;i<4;i++){check(bridge(c).get(key('p'+i+'_controller'))===(i<count?[0,5,8,13][i]+(i%2?100:0):-1),'Raw synthetic controller index stays in the correct player report');check(bridge(c).get(key('p'+i+'_bot'))===(i<count?i%2:0),'Bot flag stays with its player');}check(bridge(c).get(key('network'))===network&&bridge(c).get(key('practice'))===practice&&bridge(c).get(key('playing'))===playing,'All compiled mode fields bind to the correct globals');
  }
  // All four logical-slot masks use actual compiled predicates.
  const maskSwitch=walk(script('gcr_mask_has')).find(n=>n.constructor.name==='QBScriptSwitch');const maskCases=new Map();let slot=-1;for(const l of lines(maskSwitch.children)){if(l[0]?.value==='case')slot=l[1].value;for(const n of l)if(isCondition(n))maskCases.set(slot,n);}
  for(let mask=0;mask<16;mask++)for(let slot=-1;slot<5;slot++){const c=context();setLocal(c,'mask',mask);const result=maskCases.has(slot)?condition(maskCases.get(slot),c):false;check(result===(slot>=0&&slot<4&&Boolean(mask&(1<<slot))),'Every published four-slot compatibility mask');}
  // Candidate ownership can change without changing topology/count. Read the
  // exact generated snapshot from the compiled return structure.
  const snapshotScript=script('gcr_candidate_snapshot');const outer=snapshotScript.children.find(n=>n.constructor.name==='QBCStruct');const payload=outer.children.find(n=>n.constructor.name==='QBCStruct');assert.ok(payload);const candidateNames=Array.from({length:schema.candidate_capacity},(_,i)=>schema.candidate_fields.map(f=>'c'+String(i).padStart(2,'0')+'_'+f)).flat();
  const cc=context(Object.fromEntries(candidateNames.map((n,i)=>[n,i])));const snapshot=()=>argumentsOf([null,...payload.children],cc);const before=snapshot();check(before.size===160,'Compiled candidate snapshot covers all bounded fields');for(const n of candidateNames)check(before.get(key(n))===bridge(cc).get(key(n)),'Candidate snapshot preserves exact field binding '+n);bridge(cc).set(key('c00_compatible_mask'),0);const after=snapshot();check(after.get(key('c00_compatible_mask'))!==before.get(key('c00_compatible_mask')),'Ownership-only changes invalidate the candidate view without a topology event');
  const result={passed:true,checks,randomizedBatches:2048,randomizedFieldWrites:randomWrites,mutationCallSites:callSites,scope:'Production compiled integer adapter, argument bindings and bounded guard expressions only; native APIs, timing, UI rendering and gameplay are not executed.'};fs.writeFileSync(path.join(output,'script-behavior-report.json'),JSON.stringify(result,null,2)+'\n');return result;
 }finally{compiler.KillJob();}
}
if(require.main===module){if(!process.argv[2])throw Error('Usage: node tools/test_script_behavior.cjs <staging> --qbc <pinned QBC.js>');let qbcPath=process.env.GCR_QBC;const args=process.argv.slice(3);if(args.length){assert.equal(args[0],'--qbc');assert.equal(args.length,2);qbcPath=args[1];}console.log(JSON.stringify(run(path.resolve(process.argv[2]),qbcPath)));}
module.exports={run};
