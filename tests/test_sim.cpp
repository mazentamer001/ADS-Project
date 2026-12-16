// tests/test_sim.cpp -- End-to-end simulation regression suite:
//   - Levelized vs EventSim (BinaryHeap AND TimingWheel) agreement
//   - Full adder truth table + 8-bit RCA & CLA exact arithmetic checks
//   - Sparse switching activity efficiency check
//   - Sequential 1-bit & 4-bit counters with CLOCK + INIT override
//   - Static-0 & static-1 glitch detection
//   - Tri-state buffer (Z) & variadic (>2 input) gates
//   - Stuck-at fault simulation (full vs partial coverage)
#include "Parser.hpp"
#include "SimParser.hpp"
#include "TimingAnalyzer.hpp"
#include "LevelizedSim.hpp"
#include "EventSim.hpp"
#include "GlitchDetector.hpp"
#include "FaultSim.hpp"
#include <cstdio>

static int failures = 0;
#define CHECK(expr) do { if (!(expr)) { std::printf("FAIL line %d: %s\n", __LINE__, #expr); ++failures; } } while (0)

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

static void checkSettledMatch(const LevelizedSim& lev, const EventSim& ev) {
    for (int v = 0; v < lev.numVectors(); ++v) {
        int t = (v + 1 < lev.numVectors())
                    ? lev.vectorTime(v + 1) - 1
                    : (ev.endTime() > lev.vectorTime(v) ? ev.endTime() : lev.vectorTime(v));
        for (int k = 0; k < lev.numOutputs(); ++k) {
            CHECK(ev.valueAt(lev.outputGate(k), t) == lev.outputValue(v, k));
        }
    }
}

static void testFullAdder() {
    Parser p; CHECK(p.load("tests/full_adder.net"));
    TimingAnalyzer ta; CHECK(ta.analyze(p.g));
    SimParser sp; CHECK(sp.load("tests/full_adder.stim", p));

    LevelizedSim lev(p.g);
    lev.run(sp.events, ta.topoOrder(), &sp.inits);

    EventSim evHeap(p.g), evWheel(p.g);
    CHECK(evHeap.run(sp.events, 1000000, QUEUE_HEAP, &sp.inits));
    CHECK(evWheel.run(sp.events, 1000000, QUEUE_TIMING_WHEEL, &sp.inits));
    CHECK(sameLog(evHeap.changes(), evWheel.changes()));
    checkSettledMatch(lev, evHeap);

    // Exact truth table for all 8 combinations (000..111)
    const char expSum[8]  = { '0','1','1','0','1','0','0','1' };
    const char expCout[8] = { '0','0','0','1','0','1','1','1' };
    CHECK(lev.numVectors() == 8);
    CHECK(lev.numOutputs() == 2);
    for (int v = 0; v < 8; ++v) {
        CHECK(lev.outputValue(v, 0) == expSum[v]);
        CHECK(lev.outputValue(v, 1) == expCout[v]);
    }

    // Glitch check: full_adder.stim triggers 2 glitches on sum (t=42..44, t=122..124)
    GlitchDetector gd;
    gd.analyze(p.g, evHeap.changes(), sp.events);
    CHECK(gd.count() == 2);

    // Fault simulation: all 8 truth-table vectors must give 100% fault coverage (16/16)
    FaultSim fs(p.g);
    fs.run(sp.events, ta.topoOrder(), &sp.inits);
    CHECK(fs.totalFaults() == 16);
    CHECK(fs.detectedCount() == 16);
    CHECK(fs.undetectedCount() == 0);
}

static void testAdder8(const char* netPath, const char* stimPath, const char* sparsePath) {
    Parser p; CHECK(p.load(netPath));
    TimingAnalyzer ta; CHECK(ta.analyze(p.g));
    SimParser sp; CHECK(sp.load(stimPath, p));

    LevelizedSim lev(p.g);
    lev.run(sp.events, ta.topoOrder(), &sp.inits);
    EventSim evHeap(p.g), evWheel(p.g);
    CHECK(evHeap.run(sp.events, 1000000, QUEUE_HEAP, &sp.inits));
    CHECK(evWheel.run(sp.events, 1000000, QUEUE_TIMING_WHEEL, &sp.inits));
    CHECK(sameLog(evHeap.changes(), evWheel.changes()));
    checkSettledMatch(lev, evHeap);

    // Expected 9-bit results {Cout, Sum}:
    // v0: 0x35 + 0x27 + 1 = 0x05D
    // v1: 0xFF + 0x01 + 0 = 0x100
    // v2: 0xA5 + 0x5A + 1 = 0x100
    // v3: 0x00 + 0x00 + 0 = 0x000
    const int expected[4] = { 0x05D, 0x100, 0x100, 0x000 };
    CHECK(lev.numVectors() == 4);
    CHECK(lev.numOutputs() == 9);
    for (int v = 0; v < 4; ++v) {
        int actual = 0;
        for (int b = 0; b < 9; ++b) {
            char c = lev.outputValue(v, b);
            CHECK(c == '0' || c == '1');
            if (c == '1') actual |= (1 << b);
        }
        CHECK(actual == expected[v]);
    }

    // Sparse low-activity test: EventSim must use significantly fewer evaluations than LevelizedSim
    SimParser spSparse; CHECK(spSparse.load(sparsePath, p));
    LevelizedSim levS(p.g);
    levS.run(spSparse.events, ta.topoOrder(), &spSparse.inits);
    EventSim evS(p.g);
    CHECK(evS.run(spSparse.events, 1000000, QUEUE_TIMING_WHEEL, &spSparse.inits));
    checkSettledMatch(levS, evS);
    CHECK(evS.evaluations() < levS.evaluations());
}

