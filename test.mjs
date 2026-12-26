// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { analyze } from './analyze.mjs';

const example = name => JSON.parse(readFileSync(new URL('examples/' + name + '.json', import.meta.url)));
function checkWitnesses(input, result) {
  const { rows, periodUs: p, boundUs: b, modulus: m } = input;
  assert.equal(result.witnesses.length, { inconsistent: 0, 'unique-counts': 1, ambiguous: 2 }[result.status]);
  if (result.status === 'ambiguous')
    assert.notDeepEqual(result.witnesses[0].ticks, result.witnesses[1].ticks);
  for (const [j, { ticks, missed, delaysUs }] of result.witnesses.entries()) {
    assert.equal(ticks[0], 0);
    assert.equal(missed, result.total[j]);
    assert.equal(ticks.length, rows.length);
    assert.equal(missed, ticks.at(-1) - rows.length + 1);
    for (const [i, t] of ticks.entries()) {
      assert.ok(Number.isSafeInteger(t) && (!i || t > ticks[i-1]));
      assert.equal((rows[0][1] + t) % m, rows[i][1]);
      assert.ok(Number.isSafeInteger(delaysUs[i]) && delaysUs[i] >= 0 && delaysUs[i] <= b);
      assert.equal(t*p + delaysUs[i] - delaysUs[0], rows[i][0] - rows[0][0]);
    }
  }
}

const expected = {
  clean: [[0,0], [[0,0],[0,0],[0,0]]],
  alias: [[0,256], [[0,256]]],
  resolved: [[256,256], [[256,256],[0,0]]],
  location: [[256,256], [[0,256],[0,256]]],
  conflict: [null, null],
  repeat: [[255,255], [[255,255]]]
};
for (const [name, [total, gaps]] of Object.entries(expected)) {
  test(name, () => {
    const trace = example(name), result = analyze(trace);
    assert.deepEqual(result.total, total);
    assert.deepEqual(result.gaps, gaps);
    checkWitnesses(trace, result);
  });
}

test('the same pair changes meaning with one extra observation', () => {
  const prefix = example('alias');
  for (const name of ['resolved','location']) {
    const other = example(name);
    assert.deepEqual({ ...other, rows: other.rows.slice(0,2) }, prefix);
  }
  assert.equal(analyze({ ...prefix, boundUs: 127999 }).status, 'inconsistent');
});

test('two feasible pairs can form an impossible triple', () => {
  const input = example('conflict');
  for (let i = 0; i < 2; i++)
    assert.deepEqual(analyze({ ...input, rows: input.rows.slice(i, i+2) }).total, [0,0]);
  assert.equal(analyze(input).total, null);
});

// Slow independent oracle. Enumerate every possible initial delay and every
// emitted tick up to the last possible arrival. No wrap or interval algebra.
function brute({modulus, periodUs, boundUs, rows}) {
  const answers = new Map();
  function extend(ticks, origin) {
    const i = ticks.length;
    if (i === rows.length) {
      const skipped = ticks.slice(1).map((v,j) => v - ticks[j] - 1);
      answers.set(ticks.join(','), [skipped.reduce((a,b) => a+b,0), ...skipped]);
      return;
    }
    for (let t = ticks.at(-1)+1; origin + t*periodUs <= rows[i][0]; t++) {
      if (rows[i][0] - (origin + t*periodUs) > boundUs) continue;
      if ((rows[0][1] + t) % modulus === rows[i][1]) extend([...ticks,t],origin);
    }
  }
  for (let d = 0; d <= boundUs; d++) extend([0],rows[0][0]-d);
  if (!answers.size) return ['inconsistent',null,null];
  const spans = rows.map((_,i) => {
    const values = Array.from(answers.values(), v => v[i]);
    return [Math.min(...values), Math.max(...values)];
  });
  return [answers.size === 1 ? 'unique-counts' : 'ambiguous', spans[0], spans.slice(1)];
}

test('13,050 short captures against independent enumeration', () => {
  let count = 0;
  for (const modulus of [2,3,4]) for (const periodUs of [1,2,3])
  for (const boundUs of [0,1,2,4,6,11]) for (let a=0;a<5;a++) for (let b=0;b<5;b++)
  for (let code=0;code<modulus*modulus;code++) {
    const trace = {modulus,periodUs,boundUs,
      rows:[[0,modulus-1],[a,code%modulus],[a+b,Math.floor(code/modulus)%modulus]]};
    const result = analyze(trace);
    assert.deepEqual([result.status, result.total, result.gaps], brute(trace), JSON.stringify(trace));
    checkWitnesses(trace, result);
    count++;
  }
  assert.equal(count, 13050);
});

test('arbitrary sequences in longer traces, deterministic seed', () => {
  let seed = 20261226;
  function pick(n) { seed = (Math.imul(1664525,seed)+1013904223) >>> 0; return (seed >>> 8) % n; }
  for (let i=0;i<1200;i++) {
    const m=2+pick(5), p=1+pick(4), b=pick(15);
    let t=50;
    const rows=Array.from({ length: 2+pick(5) }, () => [t+=pick(7),pick(m)]);
    const trace={ modulus:m, periodUs:p, boundUs:b, rows };
    const r=analyze(trace);
    assert.deepEqual([r.status,r.total,r.gaps], brute(trace), JSON.stringify(trace));
    checkWitnesses(trace,r);
  }
});

test('a trillion microseconds without iterating a trillion times', () => {
  const trace = { modulus: 2, periodUs: 1, boundUs: 1e12, rows:[[0,0],[1e12,1]] };
  const result = analyze(trace);
  assert.deepEqual(result.total, [0,1999999999998]);
  checkWitnesses(trace,result);
});

test('rejects malformed measurements before inference', () => {
  for (const change of [{modulus:1},{periodUs:0},{boundUs:-1},{rows:[[2,0],[1,1]]},
    {rows:[[0,0],[1,256]]},{rows:[[0,0],[1.5,1]]},{rows:[]},{rows:[[0,0],null]},
    {rows:[[0,0],[Number.MAX_SAFE_INTEGER,1]]},{rows:Array(513).fill([1,2])}])
    assert.throws(() => analyze({...example('alias'),...change}));
});
