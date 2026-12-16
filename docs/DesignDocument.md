# Design Document

## 1. Project Purpose and Scope

This project implements an event-driven gate-level digital logic simulator and static timing analyzer in C++17. It parses structural netlists (`.net`) and testbench stimuli (`.stim`), checks for combinational feedback loops, computes critical-path timing across both combinational outputs and register-to-register paths, runs both levelized and event-driven four-valued (`0`/`1`/`X`/`Z`) simulation (including rising-edge `DFF`s, periodic `CLOCK` definitions, variadic gates, and tri-state buffers), detects unequal-delay glitches, evaluates single stuck-at fault coverage, benchmarks a Binary Min-Heap against an `O(1)` Timing Wheel, exports GTKWave-compatible VCD waveforms, and optionally displays interactive schematics and waveforms in a Qt5 GUI.

All core data structures (`ds/`) and simulation/analysis modules (`src/`) are implemented from scratch without C++ STL containers.

## 2. System Architecture

### 2.1 Parsing Layer
- **`Parser`** (`src/Parser.hpp/.cpp`) reads `.net` files in two passes so forward references work cleanly:
  - Pass 1 validates keywords, delays, name constraints, and pin counts (`NOT`: 1, `DFF`/`TRIBUF`: 2, `AND`/`OR`/`XOR`/`NAND`: `>= 2`), creates gate vertices, and populates `HashMap<int>` (`net name -> gate id`).
  - Pass 2 resolves input net names in `O(1)` average time and adds directed pin-annotated wires to `Graph`.
- **`SimParser`** (`src/SimParser.hpp/.cpp`) reads timed input events (`<time> <net> <val>`), `CLOCK <net> <period> <cycles> [startTime]` directives, and `INIT <dff> <val>` overrides, then expands and stably merges clock edges with explicit stimulus lines in non-decreasing time order.

### 2.2 Graph & Preprocessing Layer
- **`Graph`** (`ds/Graph.hpp/.cpp`) stores gates and edges in `DynArray` containers indexed by integer IDs. Edges entering a `GATE_DFF` are marked non-combinational (`isCombinationalEdge() == false`), cleanly breaking sequential feedback loops during topological sorting and static timing analysis.
- **`GraphAlgos`** (`src/GraphAlgos.hpp/.cpp`):
  - `levelize()` runs Kahn's algorithm using custom `Queue` and `combInDegree()`, producing a topological order and logic level per gate in `O(V + E)`.
  - `findLoop()` runs an iterative 3-color (`WHITE`/`GRAY`/`BLACK`) DFS using custom `Stack` to return the exact cycle of gates for error reporting in `O(V + E)`.

### 2.3 Simulation Layer
- **`SimState`** (`src/SimState.hpp`) holds net values (`DynArray<char>`), the shared evaluation counter (`evalCount`), multi-input and `DFF` evaluation helpers, and a zero-overhead single stuck-at fault hook (`faultGate`, `faultVal`). Sharing `SimState` guarantees fair evaluation counting between simulators.
- **`LevelizedSim`** (`src/LevelizedSim.hpp/.cpp`) processes each distinct stimulus timestamp by detecting rising clock edges (`0 -> 1`) on `DFF`s, sampling all triggered `D` pins before updating any `Q` (non-blocking register semantics), and performing one topological pass over combinational/tri-state/output gates in `O(V + E)` per vector.
- **`EventSim`** (`src/EventSim.hpp/.cpp`) executes discrete-event simulation with transport propagation delays. At each timestamp `t`:
  1. Pops and applies all events due at `t`, logs real value transitions (`ValueChange`), and marks affected downstream gates once via `GateHashSet`. For `GATE_DFF`, only a rising edge on pin 1 (`CLK`) triggers evaluation.
  2. Evaluates each marked gate once and schedules its output at `t + delay` only if it differs from the gate's `projected` future value.
  - Templated internally over the queue type so both **`EventQueue`** (Binary Min-Heap) and **`TimingWheel`** (`O(1)` circular wheel) execute the identical simulation algorithm.

