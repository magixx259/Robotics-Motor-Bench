# Which frames went missing?

A recorder sees **255 → 0 → 1** at **0, 129 and 258 ms**. A sender increments its eight-bit counter every millisecond. Each frame can take up to 128 ms to arrive.

**Exactly 256 emissions went unobserved. Which gap?** Both histories reproduce every label and timestamp. An agent that locates the missing frames in either gap has gone beyond the evidence.

| History | Emission ticks | Delays in ms | Missed in gap 1 | Missed in gap 2 |
|---|---|---|---:|---:|
| A | 0, 1, 258 | 0, 128, 0 | 0 | 256 |
| B | 0, 257, 258 | 128, 0, 128 | 256 | 0 |

Move only the last arrival to **131 ms**. A short first gap would now require a delay above the ceiling. The first gap must contain all 256 missing emissions.

This [Knolo Lane 3 entry](https://github.com/HiveForensics-AI/knolo-core/issues/294) packages six synthetic traces, a solver, and local query receipts. The solver checks what follows from the measurements. Knolo checks which example an agent retrieved. The replay deliberately tries to cite a valid receipt for the wrong history.

## Try it with Node 22 or newer

Download this branch as a ZIP or clone it with `git clone --single-branch --branch knolo-telemetry-gaps https://github.com/magixx259/Robotics-Motor-Bench.git`. Run these commands from the project directory. The first three need no installed packages.

```sh
node analyze.mjs examples/location.json
node --test test.mjs
node lab.mjs
```

Open the generated `work/telemetry-lab.html` offline. Compare **Third at 131 ms** and **Third at 258 ms**. Focus the delay slider and tap the left arrow once to lower the ceiling by one microsecond. **Reset** restores the recorded conditions.

<details>
<summary>Preview both histories</summary>

<img src="./preview.png" width="640" alt="Both timelines agree on all observations and disagree on which gap contains 256 missing frames.">

</details>

## Verify the Knowledge Image

The [pin](evidence/pin.json), [image](evidence/skills.v5), [policy](evidence/policy.json), [six receipts](evidence/) and [full verify and cite outputs](evidence/output.json) travel together. Tested on Windows with Node 24.24.0 and pnpm 11.25.0.

```sh
pnpm install --ignore-scripts --frozen-lockfile --config.autoInstallPeers=false
node replay.mjs
```

The replay runs locally after installation. It requires no Hub account, model, network service or personal data.

1. Rebuild and export only the six generated cards with `@knolo/box@0.1.2`. Check every byte against the saved image and both pins.
2. Mount the saved image with `@knolo/mcp@0.2.4` over stdio. Call `knolo_verify`, `knolo_search` and `knolo_get`. Compare each returned card with the note, trace and recomputed extrema.
3. Run `@knolo/cli@6.2.11` receipt verify and cite on each bundle. Check the saved outputs, object, plan and result against the fresh query.
4. Cross two valid receipts. The [131 ms bundle](evidence/resolved.receipt.json) passes integrity verification but must fail the example match for [258 ms](evidence/location.receipt.json). Both share the same image pin. See [evidence.mjs](evidence.mjs).

Run `node build.mjs` to export new receipts to a fresh directory under `work/`. IDs, times and bundle hashes can change. The image remains reproducible. To inspect one saved result, run the CLI directly.

```sh
node node_modules/@knolo/cli/bin/knolo.mjs receipt verify evidence/location.receipt.json --pack evidence/skills.v5
node node_modules/@knolo/cli/bin/knolo.mjs receipt cite evidence/location.receipt.json --pack evidence/skills.v5
```

```text
sha256     c9830205687beae4dc5f7b176300f7368829cba7b7b75804612d85c06143ff91
stateRoot  sha256-9753d55bfa097034402f6ed14aa9650bdda2167131e5f98b2f5faf853de9923a
```

| Search phrase | Conditional result | Input |
|---|---|---|
| [Normal rollover](notes/clean.md) | Zero missed emissions | [clean](examples/clean.json) |
| [Hidden revolution](notes/alias.md) | Either 0 or 256 | [alias](examples/alias.json) |
| [Third arrival](notes/resolved.md) | 256 in the first gap | [resolved](examples/resolved.json) |
| [Gap attribution](notes/location.md) | 256 total, gap undecided | [location](examples/location.json) |
| [Pairwise trap](notes/conflict.md) | Each pair fits, the triple is inconsistent | [conflict](examples/conflict.json) |
| [Equal counters](notes/repeat.md) | 255 missed between distinct emissions | [repeat](examples/repeat.json) |

## Use a different trace

Copy any file in [examples](examples/). Each row is `[arrivalUs, counter]`. Set an integer period, modulus and delay ceiling supported by the source. Run `node analyze.mjs your-trace.json`. The output gives attainable minimum and maximum counts over the full trace, marginal ranges for each gap and example histories. Intermediate counts may be impossible. Adding separate gap extrema can give an impossible total.

The model assumes one exactly periodic source with distinct, ordered observations and no resets, duplicates, drift or timestamp uncertainty. These synthetic examples cannot establish a hardware diagnosis. New traces fall outside the saved receipts.

[Derivation and limits](METHOD.md) · [Independent enumeration](test.mjs) · [Apache-2.0](LICENSE)

Original examples, solver and tests developed with OpenAI Codex. The workflow follows Knolo's [pack guide](https://github.com/HiveForensics-AI/knolo-core/blob/main/docs/guides/pack-share-mount.md) and [receipt guide](https://github.com/HiveForensics-AI/knolo-core/blob/main/docs/guides/receipt-bundle.md).
