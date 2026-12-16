# Verification & Experimental Results

Verified with `g++ -std=c++17 -O2 -Wall -Wextra -pedantic` (zero compiler warnings, zero STL containers in `ds/` and `src/`).

## Build and Automated Test Commands

```bash
make clean && make
make test
make bench
make demo
```

## Automated Test Suite Results

| Test Executable | Coverage | Result |
|---|---|---|
| `./test_ds` | `EventQueue` FIFO tie-break & auto-grow, `TimingWheel` equivalence/wrap-around/overflow/reuse, `HashMap` rehash, `GateHashSet`, `Queue`, `Stack`, `DynArray`, `Graph` pin & variadic/`TRIBUF` validation | **PASS** |
| `./test_analysis tests` | `GraphAlgos::levelize()`, `GraphAlgos::findLoop()`, combinational & sequential reg-to-reg `TimingAnalyzer`, `VCDWriter` | **PASS** |
| `./test_circuits` | `full_adder` (4), `ripple8` (17) vs `cla8` (10), `counter` (2), `counter4` (4), `glitch` (5), `tribuf` (2), `loop_error` rejection | **PASS** |
| `./test_sim` | End-to-end exact output verification across `full_adder`, `ripple8`, `cla8` (dense & sparse), `counter`, `counter4` (`CLOCK`), `INIT` override, `glitch`, `tribuf`, `Heap == TimingWheel` log equality, and `FaultSim` coverage | **PASS** |

## Experimental Results (`./bench_queues`)

### Table 1: Levelized vs. Event-Driven Simulation & Critical Paths

| Circuit | Gates | Critical Delay | Vectors | Levelized Evals | Event-Driven Evals | Event / Levelized | Glitches |
|---|---:|---:|---:|---:|---:|---:|---:|
| `full_adder` | 10 | 4 | 8 | 56 | 49 | 87.5% | 2 |
| `ripple8` (dense) | 66 | 17 | 4 | 196 | 330 | 168.4% | 77 |
| `cla8` (dense) | 110 | 10 | 4 | 372 | 374 | 100.5% | 16 |
| `ripple8` (sparse) | 66 | 17 | 17 | 833 | 206 | **24.7%** | 4 |
| `cla8` (sparse) | 110 | 10 | 17 | 1581 | 376 | **23.8%** | 4 |
| `counter` (1-bit) | 4 | 2 | 8 | 20 | 14 | 70.0% | 0 |
| `counter4` (4-bit `CLOCK`) | 15 | 4 | 33 | 394 | 189 | **48.0%** | 10 |
| `glitch` (hazards) | 10 | 5 | 3 | 21 | 28 | 133.3% | 2 |
| `tribuf` (4-valued `Z`) | 9 | 2 | 6 | 36 | 30 | 83.3% | 0 |
| `wide_32_slices` (low-activity) | 192 | 7 | 33 | 5280 | 320 | **6.1%** | 0 |

### Table 2: Binary Min-Heap (`EventQueue`) vs. `TimingWheel` (average over 5 runs)

| Fanout Mesh (`W x D`, pulses) | Gates | Peak Queue (`k`) | Events Processed | Heap (ms) | Timing Wheel (ms) | Speedup | Identical Log |
|---|---:|---:|---:|---:|---:|---:|:---:|
| `128 x 4` (10 vecs) | 513 | 1,276 | 13,258 | 1.958 | 0.877 | **2.23x** | YES |
| `512 x 4` (10 vecs) | 2,049 | 5,092 | 53,002 | 7.082 | 2.179 | **3.25x** | YES |
| `1024 x 6` (12 vecs) | 6,145 | 19,779 | 250,956 | 25.076 | 7.421 | **3.38x** | YES |
| `2048 x 6` (15 vecs) | 12,289 | 39,558 | 640,143 | 67.282 | 21.175 | **3.18x** | YES |
| `4096 x 6` (15 vecs) | 24,577 | 79,110 | 1,280,271 | 143.825 | 44.235 | **3.25x** | YES |

### Table 3: Stuck-At Fault Simulation Coverage

| Circuit | Total Faults | Detected | Undetected | Coverage |
|---|---:|---:|---:|---:|
| `full_adder` | 16 | 16 | 0 | **100.00%** |
| `ripple8` (dense) | 114 | 105 | 9 | 92.11% |
| `cla8` (dense) | 202 | 153 | 49 | 75.74% |
| `counter` (1-bit) | 6 | 6 | 0 | **100.00%** |
| `counter4` (4-bit) | 22 | 22 | 0 | **100.00%** |
| `glitch` | 16 | 8 | 8 | 50.00% |
| `tribuf` | 12 | 11 | 1 | 91.67% |
