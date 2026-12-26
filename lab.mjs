// SPDX-License-Identifier: Apache-2.0
// Generate an offline viewer without a bundler, a web server, or dependencies.
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { topics } from './cards.mjs';
import { analyze } from './analyze.mjs';
const read = f => readFileSync(new URL(f,import.meta.url),'utf8').replaceAll('\r\n','\n');
const samples = Object.fromEntries(Object.keys(topics).map(k=>[k,JSON.parse(read('examples/'+k+'.json'))]));
const source = read('analyze.mjs');
const core = source.slice(source.indexOf('const mod ='),source.indexOf('if (process.argv[1]'));
if (!core.includes(analyze.toString())) throw new Error('Review solver extraction');
const out=new URL('work/',import.meta.url);
mkdirSync(out,{recursive:true});
const target=new URL('telemetry-lab.html',out);
const template=read('viewer.html.in');
writeFileSync(target,template.replace('/* offline solver */',()=>core.replace('export function','function'))
  .replace('/* traces */',()=>JSON.stringify(samples).replaceAll('<','\\u003c')));
console.log(fileURLToPath(target));