### 2.4 Analysis & Output Layer
- **`TimingAnalyzer`** (`src/TimingAnalyzer.hpp/.cpp`) reuses `GraphAlgos::levelize()` and performs longest-path DP (`arrival[g] = delay[g] + max(arrival[driver])`) in `O(V + E)`. Endpoints include both primary `GATE_OUTPUT` nodes and `GATE_DFF` data inputs (`pin 0 = D`), accurately capturing register-to-register critical paths.
- **`GlitchDetector`** (`src/GlitchDetector.hpp/.cpp`) scans the chronological `ValueChange` log in `O(changes + stim + V)` to detect transient known pulses (`0->1->0` static-0 and `1->0->1` static-1 hazards) occurring within the same stimulus interval (or within a user-specified time window).
- **`FaultSim`** (`src/FaultSim.hpp/.cpp`) runs one golden `LevelizedSim` pass followed by `SA0`/`SA1` fault injection on every non-probe net, reporting first detecting vector/output and overall fault coverage percentage.
- **`VCDWriter`** (`src/VCDWriter.hpp/.cpp`) emits IEEE 1364 VCD headers and deduplicated value transitions viewable in GTKWave.
- **`gui/`** wraps the exact same `app_lib` pipeline in Qt5 (`MainWindow`, `SchematicView`, `WaveformView`, `SimRunner`) without modifying `ds/` or `src/`.

## 3. Data-Structure and Algorithm Summary

| Structure / Algorithm | Implementation & Role | Core Operations | Complexity |
|---|---|---|---|
| `DynArray<T>` | Contiguous doubling dynamic array backing gates, edges, logs | `operator[]`, `push_back`, `resize`, `clear` | `O(1)` access; `O(1)` amortized append |
| `Graph` | Directed adjacency list (gates + pin-tagged wire edges) | `addGate`, `addEdge`, `combInDegree` | `O(1)` amortized add; `O(V + E)` space |
| `Queue` | Resizable circular array for Kahn's topological sort | `enqueue`, `dequeue`, `front` | `O(1)` amortized |
| `Stack` | Resizable array for iterative 3-color DFS | `push`, `pop`, `top` | `O(1)` amortized |
| `HashMap<T>` | Separate chaining with FNV-1a hash (`net name -> gate id`) | `put`, `get`, `contains`, `removekey` | `O(1)` avg; `O(n)` rehash |
| `GateHashSet` | Separate chaining with Fibonacci hash; per-step deduplication | `insert`, `contains`, `remove`, `clear` | `O(1)` avg; `O(n)` rehash |
| `EventQueue` | Auto-growing binary min-heap ordered by `(time, seq)` | `push`, `pop`, `peek`, `nextTime` | `O(log k)` push/pop; `O(k log k)` total |
| `TimingWheel` | Circular power-of-2 FIFO slot array + node pool + overflow heap | `push`, `pop`, `peek`, `nextTime` | `O(1)` near-term push/pop; `O(k)` near-term total |
| `levelize` / `findLoop` | Kahn's algorithm + iterative 3-color DFS | topo sort, logic levels, cycle extraction | `O(V + E)` |
| `TimingAnalyzer` | Longest-path DP over topological order (outputs + `DFF.D`) | arrival DP, path reconstruction | `O(V + E)` |
| `GlitchDetector` | Single-pass chronological hazard scan | static-0 / static-1 pulse detection | `O(changes + stim + V)` |
| `FaultSim` | Serial single stuck-at (`SA0`/`SA1`) simulation | golden vs. faulty output comparison | `O(V * vectors * (V + E))` |

## 4. Key Design Trade-Offs

1. **Binary Min-Heap vs. Timing Wheel:** The binary min-heap handles arbitrary timestamps uniformly in `O(log k)` per event, whereas the Timing Wheel exploits bounded gate delays to schedule/pop near-term events in `O(1)` using a circular FIFO slot array and recycled node free-list, delegating far-future stimulus events to an overflow heap so large idle time gaps jump instantaneously while preserving global FIFO tie-breaking. Measured speedups on large fanout meshes reach **3.2×–3.4×** with bit-identical simulation logs.
2. **Levelized vs. Event-Driven Simulation:** Levelized simulation evaluates every gate once per vector (`O(V + E)`), ignoring delays. Event-driven simulation skips quiescent subcircuits (cutting evaluations by **75%–94%** on sparse/low-activity workloads), but on dense vectors with heavy unequal-delay glitching (e.g., 8-bit ripple-carry adder), intermediate hazards cause multiple evaluations per gate.
3. **Transport vs. Inertial Delay:** Transport delay delivers every scheduled event without filtering narrow pulses, keeping the queue simple and making glitches visible in waveforms and detectable by `GlitchDetector`.
4. **Power-On Reset for DFFs:** Initializing `GATE_DFF` outputs to `'0'` (overridable via `.stim` `INIT`) prevents reset-free feedback counters from locking in `'X'`, while non-blocking sample-then-update semantics guarantee correct behavior across cascaded flip-flops.
5. **Sequential Boundaries in STA:** Treating wires into `DFF`s as non-combinational breaks cycles during topological sorting, and including `DFF.D` pins as DP endpoints ensures register-to-register paths determine the reported critical delay.
