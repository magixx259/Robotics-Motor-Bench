// SPDX-License-Identifier: Apache-2.0
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const mod = (x, q) => ((x % q) + q) % q;
function integer(x, min, max, label) {
  if (!Number.isSafeInteger(x) || x < min || x > max)
    throw new RangeError(label + ' must be an integer in [' + min + ', ' + max + ']');
}

// Rows are [receive time in us, sequence]. No hidden sorting or reset correction.
export function analyze({ modulus: M, periodUs: P, boundUs: B, rows }) {
  integer(M, 2, 65536, 'modulus');
  integer(P, 1, 1000000, 'periodUs');
  integer(B, 0, 1e12, 'boundUs');
  if (!Array.isArray(rows)) throw new TypeError('expected rows');
  integer(rows.length, 2, 512, 'row count');
  const n = rows.length, Q = M * P;
  const base = [0], residual = [0];
  let start = 0;
  for (let i = 0; i < n; ++i) {
    const row = rows[i];
    if (!Array.isArray(row) || row.length !== 2) throw new TypeError('bad row ' + i);
    integer(row[0], i ? rows[i - 1][0] : 0, 1e12, 'time at row ' + i);
    integer(row[1], 0, M - 1, 'sequence at row ' + i);
    if (!i) continue;
    const step = mod(row[1] - rows[i - 1][1], M) || M;
    base.push(base[i - 1] + step);
    residual.push(row[0] - rows[0][0] - P * base[i]);
    start = Math.max(start, -residual[i]);
  }
  const impossible = { status: 'inconsistent', total: null, gaps: null, witnesses: [] };
  if (start > B) return impossible;

  // An anchor is the first frame's delay. Each integer interval changes only
  // twice per Q. Beyond the first cycle the extrema are monotone by residue.
  const anchors = new Set([start, Math.max(start, B - Q + 1)]);
  for (const r of residual.slice(1)) {
    for (const cut of [-r, B - r + 1]) {
      const first = start + mod(cut - start, Q);
      if (first <= B) {
        anchors.add(first);
        anchors.add(B - mod(B - cut, Q));
      }
    }
  }
  const gaps = base.slice(1).map(() => [Infinity, -Infinity]);
  let least, most, alternative;
  function witness(z, a) {
    const ticks = z.map((v, i) => base[i] + M * v);
    return { missed: ticks.at(-1) - n + 1, ticks,
      delaysUs: z.map((v, i) => a + residual[i] - Q * v) };
  }
  for (const a of anchors) {
    const lo = [0], hi = [0];
    for (let i = 1; i < n; ++i) {
      lo[i] = Math.max(lo[i - 1], Math.ceil((a + residual[i] - B) / Q));
      hi[i] = Math.floor((a + residual[i]) / Q);
    }
    for (let i = n - 2; i >= 1; --i) hi[i] = Math.min(hi[i], hi[i + 1]);
    if (lo.some((v, i) => v > hi[i])) continue;
    if (!alternative && least) {
      for (const candidate of [lo, hi]) {
        if (candidate.some((v, i) => base[i] + M * v !== least.ticks[i])) {
          alternative = witness(candidate, a);
          break;
        }
      }
    }
    if (!least || base[n-1] + M * lo[n-1] < least.ticks.at(-1)) least = witness(lo, a);
    if (!most || base[n-1] + M * hi[n-1] > most.ticks.at(-1)) most = witness(hi, a);
    if (!alternative && lo.some((v, i) => v !== hi[i])) alternative = witness(hi, a);
    for (let i = 1; i < n; ++i) {
      const g = gaps[i - 1], skipped = base[i] - base[i-1] - 1;
      g[0] = Math.min(g[0], skipped + M * Math.max(0, lo[i] - hi[i-1]));
      g[1] = Math.max(g[1], skipped + M * (hi[i] - lo[i-1]));
    }
  }
  if (!least) return impossible;
  const fixed = gaps.every(([low, high]) => low === high);
  return { status: fixed ? 'unique-counts' : 'ambiguous',
    total: [least.missed, most.missed], gaps,
    witnesses: fixed ? [least] : [least, least.missed === most.missed ? alternative : most] };
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  if (process.argv.length !== 3) throw new Error('Usage: node analyze.mjs trace.json');
  console.log(JSON.stringify(analyze(JSON.parse(readFileSync(process.argv[2], 'utf8'))), null, 2));
}
