# ADS Project — Event-Driven Gate-Level Logic Simulator and Timing Analyzer

**Course:** CSCE 2200 – Applied Data Structures  
**Project:** B4 — Event-Driven Gate-Level Logic Simulator and Timing Analyzer (Team 10)  
**Status:** Milestone 3 Complete (Core Sequential Simulator + All Challenge Features + Qt GUI)

## Overview

This project implements a gate-level digital logic simulator and static timing analyzer in C++17 using **custom data structures** (zero STL containers in `ds/` and `src/`). Given a structural circuit netlist (`.net`) and a stimulus testbench (`.stim`), the tool:

- Parses combinational, sequential (`DFF`), variadic (`>2`-input `AND`/`OR`/`XOR`/`NAND`), and tri-state (`TRIBUF`) netlists into a directed adjacency-list graph.
- Detects and names combinational feedback loops via Kahn's topological sort (`levelize()`) and iterative 3-color DFS (`findLoop()`).
- Performs Static Timing Analysis (STA) using longest-path DP over the DAG, covering both primary outputs and register-to-register (`DFF.D`) paths.
- Simulates four-valued logic (`0`, `1`, `X`, `Z`) with both a **Levelized (compiled-order) simulator** and an **Event-Driven simulator** supporting propagation delays, rising-edge `DFF`s, and periodic `CLOCK` / `INIT` directives.
- Supports two selectable event queues: a **Binary Min-Heap** (`EventQueue`, `O(log k)`) and a **Timing Wheel** (`TimingWheel`, `O(1)` amortized near-term ops) with built-in wall-clock benchmarking.
- Detects unequal-delay logic hazards (**Glitch Detection**), runs **Single Stuck-At Fault Simulation** (`SA0`/`SA1` coverage), exports **VCD waveforms** for GTKWave, and includes an optional **Qt5 GUI** with interactive schematic editing and live waveforms.

## Build and Test

### Using GNU Make (CLI + tests + benchmarks)

```bash
make              # builds sim, test_ds, test_analysis, test_circuits, test_sim, bench_queues
make test         # runs all 4 automated test suites
make bench        # runs Levelized vs Event-Driven, Heap vs TimingWheel, and Fault Coverage tables
make demo         # runs all demo circuits and writes VCD waveforms into waves/
make clean        # removes binaries and generated files
```

### Using CMake (includes optional Qt5 GUI)

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/gui       # if Qt5 Widgets is installed
```

## Command-Line Usage

```bash
./sim <circuit.net> [stimulus.stim] [-o waves.vcd] \
      [--wheel] [--glitches] [--glitch-window N] [--faults] [--bench]
```

Examples:

```bash
# Full adder with VCD export, glitch report, and stuck-at fault coverage
./sim tests/full_adder.net tests/full_adder.stim -o full_adder.vcd --glitches --faults

# 4-bit synchronous counter driven by CLOCK using the O(1) Timing Wheel
./sim tests/counter4.net tests/counter4.stim -o counter4.vcd --wheel --bench

# Static-0 / static-1 logic hazard demonstration
./sim tests/glitch.net tests/glitch.stim --glitches

# 8-bit ripple-carry vs carry-lookahead critical path & evaluation comparison
./sim tests/ripple8.net tests/ripple8_sparse.stim
./sim tests/cla8.net tests/cla8_sparse.stim

