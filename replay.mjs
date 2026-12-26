// SPDX-License-Identifier: Apache-2.0
import assert from 'node:assert/strict';
import { join } from 'node:path';
import { readFileSync,rmSync } from 'node:fs';
import { root,read,makeImage,scratch } from './runtime.mjs';
import { evaluate } from './evidence.mjs';

const home=scratch();
try {
  const folder=join(root,'evidence');
  const pack={image:join(folder,'skills.v5'),policy:join(folder,'policy.json'),pin:read(join(folder,'pin.json'))};
  const rebuilt=makeImage(home);
  assert.deepEqual(rebuilt.pin,pack.pin);
  assert.deepEqual(readFileSync(rebuilt.image),readFileSync(pack.image));
  assert.deepEqual(read(rebuilt.policy),read(pack.policy));
  console.log('PASS rebuilt image matches',pack.pin.sha256);
  const actual=await evaluate(home,pack,folder,false);
  assert.deepEqual(actual,read(join(folder,'output.json')));
  console.log('PASS all saved verify and cite outputs match');
} finally {
  rmSync(home,{recursive:true,force:true,maxRetries:5});
}
