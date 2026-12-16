// tests/test_analysis.cpp -- tests for GraphAlgos, TimingAnalyzer, and VCDWriter
#include "Parser.hpp"
#include "GraphAlgos.hpp"
#include "TimingAnalyzer.hpp"
#include "VCDWriter.hpp"
#include <cstdio>
#include <cstring>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static void testFullAdder(const char* dir) {
    char file[256];
    snprintf(file, sizeof file, "%s/full_adder.net", dir);
    Parser p;
    CHECK(p.load(file));
    TimingAnalyzer ta;
    CHECK(ta.analyze(p.g));
    // a/b -> x1 (2) -> sum (2) -> sum$out (0) = 4
    CHECK(ta.criticalDelay() == 4);
    CHECK(ta.criticalEndDff() == INVALID);
    DynArray<int> path;
    ta.criticalPath(path);
    CHECK(path.size() >= 3);
    CHECK(p.g.gate(path[0]).type == GATE_INPUT);
    CHECK(p.g.gate(path.back()).type == GATE_OUTPUT);
    CHECK(ta.topoOrder().size() == p.g.numGates());

    // Direct GraphAlgos::levelize() check
    DynArray<int> order, levels;
    CHECK(levelize(p.g, order, levels));
    CHECK(order.size() == p.g.numGates());
    CHECK(levels.size() == p.g.numGates());
    CHECK(levels[p.findNet("a")] == 0);
    CHECK(levels[p.findNet("x1")] == 1);
    CHECK(levels[p.findNet("sum")] == 2);

    // Acyclic circuit must not report a loop
    DynArray<int> cyc;
    CHECK(!findLoop(p.g, cyc));
    CHECK(cyc.empty());
}

static void testSequentialTiming(const char* dir) {
    char file[256];
    snprintf(file, sizeof file, "%s/counter.net", dir);
    Parser p1;
    CHECK(p1.load(file));
    TimingAnalyzer ta1;
    CHECK(ta1.analyze(p1.g));
    // Register-to-register path: q(1) -> nq(2) -> q.D(2)
    CHECK(ta1.criticalDelay() == 2);
    CHECK(ta1.criticalEndDff() == p1.findNet("q"));

    snprintf(file, sizeof file, "%s/counter4.net", dir);
    Parser p4;
    CHECK(p4.load(file));
    TimingAnalyzer ta4;
    CHECK(ta4.analyze(p4.g));
    // Register-to-register path: q0(1) -> c1(2) -> c2(3) -> d3(4) -> q3.D(4)
    CHECK(ta4.criticalDelay() == 4);
    CHECK(ta4.criticalEndDff() == p4.findNet("q3"));
}

static void testChain() {          // in -> NOT(3) -> NOT(5) -> out : delay 8
    Graph g;
    int in = g.addGate("in", GATE_INPUT, 0);
    int n1 = g.addGate("n1", GATE_NOT, 3);
    int n2 = g.addGate("n2", GATE_NOT, 5);
    int o  = g.addGate("o$out", GATE_OUTPUT, 0);
    g.addEdge(in, n1, 0); g.addEdge(n1, n2, 0); g.addEdge(n2, o, 0);
    TimingAnalyzer ta;
    CHECK(ta.analyze(g));
    CHECK(ta.criticalDelay() == 8);
    CHECK(ta.criticalEndpoint() == o);
}

static void testLoop() {           // two NANDs cross-coupled -> loop
    Graph g;
    int a = g.addGate("a", GATE_INPUT, 0);
    int b = g.addGate("b", GATE_INPUT, 0);
    int n1 = g.addGate("n1", GATE_NAND, 1);
    int n2 = g.addGate("n2", GATE_NAND, 1);
    g.addEdge(a, n1, 0); g.addEdge(n2, n1, 1);
    g.addEdge(b, n2, 0); g.addEdge(n1, n2, 1);
    TimingAnalyzer ta;
    CHECK(!ta.analyze(g));
    CHECK(ta.loopGates().size() == 2);

    // GraphAlgos::findLoop() must identify the exact 2-gate cycle {n1, n2}
    DynArray<int> cyc;
    CHECK(findLoop(g, cyc));
    CHECK(cyc.size() == 2);
}

static void testVcd() {
    Graph g;
    int a = g.addGate("a", GATE_INPUT, 0);
    int o = g.addGate("a$out", GATE_OUTPUT, 0);
    g.addEdge(a, o, 0);
    VCDWriter w;
    CHECK(w.open("test_analysis.vcd", g));
    w.change(0, a, '0');
    w.change(5, a, '0');    // no change -> ignored
    w.change(10, a, '1');
    w.change(10, o, '1');   // probe is not traced -> ignored
    w.close(20);
    FILE* f = fopen("test_analysis.vcd", "r");
    CHECK(f != nullptr);
    char buf[4096] = {0};
    size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
    buf[n] = 0;
    if (f) fclose(f);
    CHECK(strstr(buf, "$var wire 1 ! a $end"));
    CHECK(!strstr(buf, "a$out"));
    CHECK(strstr(buf, "#10\n1!"));
    CHECK(!strstr(buf, "#5"));
    CHECK(strstr(buf, "#20"));
}

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : "tests";
    testFullAdder(dir);
    testSequentialTiming(dir);
    testChain();
    testLoop();
    testVcd();
    printf(failures ? "%d test(s) FAILED\n" : "all analysis tests passed\n", failures);
    return failures ? 1 : 0;
}
