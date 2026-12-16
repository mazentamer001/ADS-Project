#include "EventSim.hpp"
#include <cstdio>

// Prints a net name without the "$out" suffix added by Parser to output probes.
static void printNetName(const char* name) {
    for (int i = 0; name[i] != '\0' && name[i] != '$'; i++)
        putchar(name[i]);
}

int eventQueueCapacity(const Graph& g, int numStim) {
    int cap = numStim + 16;
    for (int i = 0; i < g.numGates(); i++)
        cap += g.gate(i).delay + 1;
    return cap;
}

EventSim::EventSim(const Graph& graph)
    : g(graph), state(graph), processed(0), lastTime(0), lastCapacity(0), peakSize(0) {
    projected.resize(g.numGates(), 'X');
}

template <class Q>
bool EventSim::runWithQueue(Q& q,
                            const DynArray<StimEvent>& stim,
                            int maxEvents,
                            const DynArray<InitVal>* inits) {
    // Start clean with every net 'X' so DFF power-on initialization generates
    // proper t=0 transitions and settles downstream combinational gates.
    state.reset(false);
    scheduled.clear();
    affected.clear();
    log.clear();
    for (int i = 0; i < projected.size(); i++)
        projected[i] = 'X';
    processed = 0;
    lastTime = 0;
    peakSize = 0;

    // Determine initial states for DFFs (default power-on reset '0', overridden by INIT).
    DynArray<char> dffInit;
    dffInit.resize(g.numGates(), 0);
    for (int i = 0; i < g.numGates(); i++) {
        if (g.gate(i).type == GATE_DFF)
            dffInit[i] = '0';
    }
    if (inits != nullptr) {
        for (int i = 0; i < inits->size(); i++) {
            int gid = (*inits)[i].gate;
            if (gid >= 0 && gid < g.numGates() && g.gate(gid).type == GATE_DFF)
                dffInit[gid] = (*inits)[i].val;
        }
    }
    for (int i = 0; i < g.numGates(); i++) {
        if (dffInit[i] == '0' || dffInit[i] == '1') {
            q.push(0, i, dffInit[i]);
            projected[i] = dffInit[i];
        }
    }

    // Enqueue every stimulus event; FIFO preserves file order for equal timestamps.
    for (int i = 0; i < stim.size(); i++)
        q.push(stim[i].time, stim[i].gate, stim[i].val);
    peakSize = q.size();

    while (!q.isEmpty()) {
        int t = q.nextTime();

        // Step 1: apply every event due at timestamp t.
        while (!q.isEmpty() && q.nextTime() == t) {
            Event e = q.pop();
            processed++;
            if (processed > maxEvents) {
                printf("warning: event limit (%d) reached at time %d, simulation stopped\n", maxEvents, t);
                return false;
            }

            int net = e.getNetId();
            char oldVal = state.value[net];
            char newVal = e.getVal();
            if (oldVal == newVal)
                continue; // no actual transition -> nothing downstream changes

            state.value[net] = newVal;
            log.push_back(ValueChange(t, net, newVal));
            lastTime = t;

            // Mark every gate fed by this net (deduplicated via GateHashSet).
            // For DFFs, only a rising edge (0 -> 1) on pin 1 (CLK) triggers sampling.
            const Gate& driver = g.gate(net);
            for (int k = 0; k < driver.fanout.size(); k++) {
                const Edge& edge = g.edge(driver.fanout[k]);
                int to = edge.to;
                if (g.gate(to).type == GATE_DFF) {
                    if (edge.pin == 1 && oldVal == '0' && newVal == '1') {
                        if (scheduled.insert(to))
                            affected.push_back(to);
                    }
                } else {
                    if (scheduled.insert(to))
                        affected.push_back(to);
                }
            }
        }

        // Step 2: evaluate each marked gate once and schedule its output at t + delay.
        for (int j = 0; j < affected.size(); j++) {
            int id = affected[j];
            char newVal = (g.gate(id).type == GATE_DFF)
                              ? state.evaluateDFF(id)
                              : state.evaluate(id);

            // Schedule only if different from the gate's latest projected value.
            if (newVal != projected[id]) {
                if (!q.push(t + g.gate(id).delay, id, newVal))
                    return false;
                projected[id] = newVal;
            }
        }
        if (q.size() > peakSize)
            peakSize = q.size();

        affected.clear();
        scheduled.clear();
    }
    return true;
}

bool EventSim::run(const DynArray<StimEvent>& stim,
                   int maxEvents,
                   QueueKind kind,
                   const DynArray<InitVal>* inits) {
    if (kind == QUEUE_TIMING_WHEEL) {
        int maxDelay = 0;
        for (int i = 0; i < g.numGates(); i++) {
            if (g.gate(i).delay > maxDelay)
                maxDelay = g.gate(i).delay;
        }
        int wheelHint = maxDelay * 4;
        if (wheelHint < 256) wheelHint = 256;
        TimingWheel wheel(wheelHint);
        lastCapacity = wheel.capacity();
        return runWithQueue(wheel, stim, maxEvents, inits);
    }

    lastCapacity = eventQueueCapacity(g, stim.size());
    EventQueue heap(lastCapacity);
    return runWithQueue(heap, stim, maxEvents, inits);
}

char EventSim::valueAt(int gate, int time) const {
    char v = 'X'; // every net starts unknown
    for (int i = 0; i < log.size() && log[i].getTime() <= time; i++) {
        if (log[i].getGate() == gate)
            v = log[i].getVal();
    }
    return v;
}

void EventSim::print() const {
    printf("Event-driven simulation (%d events, last change at %d):\n", processed, lastTime);
    printf("  time\toutput\tvalue\n");
    for (int i = 0; i < log.size(); i++) {
        int gate = log[i].getGate();
        if (g.gate(gate).type != GATE_OUTPUT)
            continue;
        printf("  %d\t", log[i].getTime());
        printNetName(g.gate(gate).name);
        printf("\t%c\n", log[i].getVal());
    }
}
