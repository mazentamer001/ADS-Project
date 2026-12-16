// Data-structure regression tests (Milestone 1 + Milestone 3 TimingWheel).
#include "DynArray.hpp"
#include "EventQueue.h"
#include "TimingWheel.h"
#include "hashmap_final.hpp"
#include "Hashset.h"
#include "Graph.hpp"
#include "Queue.h"
#include "Stack.h"
#include <cstdio>

static int failures = 0;
#define CHECK(expr) do { if (!(expr)) { std::printf("FAIL line %d: %s\n", __LINE__, #expr); ++failures; } } while (0)

static void testEventQueueFifoTieBreak() {
    EventQueue q(16);
    q.push(10, 1, '0');
    q.push(5, 2, '1');
    q.push(10, 3, 'X');
    q.push(10, 4, 'Z');
    CHECK(q.size() == 4);
    CHECK(q.pop().getNetId() == 2); // earliest timestamp first
    CHECK(q.pop().getNetId() == 1); // FIFO for equal timestamps
    CHECK(q.pop().getNetId() == 3);
    CHECK(q.pop().getNetId() == 4);
    CHECK(q.isEmpty());
}

static void testEventQueueAutoGrow() {
    EventQueue q(4);
    for (int i = 0; i < 200; ++i) {
        int t = (i * 37) % 25;
        CHECK(q.push(t, i, (i & 1) ? '1' : '0'));
    }
    CHECK(q.size() == 200);
    CHECK(q.capacity() >= 200);
    int prevT = -1;
    int prevSeq = -1;
    while (!q.isEmpty()) {
        Event e = q.pop();
        CHECK(e.getTime() >= prevT);
        if (e.getTime() == prevT)
            CHECK(e.getSeq() > prevSeq);
        prevT = e.getTime();
        prevSeq = e.getSeq();
    }
}

static void testTimingWheelEquivalence() {
    TimingWheel tw(32); // deliberately small wheel to stress wrap-around and overflow
    EventQueue eq(32);

    // 1. Basic FIFO tie-breaking and out-of-order timestamps
    const int times[] = { 10, 5, 10, 10, 0, 500, 35, 500, 31, 32, 1000, 12, 32, 750 };
    const int n = (int)(sizeof(times) / sizeof(times[0]));
    for (int i = 0; i < n; ++i) {
        char v = (i % 2 == 0) ? '0' : '1';
        CHECK(tw.push(times[i], i, v));
        CHECK(eq.push(times[i], i, v));
    }
    CHECK(tw.size() == eq.size());
    while (!eq.isEmpty()) {
        CHECK(!tw.isEmpty());
        CHECK(tw.nextTime() == eq.nextTime());
        Event a = tw.pop();
        Event b = eq.pop();
        CHECK(a.getTime() == b.getTime());
        CHECK(a.getNetId() == b.getNetId());
        CHECK(a.getVal() == b.getVal());
    }
    CHECK(tw.isEmpty());

    // 2. Interleaved causal push/pop stress (mirrors discrete-event simulation)
    unsigned int rng = 123456789u;
    int curT = 0;
    for (int step = 0; step < 300; ++step) {
        rng = rng * 1664525u + 1013904223u;
        int delay = (int)(rng % 90u); // spans both near wheel (<32) and overflow (>=32)
        int t = curT + delay;
        char v = ((rng >> 8) & 1u) ? '1' : '0';
        tw.push(t, step, v);
        eq.push(t, step, v);

        if ((step % 3) == 2 && !eq.isEmpty()) {
            Event a = tw.pop();
            Event b = eq.pop();
            CHECK(a.getTime() == b.getTime());
            CHECK(a.getNetId() == b.getNetId());
            CHECK(a.getVal() == b.getVal());
            curT = b.getTime();
        }
    }
    while (!eq.isEmpty()) {
        Event a = tw.pop();
        Event b = eq.pop();
        CHECK(a.getTime() == b.getTime());
        CHECK(a.getNetId() == b.getNetId());
        CHECK(a.getVal() == b.getVal());
    }
    CHECK(tw.isEmpty());

    // 3. Clear & reuse
    tw.push(50, 7, '1');
    tw.push(500, 8, '0');
    tw.clear();
    CHECK(tw.isEmpty());
    CHECK(tw.size() == 0);
    tw.push(3, 9, '1');
    CHECK(tw.nextTime() == 3);
    CHECK(tw.pop().getNetId() == 9);
}

