// Circuit-file regression tests: combinational adders, sequential counters,
// hazard/tri-state circuits, and deliberate combinational-loop rejection.
#include "Parser.hpp"
#include "TimingAnalyzer.hpp"
#include "GraphAlgos.hpp"
#include <cstdio>

static int failures = 0;
#define CHECK(expr) do { if (!(expr)) { std::printf("FAIL line %d: %s\n", __LINE__, #expr); ++failures; } } while (0)

static int testAcyclic(const char* filename) {
    Parser p;
    CHECK(p.load(filename));
    TimingAnalyzer ta;
    CHECK(ta.analyze(p.g));
    CHECK(ta.topoOrder().size() == p.g.numGates());
    CHECK(ta.criticalDelay() >= 0);
    return ta.criticalDelay();
}

static void testLoopRejected() {
    Parser p;
    CHECK(p.load("tests/loop_error.net"));
    TimingAnalyzer ta;
    CHECK(!ta.analyze(p.g));
    CHECK(!ta.loopGates().empty());
    DynArray<int> cyc;
    CHECK(findLoop(p.g, cyc));
    CHECK(cyc.size() == 2);
}

int main() {
    CHECK(testAcyclic("tests/full_adder.net") == 4);
    int rcaDelay = testAcyclic("tests/ripple8.net");
    int claDelay = testAcyclic("tests/cla8.net");
    CHECK(rcaDelay == 17);
    CHECK(claDelay == 10);
    CHECK(claDelay < rcaDelay);
    CHECK(testAcyclic("tests/counter.net") == 2);
    CHECK(testAcyclic("tests/counter4.net") == 4);
    CHECK(testAcyclic("tests/glitch.net") == 5);
    CHECK(testAcyclic("tests/tribuf.net") == 2);
    testLoopRejected();
    if (failures) std::printf("%d circuit test(s) FAILED\n", failures);
    else std::printf("all circuit tests passed\n");
    return failures ? 1 : 0;
}
