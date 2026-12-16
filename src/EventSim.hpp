#ifndef EVENTSIM_HPP
#define EVENTSIM_HPP

#include "Graph.hpp"
#include "DynArray.hpp"
#include "SimState.hpp"
#include "SimParser.hpp"
#include "EventQueue.h"
#include "TimingWheel.h"
#include "Hashset.h"

// Event-driven gate-level simulation with propagation delays and clocked DFFs.
// Each timestamp step:
//   1. Apply all events due at time t, log real value changes, and mark
//      downstream gates once via GateHashSet (for DFFs, only rising CLK edges).
//   2. Evaluate each marked gate once and schedule its output at t + delay.
// Supports both Binary Min-Heap (EventQueue, O(log k)) and TimingWheel (O(1)).

enum QueueKind {
    QUEUE_HEAP,
    QUEUE_TIMING_WHEEL
};

// Initial capacity hint for the binary-heap EventQueue (heap grows if needed).
int eventQueueCapacity(const Graph& g, int numStim);

// One recorded value change on a net (feeds VCDWriter, GlitchDetector, and GUI).
class ValueChange {
private:
    int time;
    int gate; // gate id == net id
    char val;

public:
    ValueChange(int t = 0, int g = -1, char v = 'X') {
        time = t;
        gate = g;
        val = v;
    }

    int  getTime() const { return time; }
    int  getGate() const { return gate; }
    char getVal()  const { return val; }
};

class EventSim {
private:
    const Graph& g;
    SimState state;             // net values + evaluation counter
    GateHashSet scheduled;      // deduplicates gates affected at current timestamp
    DynArray<int> affected;     // list of gates marked at current timestamp
    DynArray<char> projected;   // latest scheduled value per gate
    DynArray<ValueChange> log;  // chronological log of all net value transitions
    int processed;              // total events popped
    int lastTime;               // timestamp of last value change
    int lastCapacity;           // initial queue capacity hint / wheel size
    int peakSize;               // peak number of pending events in queue

    template <class Q>
    bool runWithQueue(Q& q,
                      const DynArray<StimEvent>& stim,
                      int maxEvents,
                      const DynArray<InitVal>* inits);

public:
    EventSim(const Graph& graph);

    EventSim(const EventSim&) = delete;
    EventSim& operator=(const EventSim&) = delete;

    // Runs simulation with either binary heap (default) or timing wheel.
    // Returns false if maxEvents is exceeded.
    bool run(const DynArray<StimEvent>& stim,
             int maxEvents = 1000000,
             QueueKind kind = QUEUE_HEAP,
             const DynArray<InitVal>* inits = nullptr);

    int evaluations() const { return state.evalCount; }
    int eventsProcessed() const { return processed; }
    int queueCapacity() const { return lastCapacity; }
    int maxQueueSize() const { return peakSize; }
    int endTime() const { return lastTime; }
    const DynArray<ValueChange>& changes() const { return log; }

    // Value of net 'gate' at timestamp 'time' (computed from log).
    char valueAt(int gate, int time) const;

    // Prints every primary-output transition in time order.
    void print() const;
};

#endif
