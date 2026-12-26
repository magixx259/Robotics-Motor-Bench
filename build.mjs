// SPDX-License-Identifier: Apache-2.0
import { join } from 'node:path';
import { mkdirSync, mkdtempSync, copyFileSync, rmSync, constants } from 'node:fs';
import { root,save,makeImage,scratch } from './runtime.mjs';
import { evaluate } from './evidence.mjs';

const home=scratch();
try {
  const parent=join(root,'work');
  mkdirSync(parent,{recursive:true});
  const dir=mkdtempSync(join(parent,'build-'));
  const pack=makeImage(home);
  copyFileSync(pack.image,join(dir,'skills.v5'),constants.COPYFILE_EXCL);
  copyFileSync(pack.policy,join(dir,'policy.json'),constants.COPYFILE_EXCL);
  save(join(dir,'pin.json'),pack.pin);
  const output=await evaluate(home,pack,dir,true);
  save(join(dir,'output.json'),output);
  console.log('Fresh evidence in',dir);
} finally {
  rmSync(home,{recursive:true,force:true,maxRetries:5});
}
