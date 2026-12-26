// SPDX-License-Identifier: Apache-2.0
import assert from 'node:assert/strict';
import { join } from 'node:path';
import { read, run, mounted } from './runtime.mjs';
import { topics, card } from './cards.mjs';

export function checkMatch(receipt, hit) {
  assert.equal(receipt.hitCount,1);
  assert.equal(receipt.stateRoot,hit.stateRoot);
  assert.deepEqual(receipt.queryResult.hits,[{objectId:hit.objectId,kind:'chunk'}], 'different example');
  assert.equal(receipt.queryResult.planRoot,hit.planRoot);
  assert.equal(receipt.queryResult.resultRoot,hit.resultRoot);
}

export async function evaluate(home,pack,folder,create) {
  const report={}, hits={}, receipts={};
  await mounted(home,pack,async({call,config,verified})=>{
    assert.equal(verified.results.length,1);
    const [v]=verified.results;
    assert.equal(v.valid,true);
    assert.equal(v.byteSha256,pack.pin.sha256);
    assert.equal(v.stateRoot,pack.pin.stateRoot);
    for (const [name,phrase] of Object.entries(topics)) {
      const query='"'+phrase+'"';
      const response=await call('knolo_search',{query,limit:2});
      assert.equal(response.hits.length,1,'Expected exactly one hit for '+name);
      const hit=hits[name]=response.hits[0];
      const {imageId,objectId,stateRoot,receiptId}=hit;
      const result=await call('knolo_get',{imageId,objectId,stateRoot});
      assert.equal(result.objectId,objectId);
      assert.equal(result.stateRoot,pack.pin.stateRoot);
      assert.equal(result.content.split('\n')[0],'source: cards/'+name+'/SKILL.md');
      assert.equal(result.content.slice(result.content.indexOf('\n\n')+2),card(name));
      const bundle=join(folder,name+'.receipt.json');
      if(create) {
        run(home,'cli','receipt','export',receiptId,'--config',config,'--redact','--out',bundle);
      }
      const cli=verb=>JSON.parse(run(home,'cli','receipt',verb,bundle,'--pack',pack.image));
      const verify=cli('verify'), cite=cli('cite');
      assert.equal(verify.ok,true);
      assert.equal(verify.integrity,'record-and-replay');
      assert.equal(verify.decision,'allow');
      assert.equal(verify.redactedCaller,true);
      assert.equal(cite.pack.byteSha256,pack.pin.sha256);
      assert.equal(cite.pack.stateRoot,pack.pin.stateRoot);
      const receipt=receipts[name]=read(bundle).receipt;
      assert.equal(receipt.query,query);
      assert.equal(receipt.receiptId,verify.receiptId);
      checkMatch(receipt,hit);
      report[name]={query,objectId,verify,cite};
      console.log('PASS',name,verify.receiptId,verify.integrity,verify.decision);
    }
  });
  // Both are genuine, allowed, replayable receipts for the same pinned image.
  // Neither the shared pin nor a successful verify selects the right trace.
  assert.throws(()=>checkMatch(receipts.resolved,hits.location),/different example/);
  console.log('PASS a valid receipt for resolved was refused for location');
  return report;
}
