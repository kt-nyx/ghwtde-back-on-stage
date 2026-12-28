// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),cp=require('node:child_process');
const {root,key,generate}=require('./generate_protocol.cjs');
const QBC_REV='85500d5faa0d880ce721d884bf991453332fd371';
function loadCompiler(qbcPath){if(!qbcPath)throw Error('Set GCR_QBC to the pinned NodeQBC QBC.js path.');const dir=path.dirname(path.resolve(qbcPath));const rev=cp.execFileSync('git',['-C',dir,'rev-parse','HEAD'],{encoding:'utf8'}).trim();if(rev!==QBC_REV)throw Error(`Unsupported NodeQBC revision ${rev}`);return require(path.resolve(qbcPath))({silent:true});}
function build(options={}){
 const version=fs.readFileSync(path.join(root,'CMakeLists.txt'),'utf8').match(/VERSION\s+(\d+\.\d+\.\d+)/)[1];
 generate();
 const qbc=loadCompiler(options.qbc||process.env.GCR_QBC);
 const dependencies=require('./generate_script_dependencies.cjs').generate();
 const source=fs.readFileSync(path.join(root,'scripts/protocol.generated.q'),'utf8')+'\n'+fs.readFileSync(path.join(root,'scripts/recovery.q'),'utf8');
 const output=path.resolve(options.out||path.join(process.env.LOCALAPPDATA||process.env.TEMP,'GHWTDEControllerRecovery','build','scripts'));
 const mod=path.join(output,'DATA/MODS/GHWTDEControllerRecovery');fs.mkdirSync(path.join(mod,'Scripts'),{recursive:true});
 for(const m of source.matchAll(/\b[A-Za-z_][A-Za-z_0-9]*\b/g))qbc.AddKey(key(m[0]),m[0]);
 const result=qbc.Compile(source,null,{game:'ghwt',rawInput:true});if(result.errors?.length||!Buffer.isBuffer(result.data))throw Error(JSON.stringify(result.errors));
 const round=qbc.Decompile(result.data,null,{game:'ghwt'});if(round.errors?.length||typeof round.data!=='string')throw Error(JSON.stringify(round.errors));
 fs.writeFileSync(path.join(mod,'Scripts/GHWTDEControllerRecovery.qb.xen'),result.data);
 fs.writeFileSync(path.join(mod,'Mod.ini'),`[ModInfo]\nName=Back on Stage\nAuthor=Back on Stage contributors\nDescription=Controller Reconnect for Guitar Hero World Tour: Definitive Edition\nVersion=${version}\n`);
 fs.writeFileSync(path.join(output,'script-dependencies.json'),JSON.stringify(dependencies,null,2)+'\n');fs.writeFileSync(path.join(output,'script-dependency-report.json'),JSON.stringify({schema:1,status:'deferred-to-install-and-runtime',gameFilesRead:false,scope:'The public build compiles only project-owned scripts.'},null,2)+'\n');
 fs.writeFileSync(path.join(output,'compiled-recovery.q'),round.data);fs.writeFileSync(path.join(output,'recovery-build-source.q'),source);
 const report={schema:1,sourceKind:'own-code-only',gameFilesRead:false,factoryDefinitions:0,dependencyFunctions:dependencies.functions.length,dependencyScope:'function-payloads',nodeQBCRevision:QBC_REV,bytes:result.data.length,sourceSHA256:crypto.createHash('sha256').update(source).digest('hex'),scriptSHA256:crypto.createHash('sha256').update(result.data).digest('hex'),callback:'GHWTDEControllerRecovery_Load',gameLoaded:false};
 fs.writeFileSync(path.join(output,'script-build-report.json'),JSON.stringify(report,null,2)+'\n');return {output,mod,report,source,roundtrip:round.data};
}
if(require.main===module){const args=process.argv.slice(2),o={};for(let i=0;i<args.length;i++){if(args[i]==='--out')o.out=args[++i];else if(args[i]==='--qbc')o.qbc=args[++i];else throw Error(`Unknown argument ${args[i]}`);}console.log(JSON.stringify(build(o).report));}
module.exports={build,loadCompiler};
