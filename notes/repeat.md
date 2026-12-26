# Equal counters on distinct emissions

Two rows with label 87 arrive 256.1 ms apart. This synthetic recorder guarantees distinct ordered emissions. Returning to 87 requires a positive multiple of 256 ticks. A 1 ms period and delay ceiling of 250 microseconds leave only 256 ticks, so 255 intervening emissions went unobserved.

If a recorder can duplicate a packet, the distinct-emission assumption must be checked upstream. Preserve row identity and source-session boundaries. Never deduplicate by the sequence field alone.
