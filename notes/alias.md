# Hidden revolution between consecutive labels

Two rows show 255 and 0, separated by 129 ms. Did the receiver miss anything? With a fixed 1 ms period and delays from 0 to 128 ms inclusive, there are two answers.

A send interval of 1 ms plus a delay increase of 128 ms fits. A send interval of 257 ms plus a delay decrease of 128 ms also fits. The respective missed counts are 0 and 256. No intermediate count fits the sequence labels. The raw rows are identical, so a larger model cannot distinguish these histories from these rows alone.

Keep both witnesses. Ask for the next row or an independent bound on the delay. Tightening the bound to 127999 microseconds would rule out both histories.
