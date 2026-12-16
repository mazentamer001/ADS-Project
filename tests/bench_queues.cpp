// tests/bench_queues.cpp -- Reproducible experimental benchmarks for Report Section 1.6:
//   Table 1: Levelized vs Event-Driven gate evaluations across dense, sparse,
//            sequential, and wide low-activity circuits.
//   Table 2: Binary Min-Heap (EventQueue, O(log k)) vs TimingWheel (O(1))
//            runtime scaling across synthetic circuits with increasing active
//            queue depth k and event volume.
//   Table 3: Stuck-at fault coverage summary on project test circuits.
#include "Parser.hpp"
#include "SimParser.hpp"
#include "TimingAnalyzer.hpp"
#include "LevelizedSim.hpp"
#include "EventSim.hpp"
#include "GlitchDetector.hpp"
#include "FaultSim.hpp"

#include <chrono>
#include <cstdio>

using Clock = std::chrono::steady_clock;

static bool sameLog(const DynArray<ValueChange>& a, const DynArray<ValueChange>& b) {
    if (a.size() != b.size()) return false;
    for (int i = 0; i < a.size(); ++i) {
        if (a[i].getTime() != b[i].getTime() ||
            a[i].getGate() != b[i].getGate() ||
            a[i].getVal()  != b[i].getVal())
            return false;
    }
    return true;
}

static void benchCircuitFile(const char* label, const char* netPath, const char* stimPath) {
    Parser p;
    if (!p.load(netPath)) return;
    TimingAnalyzer ta;
    if (!ta.analyze(p.g)) return;
    SimParser sp;
    if (!sp.load(stimPath, p)) return;

    LevelizedSim lev(p.g);
    lev.run(sp.events, ta.topoOrder(), &sp.inits);

    EventSim ev(p.g);
    ev.run(sp.events, 1000000, QUEUE_HEAP, &sp.inits);

    GlitchDetector gd;
    gd.analyze(p.g, ev.changes(), sp.events);

    double ratio = lev.evaluations() > 0
                       ? (100.0 * ev.evaluations()) / lev.evaluations()
                       : 0.0;
    std::printf("| %-24s | %4d | %5d | %6d | %8d | %8d | %6.1f%% | %4d |\n",
                label, p.g.numGates(), ta.criticalDelay(),
                lev.numVectors(), lev.evaluations(), ev.evaluations(),
                ratio, gd.count());
}

// Build a wide circuit with `slices` parallel 4-gate chains (total 5*slices + 1 nodes)
// where only 1 slice switches per input vector (~1/slices switching activity).
static void benchWideLowActivity(int slices, int vectors) {
    Graph g;
    DynArray<int> ins;
    char name[32];
    for (int s = 0; s < slices; ++s) {
        std::snprintf(name, sizeof name, "in_%d", s);
        int in = g.addGate(name, GATE_INPUT, 0);
        ins.push_back(in);
        int prev = in;
        for (int stage = 0; stage < 4; ++stage) {
            std::snprintf(name, sizeof name, "g_%d_%d", s, stage);
            int gid = g.addGate(name, GATE_NOT, 1 + (stage % 3));
            g.addEdge(prev, gid, 0);
            prev = gid;
        }
        std::snprintf(name, sizeof name, "o_%d$out", s);
        int out = g.addGate(name, GATE_OUTPUT, 0);
        g.addEdge(prev, out, 0);
    }

    TimingAnalyzer ta;
    ta.analyze(g);

    DynArray<StimEvent> stim;
    for (int s = 0; s < slices; ++s) {
        StimEvent e = { 0, ins[s], '0' };
        stim.push_back(e);
    }
    for (int v = 1; v <= vectors; ++v) {
        int s = (v - 1) % slices;
        char val = (((v - 1) / slices) % 2 == 0) ? '1' : '0';
        StimEvent e = { v * 20, ins[s], val };
        stim.push_back(e);
    }

    LevelizedSim lev(g);
    lev.run(stim, ta.topoOrder());
    EventSim ev(g);
    ev.run(stim, 2000000, QUEUE_TIMING_WHEEL);

    double ratio = (100.0 * ev.evaluations()) / lev.evaluations();
    char label[32];
    std::snprintf(label, sizeof label, "wide_%d_slices (low-act)", slices);
    std::printf("| %-24s | %4d | %5d | %6d | %8d | %8d | %6.1f%% | %4d |\n",
                label, g.numGates(), ta.criticalDelay(),
                lev.numVectors(), lev.evaluations(), ev.evaluations(),
                ratio, 0);
}

