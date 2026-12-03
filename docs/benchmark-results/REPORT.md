# Measured SafeAPI benchmarks

Measured 2026-10-19T11:09:06.709Z. AMD Ryzen 7 7735HS with Radeon Graphics        ; win32/x64; Node v24.19.0.

Five recorded trials after one warm-up per policy size. Full environment, raw samples and summary statistics: [results.json](results.json). Build flags are in JSON; comparisons require identical flags and hardware.

| Rules | Source bytes | CLI median ms | Graph median ms | Analysis median ms | Verification median ms | Optimization median ms | IR before/after bytes | JS bytes | Explored inputs sum |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| 10 | 1004 | 26.298 | 0.125 | 0.051 | 12.613 | 0.673 | 5729/5729 | 13949 | 1440 |
| 50 | 5004 | 34.745 | 0.540 | 0.135 | 137.748 | 3.115 | 27849/27849 | 27831 | 7200 |
| 100 | 10004 | 42.061 | 1.250 | 0.260 | 189.240 | 5.681 | 55500/55500 | 45233 | 7200 |

Authorization: 5,000 warm-up calls per case; five batches of 10,000 calls. Latency is the batch mean, not individual request tail latency.

| Case | Median batch mean µs/call | Median calls/s |
| --- | ---: | ---: |
| owner-allow | 3.864 | 258776 |
| non-owner-deny | 4.436 | 225434 |
| explicit-deny | 3.269 | 305929 |
| default-deny | 3.005 | 332800 |

CLI measurements include process startup and file output; phases use the real compiler library, with verification timed separately. Authorization excludes HTTP, database, audit and rate limiting. Explored counts sum across properties and repeat inputs; they are not unique states. Verification is bounded (50 route samples), so larger policies can truncate coverage. Node RSS snapshots include this harness; compiler peak memory is not measured. No optimization speedup or production capacity is claimed.
