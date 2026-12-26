# Gap attribution with a known total

With sequence labels 255, 0, 1 at 0, 129, 258 ms, both neighboring pairs admit 0 or 256 missed emissions. They share the middle delay. Two short intervals would require a 256 ms increase in delay. Two long intervals would require the same decrease. Neither fits a delay range of 128 ms.

The two compatible tick histories are [0, 1, 258] and [0, 257, 258]. The total is exactly 256 in each. The gap containing the omissions differs. Adding marginal minima gives a false total of zero. Adding marginal maxima gives an equally false 512.

Record the total and leave the gap undecided. A claim that the first gap alone lost 256 would overstate this trace even if a search receipt verifies.