# Combinational loop rejection (exit code 2)
./sim tests/loop_error.net
```

## Project Structure

```text
ADS Project/
├── CMakeLists.txt
├── Makefile
├── MainPipeline.pdf
├── README.md
├── ds/                        # Custom data structures (zero STL containers)
│   ├── DynArray.hpp           # Dynamic array replacement for std::vector
│   ├── EventQueue.h           # Auto-growing binary min-heap with FIFO tie-breaking
│   ├── TimingWheel.h          # O(1) circular timing wheel + overflow queue
│   ├── Graph.hpp / Graph.cpp  # Directed adjacency-list circuit graph
│   ├── Hashset.h              # GateHashSet for O(1) per-timestep deduplication
│   ├── Queue.h / Queue.cpp    # Circular array queue (Kahn's algorithm)
│   ├── Stack.h / Stack.cpp    # Array stack (iterative 3-color DFS)
│   └── hashmap_final.hpp      # Separate-chaining FNV-1a HashMap (net name -> id)
├── src/                       # Core simulator and analysis engine (zero STL containers)
│   ├── Logic.hpp              # 4-valued (0/1/X/Z) + variadic + tri-state gate logic
│   ├── ParseUtil.hpp          # C-string tokenizer and integer/error helpers
│   ├── Parser.hpp / .cpp      # Two-pass .net netlist parser
│   ├── SimParser.hpp / .cpp   # .stim parser with CLOCK and INIT directives
│   ├── GraphAlgos.hpp / .cpp  # levelize() (Kahn) and findLoop() (3-color DFS)
│   ├── TimingAnalyzer.hpp/.cpp# Longest-path DP STA (primary outputs + DFF.D paths)
│   ├── SimState.hpp           # Shared net state, eval counter, stuck-at fault hook
│   ├── LevelizedSim.hpp / .cpp# Compiled-order topological simulator (comb + DFF)
│   ├── EventSim.hpp / .cpp    # Event-driven simulator (BinaryHeap & TimingWheel)
│   ├── GlitchDetector.hpp/.cpp# Static-0 / static-1 logic hazard detector
│   ├── FaultSim.hpp / .cpp    # Single stuck-at (SA0/SA1) fault simulator
│   ├── VCDWriter.hpp / .cpp   # IEEE 1364 VCD waveform exporter for GTKWave
│   └── main.cpp               # CLI entry point
├── gui/                       # Optional Qt5 interactive schematic & waveform viewer
│   ├── MainWindow.hpp / .cpp
│   ├── SchematicView.hpp / .cpp
│   ├── WaveformView.hpp / .cpp
│   ├── SimRunner.hpp / .cpp
│   └── main.cpp
├── tests/                     # Circuits, stimuli, expected results, tests & benchmarks
│   ├── full_adder.{net,stim}
│   ├── ripple8.{net,stim}, ripple8_sparse.stim
│   ├── cla8.{net,stim}, cla8_sparse.stim
│   ├── counter.{net,stim}, counter4.{net,stim}
│   ├── glitch.{net,stim}, tribuf.{net,stim}, loop_error.{net,stim}
│   ├── expected/
│   ├── test_ds.cpp, test_analysis.cpp, test_circuits.cpp, test_sim.cpp
│   └── bench_queues.cpp
├── tools/
│   └── gen_adders.py          # Generates tests/ripple8.net and tests/cla8.net
└── docs/
    ├── DesignDocument.md
    └── Verification.md
```

## Input File Formats

### Netlist (`.net`)
One statement per line; `#` starts a comment; keywords are case-insensitive:

```text
INPUT  a b cin
OUTPUT sum cout
XOR    x1   2  a b
XOR    sum  2  x1 cin
AND    all3 2  a b cin      # variadic gates accept >= 2 inputs
DFF    q    1  d clk        # pin 0 = D, pin 1 = CLK (rising-edge triggered)
TRIBUF bus  1  data en      # pin 0 = DATA, pin 1 = EN (en=0 outputs Z)
```

### Stimulus (`.stim`)

```text
<time> <primary-input> <0|1|X|Z>            # timed input transition
CLOCK  <primary-input> <period> <cycles> [startTime]
INIT   <dff-net> <0|1|X>                    # optional DFF initial state (default 0)
```

See [docs/DesignDocument.md](docs/DesignDocument.md) for architecture, complexity proofs, and design trade-offs, and [docs/Verification.md](docs/Verification.md) for verified test and benchmark tables.
