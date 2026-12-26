// SPDX-License-Identifier: Apache-2.0
import { execFileSync, spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { readFileSync, writeFileSync, mkdirSync, mkdtempSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { join } from 'node:path';
import { tmpdir } from 'node:os';
import assert from 'node:assert/strict';
import { topics, card } from './cards.mjs';

export const root = fileURLToPath(new URL('.',import.meta.url));
export const read = file => JSON.parse(readFileSync(file,'utf8'));
export const save = (file, obj) => writeFileSync(file, JSON.stringify(obj,null,2)+'\n', {flag:'wx'});
export const scratch = () => mkdtempSync(join(tmpdir(),'gap-check-'));
const bin = name => join(root, 'node_modules','@knolo',name,'bin',name === 'cli' ? 'knolo.mjs' : 'knolo-'+name+'.mjs');
function options(home) {
  const env = { HOME:home, USERPROFILE:home, GROK_HOME:home };
  for (const k of ['SystemRoot','WINDIR','TMP','TEMP','TMPDIR','LANG'])
    if (process.env[k]) env[k]=process.env[k];
  return { cwd: home, windowsHide:true, env };
}
export function run(home, pkg, ...args) {
  return execFileSync(process.execPath,[bin(pkg), ...args],{...options(home),encoding:'utf8',timeout:90000});
}
export function makeImage(home) {
  const cards = join(home,'cards'), output = join(home,'output'), config = join(home,'box.json');
  for (const name of Object.keys(topics)) {
    const folder=join(cards,name);
    mkdirSync(folder,{ recursive:true });
    writeFileSync(join(folder,'SKILL.md'),card(name)+'\n',{flag:'wx'});
  }
  const empty = { roots:[] };
  save(config,{grokHome:home, output, agentId:'reader', agents:['reader'],
    scopes: {skills:{roots:[cards]},files:empty,memory:empty,transcripts:empty}});
  run(home,'box','build','--config',config);
  const pins=read(join(output,'pins.json'));
  assert.deepEqual(Object.keys(pins.scopes),['skills']);
  assert.deepEqual(pins.skipped,[]);
  const {sha256,stateRoot}=pins.scopes.skills;
  const dir=join(home,'export');
  mkdirSync(dir);
  run(home,'box','export','--config',config,'--out',dir,'--license','Apache-2.0');
  const image=join(dir,'skills.v5');
  assert.deepEqual(readFileSync(image),readFileSync(join(output,'skills.v5')));
  return { image, pin:{sha256,stateRoot}, policy:join(output,'policy.json') };
}

// One outstanding request per line. Work only over the local stdio transport.
export async function mounted(home, {image,pin,policy}, action) {
  const config = join(home,'receiver.json'), auditDir=join(home,'audit');
  mkdirSync(auditDir);
  save(config,{agentId:'reader',grokHome:home,auditDir,mounts:[{
    id:'trace',path:image,...pin,policyPath:policy,principal:'box:reader',agents:['reader']
  }]});
  const child=spawn(process.execPath,[bin('mcp'),'--config',config],
    {...options(home),stdio:['pipe','pipe','inherit']});
  const lines=createInterface({input:child.stdout,crlfDelay:Infinity});
  const iterator=lines[Symbol.asyncIterator]();
  const timer=setTimeout(()=>child.kill(),300000);
  let id=0;
  function send(message){ child.stdin.write(JSON.stringify({jsonrpc:'2.0',...message})+'\n'); }
  async function request(method,params){
    send({id:++id,method,params});
    while(true){
      const {value,done}=await iterator.next();
      if(done) throw new Error('MCP server closed during '+method);
      const msg=JSON.parse(value);
      if(!Object.hasOwn(msg,'id')) continue;
      assert.equal(msg.id,id);
      if(msg.error||msg.result?.isError) throw new Error(JSON.stringify(msg));
      return msg.result;
    }
  }
  try {
    await request('initialize',{protocolVersion:'2025-11-25',capabilities:{},
      clientInfo:{name:'telemetry-replay',version:'1.0.0'}});
    send({method:'notifications/initialized'});
    const call=async (name,args={})=>(await request('tools/call',{name,arguments:args})).structuredContent;
    const verified=await call('knolo_verify');
    await action({call,config,verified});
  } finally {
    clearTimeout(timer);
    lines.close();
    child.stdin.end();
    if(child.exitCode===null) child.kill();
  }
}
