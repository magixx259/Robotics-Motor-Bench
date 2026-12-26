# Pairwise trap in a short trace

A 1 ms sender produces successive labels 254, 255 and 0. They arrive at 0, 2 and 4 ms. Each adjacent pair can fit the 1 ms delay ceiling by assigning delays of 0 and 1 ms. The middle row cannot have both delays at once. A hidden cycle would take 256 additional milliseconds and cannot help.

The model is inconsistent with the three observations. Leave the missed count unset. Preserve arrival order and check the period, units, delay bound, capture resets and source identity before making another inference. Raising the delay ceiling to 2 ms permits a no-omission history, but the log gives no independent reason to raise it.
