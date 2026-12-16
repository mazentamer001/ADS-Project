// =============================================================================
// main.cpp -- Command-line interface for the Event-Driven Logic Simulator
//
//   sim <circuit.net> [stimulus.stim] [-o waves.vcd]
//       [--wheel] [--glitches] [--glitch-window N] [--faults] [--bench]
//
// Flow: load netlist -> loop check -> levelized sim -> event-driven sim ->
//       glitch detection -> (optional) fault simulation / queue benchmark ->
//       VCD waveform export -> static timing analysis.
// =============================================================================
#include "Parser.hpp"
#include "SimParser.hpp"
#include "ParseUtil.hpp"
#include "TimingAnalyzer.hpp"
#include "VCDWriter.hpp"
#include "GraphAlgos.hpp"
#include "LevelizedSim.hpp"
#include "EventSim.hpp"
#include "GlitchDetector.hpp"
#include "FaultSim.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>

static void usage(const char* prog) {
    fprintf(stderr,
            "usage: %s <circuit.net> [stimulus.stim] [-o waves.vcd]\n"
            "          [--wheel] [--glitches] [--glitch-window N] [--faults] [--bench]\n",
            prog);
}

// Names the gates on the detected combinational cycle.
static void reportLoop(const Graph& g, const TimingAnalyzer& ta) {
    DynArray<int> cycle;
    if (findLoop(g, cycle) && !cycle.empty()) {
        fprintf(stderr, "error: combinational loop detected:");
        for (int i = 0; i < cycle.size(); i++) {
            fprintf(stderr, " %s ->", g.gate(cycle[i]).name);
        }
        fprintf(stderr, " %s\n", g.gate(cycle[0]).name);
        return;
    }
    fprintf(stderr, "error: combinational loop detected. Gates involved or downstream of it:");
    for (int i = 0; i < ta.loopGates().size(); i++)
        fprintf(stderr, " %s", g.gate(ta.loopGates()[i]).name);
    fprintf(stderr, "\n");
}

static bool logsEqual(const DynArray<ValueChange>& a, const DynArray<ValueChange>& b) {
    if (a.size() != b.size()) return false;
    for (int i = 0; i < a.size(); i++) {
        if (a[i].getTime() != b[i].getTime() ||
            a[i].getGate() != b[i].getGate() ||
            a[i].getVal()  != b[i].getVal())
            return false;
    }
    return true;
}