static void testCounters() {
    // 1. 1-bit toggle counter
    {
        Parser p; CHECK(p.load("tests/counter.net"));
        TimingAnalyzer ta; CHECK(ta.analyze(p.g));
        SimParser sp; CHECK(sp.load("tests/counter.stim", p));

        LevelizedSim lev(p.g);
        lev.run(sp.events, ta.topoOrder(), &sp.inits);
        EventSim evHeap(p.g), evWheel(p.g);
        CHECK(evHeap.run(sp.events, 1000000, QUEUE_HEAP, &sp.inits));
        CHECK(evWheel.run(sp.events, 1000000, QUEUE_TIMING_WHEEL, &sp.inits));
        CHECK(sameLog(evHeap.changes(), evWheel.changes()));
        checkSettledMatch(lev, evHeap);

        const char expQ[8] = { '0','1','1','0','0','1','1','0' };
        CHECK(lev.numVectors() == 8);
        for (int v = 0; v < 8; ++v)
            CHECK(lev.outputValue(v, 0) == expQ[v]);

        // Normal clock toggling must NOT be misclassified as glitches
        GlitchDetector gd;
        gd.analyze(p.g, evHeap.changes(), sp.events);
        CHECK(gd.count() == 0);
    }

    // 2. 4-bit synchronous binary up-counter driven by CLOCK clk 20 16
    {
        Parser p; CHECK(p.load("tests/counter4.net"));
        TimingAnalyzer ta; CHECK(ta.analyze(p.g));
        SimParser sp; CHECK(sp.load("tests/counter4.stim", p));
        CHECK(sp.clocks.size() == 1);

        LevelizedSim lev(p.g);
        lev.run(sp.events, ta.topoOrder(), &sp.inits);
        EventSim evHeap(p.g), evWheel(p.g);
        CHECK(evHeap.run(sp.events, 1000000, QUEUE_HEAP, &sp.inits));
        CHECK(evWheel.run(sp.events, 1000000, QUEUE_TIMING_WHEEL, &sp.inits));
        CHECK(sameLog(evHeap.changes(), evWheel.changes()));
        checkSettledMatch(lev, evHeap);

        // 16 cycles -> 33 vectors (0:0, 10:1, 20:0, 30:1, ..., 310:1, 320:0)
        CHECK(lev.numVectors() == 33);
        CHECK(lev.numOutputs() == 4);
        for (int v = 0; v < lev.numVectors(); ++v) {
            int expectedCount = ((v + 1) / 2) % 16; // increments on odd vectors (rising edges)
            int actual = 0;
            for (int b = 0; b < 4; ++b) {
                char c = lev.outputValue(v, b);
                CHECK(c == '0' || c == '1');
                if (c == '1') actual |= (1 << b);
            }
            CHECK(actual == expectedCount);
        }
    }

    // 3. Explicit INIT override (start 1-bit counter at 1 -> toggles 1,0,1,0,...)
    {
        Parser p; CHECK(p.load("tests/counter.net"));
        TimingAnalyzer ta; CHECK(ta.analyze(p.g));
        SimParser sp; CHECK(sp.load("tests/counter.stim", p));
        DynArray<InitVal> inits;
        InitVal iv = { p.findNet("q"), '1' };
        inits.push_back(iv);

        LevelizedSim lev(p.g);
        lev.run(sp.events, ta.topoOrder(), &inits);
        EventSim ev(p.g);
        CHECK(ev.run(sp.events, 1000000, QUEUE_HEAP, &inits));
        checkSettledMatch(lev, ev);
        const char expQ[8] = { '1','0','0','1','1','0','0','1' };
        for (int v = 0; v < 8; ++v)
            CHECK(lev.outputValue(v, 0) == expQ[v]);
    }
}