static void testHashMapRehash() {
    HashMap<int> map(8);
    const int count = 100;
    char key[32];
    for (int i = 0; i < count; ++i) {
        std::snprintf(key, sizeof key, "net_%d", i);
        CHECK(map.put(key, i));
    }
    CHECK(map.bucketCount() > 8);
    CHECK(map.size() == count);
    for (int i = 0; i < count; ++i) {
        std::snprintf(key, sizeof key, "net_%d", i);
        int* value = map.get(key);
        CHECK(value != nullptr);
        if (value) CHECK(*value == i);
    }
    CHECK(!map.put("net_5", 500)); // existing key is updated, not inserted
    CHECK(*map.get("net_5") == 500);
}

static void testHashSetInsertRemoveClear() {
    GateHashSet set(8);
    CHECK(set.insert(10));
    CHECK(!set.insert(10));
    CHECK(set.insert(20));
    CHECK(set.contains(10));
    CHECK(set.contains(20));
    CHECK(set.size() == 2);
    CHECK(set.remove(10));
    CHECK(!set.contains(10));
    CHECK(!set.remove(10));
    CHECK(set.contains(20));
    set.clear();
    CHECK(set.empty());
    CHECK(set.size() == 0);
    CHECK(!set.contains(20));
    CHECK(set.insert(30)); // usable after clear
    CHECK(set.contains(30));
}

static void testQueueStackDynArray() {
    // Queue wrap-around + resize
    Queue q;
    for (int i = 0; i < 4; ++i) CHECK(q.enqueue(i));
    int v = -1;
    CHECK(q.front(v) && v == 0); CHECK(q.dequeue());
    CHECK(q.front(v) && v == 1); CHECK(q.dequeue());
    for (int i = 4; i < 30; ++i) CHECK(q.enqueue(i));
    CHECK(q.size() == 28);
    for (int i = 2; i < 30; ++i) {
        CHECK(q.front(v) && v == i);
        CHECK(q.dequeue());
    }
    CHECK(q.isEmpty());

    // Stack push/pop/resize
    Stack st;
    for (int i = 0; i < 30; ++i) CHECK(st.push(i * 10));
    CHECK(st.size() == 30);
    for (int i = 29; i >= 0; --i) {
        CHECK(st.top(v) && v == i * 10);
        CHECK(st.pop());
    }
    CHECK(st.isEmpty());

    // DynArray deep copy independence
    DynArray<int> a;
    for (int i = 0; i < 10; ++i) a.push_back(i);
    DynArray<int> b(a);
    b[0] = 999;
    CHECK(a[0] == 0);
    CHECK(b[0] == 999);
}

static void testGraphRejectsAlreadyDrivenPin() {
    Graph g;
    int a = g.addGate("a", GATE_INPUT, 0);
    int b = g.addGate("b", GATE_INPUT, 0);
    int c = g.addGate("c", GATE_INPUT, 0);
    int n = g.addGate("n", GATE_AND, 1);
    CHECK(g.addEdge(a, n, 0) != INVALID);
    CHECK(g.addEdge(b, n, 0) == INVALID); // pin 0 already has a driver
    CHECK(g.addEdge(b, n, 1) != INVALID);
    CHECK(g.addEdge(c, n, 2) != INVALID); // variadic AND accepts pin 2
    CHECK(g.inDegree(n) == 3);

    int tb = g.addGate("tb", GATE_TRIBUF, 1);
    CHECK(g.addEdge(a, tb, 0) != INVALID);
    CHECK(g.addEdge(b, tb, 1) != INVALID);
    CHECK(g.addEdge(c, tb, 2) == INVALID); // TRIBUF only has 2 pins (DATA, EN)
}

int main() {
    testEventQueueFifoTieBreak();
    testEventQueueAutoGrow();
    testTimingWheelEquivalence();
    testHashMapRehash();
    testHashSetInsertRemoveClear();
    testQueueStackDynArray();
    testGraphRejectsAlreadyDrivenPin();
    if (failures) std::printf("%d data-structure test(s) FAILED\n", failures);
    else std::printf("all data-structure tests passed\n");
    return failures ? 1 : 0;
}