// Build a synthetic fanout-mesh circuit that keeps many events simultaneously
// queued in the priority queue (high peak queue size k) to compare Heap O(log k)
// against TimingWheel O(1).
static void benchQueueScaling(int width, int depth, int pulses) {
    Graph g;
    char name[32];
    int root = g.addGate("clk", GATE_INPUT, 0);

    DynArray<int> prevLayer;
    for (int w = 0; w < width; ++w) {
        std::snprintf(name, sizeof name, "l0_%d", w);
        int id = g.addGate(name, GATE_NOT, 1 + (w % 16));
        g.addEdge(root, id, 0);
        prevLayer.push_back(id);
    }
    for (int d = 1; d < depth; ++d) {
        DynArray<int> curLayer;
        for (int w = 0; w < width; ++w) {
            std::snprintf(name, sizeof name, "l%d_%d", d, w);
            int delay = 1 + ((w * 7 + d * 3) % 16);
            int id = g.addGate(name, GATE_XOR, delay);
            g.addEdge(prevLayer[w], id, 0);
            g.addEdge(prevLayer[(w + 1) % width], id, 1);
            curLayer.push_back(id);
        }
        prevLayer = curLayer;
    }

    DynArray<StimEvent> stim;
    for (int p = 0; p < pulses; ++p) {
        StimEvent e = { p * 10, root, (p % 2 == 0) ? '0' : '1' };
        stim.push_back(e);
    }

    const int runs = 5;
    double heapMs = 0.0, wheelMs = 0.0;
    int events = 0, peakHeap = 0, peakWheel = 0;
    bool exact = true;

    for (int r = 0; r < runs; ++r) {
        EventSim evH(g), evW(g);
        auto t0 = Clock::now();
        evH.run(stim, 5000000, QUEUE_HEAP);
        auto t1 = Clock::now();
        evW.run(stim, 5000000, QUEUE_TIMING_WHEEL);
        auto t2 = Clock::now();

        heapMs  += std::chrono::duration<double, std::milli>(t1 - t0).count();
        wheelMs += std::chrono::duration<double, std::milli>(t2 - t1).count();
        events    = evH.eventsProcessed();
        peakHeap  = evH.maxQueueSize();
        peakWheel = evW.maxQueueSize();
        if (r == 0) exact = sameLog(evH.changes(), evW.changes());
    }
    heapMs  /= runs;
    wheelMs /= runs;
    double speedup = (wheelMs > 0.0) ? (heapMs / wheelMs) : 0.0;

    std::printf("| %4dx%-2d (%2d vecs) | %6d | %7d | %8d | %9.3f | %9.3f | %6.2fx | %s |\n",
                width, depth, pulses, g.numGates(), peakHeap, events,
                heapMs, wheelMs, speedup,
                (exact && peakHeap == peakWheel) ? "YES" : "NO");
}

static void benchFaultCoverage(const char* label, const char* netPath, const char* stimPath) {
    Parser p;
    if (!p.load(netPath)) return;
    TimingAnalyzer ta;
    if (!ta.analyze(p.g)) return;
    SimParser sp;
    if (!sp.load(stimPath, p)) return;
    FaultSim fs(p.g);
    fs.run(sp.events, ta.topoOrder(), &sp.inits);
    std::printf("| %-20s | %6d | %8d | %10d | %7.2f%% |\n",
                label, fs.totalFaults(), fs.detectedCount(),
                fs.undetectedCount(), fs.coveragePercent());
}

int main() {
    std::printf("\n=== Table 1: Levelized vs Event-Driven Simulation ===\n");
    std::printf("| Circuit                  | Gates| CritD |  Vecs  |  LevelEv |  EventEv | Ev/Lev  | Glit |\n");
    std::printf("|--------------------------|------|-------|--------|----------|----------|---------|------|\n");
    benchCircuitFile("full_adder",           "tests/full_adder.net", "tests/full_adder.stim");
    benchCircuitFile("ripple8 (dense)",      "tests/ripple8.net",    "tests/ripple8.stim");
    benchCircuitFile("cla8 (dense)",         "tests/cla8.net",       "tests/cla8.stim");
    benchCircuitFile("ripple8 (sparse)",     "tests/ripple8.net",    "tests/ripple8_sparse.stim");
    benchCircuitFile("cla8 (sparse)",        "tests/cla8.net",       "tests/cla8_sparse.stim");
    benchCircuitFile("counter (1-bit)",      "tests/counter.net",    "tests/counter.stim");
    benchCircuitFile("counter4 (4-bit CLK)", "tests/counter4.net",   "tests/counter4.stim");
    benchCircuitFile("glitch (hazards)",     "tests/glitch.net",     "tests/glitch.stim");
    benchCircuitFile("tribuf (4-val Z)",     "tests/tribuf.net",     "tests/tribuf.stim");
    benchWideLowActivity(32, 32);

    std::printf("\n=== Table 2: Binary Heap vs Timing Wheel (avg over 5 runs) ===\n");
    std::printf("| Mesh (W x D, vecs) |  Gates | Peak Q  |   Events |  Heap(ms) | Wheel(ms) | Speedup | Same |\n");
    std::printf("|--------------------|--------|---------|----------|-----------|-----------|---------|------|\n");
    benchQueueScaling(128,  4, 10);
    benchQueueScaling(512,  4, 10);
    benchQueueScaling(1024, 6, 12);
    benchQueueScaling(2048, 6, 15);
    benchQueueScaling(4096, 6, 15);

    std::printf("\n=== Table 3: Stuck-At Fault Simulation Coverage ===\n");
    std::printf("| Circuit              | Faults | Detected | Undetected | Coverage |\n");
    std::printf("|----------------------|--------|----------|------------|----------|\n");
    benchFaultCoverage("full_adder",      "tests/full_adder.net", "tests/full_adder.stim");
    benchFaultCoverage("ripple8 (dense)", "tests/ripple8.net",    "tests/ripple8.stim");
    benchFaultCoverage("cla8 (dense)",    "tests/cla8.net",       "tests/cla8.stim");
    benchFaultCoverage("counter (1-bit)", "tests/counter.net",    "tests/counter.stim");
    benchFaultCoverage("counter4 (4-bit)","tests/counter4.net",   "tests/counter4.stim");
    benchFaultCoverage("glitch",          "tests/glitch.net",     "tests/glitch.stim");
    benchFaultCoverage("tribuf",          "tests/tribuf.net",     "tests/tribuf.stim");
    std::printf("\n");
    return 0;
}