int main(int argc, char** argv) {
    const char* netFile  = nullptr;
    const char* stimFile = nullptr;
    const char* vcdFile  = nullptr;
    QueueKind   queueKind = QUEUE_HEAP;
    bool        showGlitches = false;
    int         glitchWindow = -1;
    bool        runFaults = false;
    bool        runBench  = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) { usage(argv[0]); return 1; }
            vcdFile = argv[++i];
        } else if (strcmp(argv[i], "--wheel") == 0) {
            queueKind = QUEUE_TIMING_WHEEL;
        } else if (strcmp(argv[i], "--glitches") == 0) {
            showGlitches = true;
        } else if (strcmp(argv[i], "--glitch-window") == 0) {
            if (i + 1 >= argc || !parseNonNegInt(argv[i + 1], glitchWindow)) {
                usage(argv[0]); return 1;
            }
            showGlitches = true;
            i++;
        } else if (strcmp(argv[i], "--faults") == 0) {
            runFaults = true;
        } else if (strcmp(argv[i], "--bench") == 0) {
            runBench = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(argv[0]); return 0;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            usage(argv[0]); return 1;
        } else if (!netFile)  netFile  = argv[i];
        else if (!stimFile)   stimFile = argv[i];
        else { usage(argv[0]); return 1; }
    }
    if (!netFile) { usage(argv[0]); return 1; }

    // 1. Load netlist
    Parser p;
    if (!p.load(netFile)) return 1;
    printf("Loaded %s: %d gates, %d wires, %d inputs, %d outputs\n", netFile,
           p.g.numGates(), p.g.numEdges(), p.inputs.size(), p.outputs.size());

    // 2. Loop check + static timing analysis
    TimingAnalyzer ta;
    if (!ta.analyze(p.g)) { reportLoop(p.g, ta); return 2; }
    printf("Loop check: no combinational loops\n");

    // 3. Load stimulus
    SimParser sp;
    if (stimFile) {
        if (!sp.load(stimFile, p)) return 1;
        printf("Loaded %s: %d input changes at %d time steps, last time %d",
               stimFile, sp.numEvents(), sp.numTimeSteps(), sp.lastTime());
        if (!sp.clocks.empty())
            printf(" (%d clock%s)", sp.clocks.size(), sp.clocks.size() == 1 ? "" : "s");
        printf("\n");
    }

    // 4. Simulation + VCD waveform + optional analyses
    VCDWriter vcd;
    if (vcdFile && !vcd.open(vcdFile, p.g)) return 1;

    int endTime = sp.lastTime();
    if (stimFile) {
        // Levelized simulation: evaluates every gate once per vector in topological order.
        LevelizedSim lev(p.g);
        lev.run(sp.events, ta.topoOrder(), &sp.inits);
        lev.print();

        // Event-driven simulation: evaluates only affected gates with delays.
        EventSim ev(p.g);
        ev.run(sp.events, 1000000, queueKind, &sp.inits);
        printf("[Queue: %s]\n", queueKind == QUEUE_TIMING_WHEEL ? "TimingWheel" : "BinaryHeap");
        ev.print();

        // Replay all value changes to VCD if requested.
        const DynArray<ValueChange>& ch = ev.changes();
        for (int i = 0; i < ch.size(); i++)
            vcd.change(ch[i].getTime(), ch[i].getGate(), ch[i].getVal());
        if (ev.endTime() > endTime) endTime = ev.endTime();

        // Verify settled outputs match between levelized and event-driven simulators.
        int mismatches = 0;
        for (int v = 0; v < lev.numVectors(); v++) {
            int t = (v + 1 < lev.numVectors())
                        ? lev.vectorTime(v + 1) - 1
                        : (ev.endTime() > lev.vectorTime(v) ? ev.endTime() : lev.vectorTime(v));
            for (int k = 0; k < lev.numOutputs(); k++) {
                if (ev.valueAt(lev.outputGate(k), t) != lev.outputValue(v, k))
                    mismatches++;
            }
        }
        if (mismatches == 0)
            printf("Results match: both simulators give the same settled outputs\n");
        else
            printf("Results differ in %d place(s) (inputs may change before the circuit settles)\n", mismatches);

        printf("Levelized evaluations: %d     Event-driven evaluations: %d\n",
               lev.evaluations(), ev.evaluations());

        // Glitch detection
        GlitchDetector gd;
        gd.analyze(p.g, ev.changes(), sp.events, glitchWindow);
        if (showGlitches)
            gd.print(p.g);
        else
            printf("Glitches detected: %d (use --glitches for details)\n", gd.count());

        // Optional binary-heap vs timing-wheel benchmark on this circuit
        if (runBench) {
            using Clock = std::chrono::steady_clock;
            EventSim evHeap(p.g), evWheel(p.g);
            auto t0 = Clock::now();
            evHeap.run(sp.events, 1000000, QUEUE_HEAP, &sp.inits);
            auto t1 = Clock::now();
            evWheel.run(sp.events, 1000000, QUEUE_TIMING_WHEEL, &sp.inits);
            auto t2 = Clock::now();

            double heapUs  = std::chrono::duration<double, std::micro>(t1 - t0).count();
            double wheelUs = std::chrono::duration<double, std::micro>(t2 - t1).count();
            bool exact = logsEqual(evHeap.changes(), evWheel.changes());
            printf("Queue benchmark (%d events): Heap=%.2f us, TimingWheel=%.2f us, identical=%s\n",
                   evHeap.eventsProcessed(), heapUs, wheelUs, exact ? "YES" : "NO");
        }

        // Optional stuck-at fault simulation
        if (runFaults) {
            FaultSim fs(p.g);
            fs.run(sp.events, ta.topoOrder(), &sp.inits);
            fs.print();
        }
    }

    if (vcd.isOpen()) {
        vcd.close(endTime);
        printf("Waveform written to %s\n", vcdFile);
    }

    // 5. Static timing analysis report
    ta.print(p.g);
    return 0;
}