static void testGlitchAndTribuf() {
    // 1. Static-1 and static-0 hazards in glitch.net
    {
        Parser p; CHECK(p.load("tests/glitch.net"));
        TimingAnalyzer ta; CHECK(ta.analyze(p.g));
        SimParser sp; CHECK(sp.load("tests/glitch.stim", p));
        EventSim ev(p.g);
        CHECK(ev.run(sp.events, 1000000, QUEUE_HEAP, &sp.inits));

        GlitchDetector gd;
        gd.analyze(p.g, ev.changes(), sp.events);
        CHECK(gd.count() == 2);
        if (gd.count() == 2) {
            // Static-1 glitch on y: 1 -> 0 -> 1, t = 22..25 (width 3)
            CHECK(gd.glitches()[0].gate == p.findNet("y"));
            CHECK(gd.glitches()[0].beforeVal == '1');
            CHECK(gd.glitches()[0].pulseVal == '0');
            CHECK(gd.glitches()[0].duration == 3);
            // Static-0 glitch on z: 0 -> 1 -> 0, t = 41..44 (width 3)
            CHECK(gd.glitches()[1].gate == p.findNet("z"));
            CHECK(gd.glitches()[1].beforeVal == '0');
            CHECK(gd.glitches()[1].pulseVal == '1');
            CHECK(gd.glitches()[1].duration == 3);
        }
    }

    // 2. Tri-state buffer (Z) and 3-input variadic AND in tribuf.net
    {
        Parser p; CHECK(p.load("tests/tribuf.net"));
        TimingAnalyzer ta; CHECK(ta.analyze(p.g));
        SimParser sp; CHECK(sp.load("tests/tribuf.stim", p));

        LevelizedSim lev(p.g);
        lev.run(sp.events, ta.topoOrder(), &sp.inits);
        EventSim ev(p.g);
        CHECK(ev.run(sp.events, 1000000, QUEUE_TIMING_WHEEL, &sp.inits));
        checkSettledMatch(lev, ev);

        // Outputs: [0]=bus, [1]=z_obs (NOT bus), [2]=all3 (3-input AND d0 d1 en)
        CHECK(lev.numVectors() == 6);
        // t=0: d0=1, d1=1, en=1 -> bus=1, z_obs=0, all3=1
        CHECK(lev.outputValue(0, 0) == '1' && lev.outputValue(0, 1) == '0' && lev.outputValue(0, 2) == '1');
        // t=20: d0=0 -> bus=0, z_obs=1, all3=0
        CHECK(lev.outputValue(1, 0) == '0' && lev.outputValue(1, 1) == '1' && lev.outputValue(1, 2) == '0');
        // t=40: en=0 -> bus=Z, z_obs=X, all3=0
        CHECK(lev.outputValue(2, 0) == 'Z' && lev.outputValue(2, 1) == 'X' && lev.outputValue(2, 2) == '0');
        // t=60: d0=1 (en still 0) -> bus=Z, z_obs=X, all3=0
        CHECK(lev.outputValue(3, 0) == 'Z' && lev.outputValue(3, 1) == 'X' && lev.outputValue(3, 2) == '0');
        // t=80: en=X -> bus=X, z_obs=X, all3=X
        CHECK(lev.outputValue(4, 0) == 'X' && lev.outputValue(4, 1) == 'X' && lev.outputValue(4, 2) == 'X');
        // t=100: en=1 -> bus=1, z_obs=0, all3=1
        CHECK(lev.outputValue(5, 0) == '1' && lev.outputValue(5, 1) == '0' && lev.outputValue(5, 2) == '1');
    }

    // 3. Partial test vector fault coverage check (< 100%)
    {
        Parser p; CHECK(p.load("tests/full_adder.net"));
        TimingAnalyzer ta; CHECK(ta.analyze(p.g));
        DynArray<StimEvent> oneVec;
        StimEvent e0 = { 0, p.findNet("a"), '0' };
        StimEvent e1 = { 0, p.findNet("b"), '0' };
        StimEvent e2 = { 0, p.findNet("cin"), '0' };
        oneVec.push_back(e0); oneVec.push_back(e1); oneVec.push_back(e2);
        FaultSim fs(p.g);
        fs.run(oneVec, ta.topoOrder());
        CHECK(fs.totalFaults() == 16);
        CHECK(fs.detectedCount() > 0);
        CHECK(fs.detectedCount() < fs.totalFaults());
    }
}

int main() {
    testFullAdder();
    testAdder8("tests/ripple8.net", "tests/ripple8.stim", "tests/ripple8_sparse.stim");
    testAdder8("tests/cla8.net",    "tests/cla8.stim",    "tests/cla8_sparse.stim");
    testCounters();
    testGlitchAndTribuf();
    if (failures) std::printf("%d simulation test(s) FAILED\n", failures);
    else std::printf("all end-to-end simulation tests passed\n");
    return failures ? 1 : 0;
}
