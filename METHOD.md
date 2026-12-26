# Exact bounds for a wrapping counter

Set sender tick zero at the first observed emission. Subtract the first receive time from each receive timestamp to get `x[i]`. The unknown delay of the first observation is `a`. Each delay is an integer from zero through `B` microseconds. The sender period is `P` microseconds and the counter modulus is `M`.

## Count complete turns

For each adjacent counter pair take the smallest **positive** step congruent to its difference modulo `M`. Equal labels require at least `M` steps under the distinct-emission assumption. Let `base[i]` accumulate these steps from zero. Each possible tick schedule has the form

```text
tick[i]  = base[i] + M z[i]
z[0]     = 0
z[i]    >= z[i-1]
delay[i] = a + r[i] - Q z[i]
r[i]     = x[i] - P base[i]
Q        = M P
```

A complete turn can be added at any gap. A strictly increasing tick schedule cannot remove a turn because the base step already lies between one and M.

## Fix the initial delay

Each subsequent row constrains the number of extra turns.

```text
ceil((a + r[i] - B) / Q) <= z[i] <= floor((a + r[i]) / Q)
```

Take prefix maxima of the lower bounds starting at zero and suffix minima of the upper bounds. Keep both bounds at index zero fixed to zero. Call the resulting sequences L and U. If any L exceeds U this anchor is infeasible. Otherwise both sequences are themselves complete schedules.

The last components of L and U yield the total extrema. In gap i the largest extra turn count is `U[i] - L[i-1]`, achieved by joining the low prefix to the high suffix. The smallest is `max(0, L[i] - U[i-1])`. If the two intervals overlap, their adjacent values can coincide in that overlap. Otherwise use the upper end on the left and the lower end on the right. Monotonicity gives a feasible extension on both sides. Convert ticks to omissions by subtracting one per gap.

## Avoid a loop over microseconds

Every feasible anchor satisfies `start = max(0, max(-r[i])) <= a <= B` because all extra turns are nonnegative. Within a cycle of length Q, each row's two raw bounds change only at residues `-r[i]` and `B - r[i] + 1`. The one matters at inclusive endpoints.

Increasing a by Q adds one to every raw bound after row zero. At or above start all upper bounds are nonnegative. Feasibility is therefore unchanged for that residue. The prefix lower bound takes the form `max(0, c[i] + k)` after k cycles. The suffix upper bound is `d[i] + k`. Both total extrema are nondecreasing with k. The maximum difference in a gap is also nondecreasing. The minimum difference after the first gap is constant, since the zero clamp cannot exceed a nonnegative upper bound. In the first gap the minimum is nondecreasing.

It suffices to visit the first and last cycles of the anchor interval. Visit each cycle's start and the bound changes it contains. With n observations, the solver examines O(n) anchors and spends O(n) time per anchor, using O(n) working storage.

## Checks and limits

[The tests](test.mjs) independently enumerate arrival histories tick by tick for 13,050 three-row cases and 1,200 deterministic variable-length cases. They compare feasibility, total extrema, marginal extrema and the ambiguity classification, then reconstruct the input from each returned witness.

Supported inputs have 2–512 rows, nondecreasing integer times in 0–10¹² µs, a delay ceiling in the same range, a period of 1–1,000,000 µs, a modulus of 2–65,536 and counters in 0 through M−1. These limits keep products and residuals within JavaScript's exact integer range. An inconsistent result leaves the count unset. Changes to a delay ceiling require independent justification.
