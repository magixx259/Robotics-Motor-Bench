// SPDX-License-Identifier: Apache-2.0
import { readFileSync } from 'node:fs';
import { analyze } from './analyze.mjs';
export const topics = {
  clean: 'normal rollover', alias: 'hidden revolution', resolved: 'third arrival',
  location: 'gap attribution', conflict: 'pairwise trap', repeat: 'equal counters'
};
export function card(name) {
  if (!Object.hasOwn(topics, name)) throw new Error('Unknown example');
  const read = file => readFileSync(new URL(file, import.meta.url), 'utf8').replaceAll('\r\n','\n').trim();
  const trace = JSON.parse(read('examples/' + name + '.json'));
  const { status, total, gaps } = analyze(trace);
  return [
    read('notes/' + name + '.md'),
    'Scope: synthetic one-source trace. Every emission increments a wrapping counter once. Ticks are exactly periodic. Distinct observations stay ordered without resets or duplicates. Receive timestamps and delays are integer microseconds. The first delay is unknown in [0,boundUs]. Each row is [arrivalUs,sequence].',
    'Trace ' + JSON.stringify(trace),
    'Conditional extrema ' + JSON.stringify({status,total,gaps})
  ].join('\n\n');
}
