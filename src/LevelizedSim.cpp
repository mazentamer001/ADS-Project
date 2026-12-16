#include "LevelizedSim.hpp"
#include <cstdio>

// Prints a net name without the "$out" suffix added by Parser to output probes.
static void printNetName(const char* name) {
    for (int i = 0; name[i] != '\0' && name[i] != '$'; i++)
        putchar(name[i]);
}

LevelizedSim::LevelizedSim(const Graph& graph) : g(graph), state(graph) {
    for (int i = 0; i < g.numGates(); i++) {
        GateType t = g.gate(i).type;
        if (t == GATE_OUTPUT) outs.push_back(i);
        else if (t == GATE_DFF) dffs.push_back(i);
    }
}

void LevelizedSim::run(const DynArray<StimEvent>& stim,
                       const DynArray<int>& order,
                       const DynArray<InitVal>* inits) {
    state.reset(true);
    if (inits != nullptr) {
        for (int i = 0; i < inits->size(); i++) {
            int gid = (*inits)[i].gate;
            if (gid >= 0 && gid < g.numGates() && gid != state.faultGate)
                state.value[gid] = (*inits)[i].val;
        }
    }
    vecTime.clear();
    results.clear();

    const bool hasSeq = !dffs.empty();
    DynArray<char> prevClk;
    DynArray<char> nextQ;
    DynArray<char> triggered;
    if (hasSeq) {
        prevClk.resize(dffs.size(), 'X');
        nextQ.resize(dffs.size(), '0');
        triggered.resize(dffs.size(), 0);
    }

    // Check if any DFF clock pin is driven by a combinational gate (gated clock).
    bool hasGatedClock = false;
    for (int d = 0; d < dffs.size(); d++) {
        const Gate& gt = g.gate(dffs[d]);
        for (int k = 0; k < gt.fanin.size(); k++) {
            const Edge& e = g.edge(gt.fanin[k]);
            if (e.pin == 1) {
                GateType srcType = g.gate(e.from).type;
                if (srcType != GATE_INPUT && srcType != GATE_DFF)
                    hasGatedClock = true;
            }
        }
    }

    int i = 0; // index into stim
    while (i < stim.size()) {
        int t = stim[i].time;

        // 1. Apply every primary-input change at timestamp t.
        while (i < stim.size() && stim[i].time == t) {
            int gid = stim[i].gate;
            state.value[gid] = (gid == state.faultGate) ? state.faultVal : stim[i].val;
            i++;
        }

        // 2. Sequential update: sample all DFFs with a rising clock edge (0 -> 1).
        if (hasSeq) {
            // If a gated clock exists, evaluate combinational cones first so CLK reflects new inputs.
            if (hasGatedClock) {
                for (int k = 0; k < order.size(); k++) {
                    int id = order[k];
                    GateType type = g.gate(id).type;
                    if (type == GATE_INPUT || type == GATE_DFF) continue;
                    state.value[id] = state.evaluate(id);
                }
            }

            // Sample D for every triggered DFF before updating any Q (non-blocking semantics).
            bool anyTriggered = false;
            for (int d = 0; d < dffs.size(); d++) {
                int id = dffs[d];
                char curClk = state.inputValue(id, 1);
                if (prevClk[d] == '0' && curClk == '1') {
                    nextQ[d] = state.evaluateDFF(id);
                    triggered[d] = 1;
                    anyTriggered = true;
                } else {
                    triggered[d] = 0;
                }
            }
            if (anyTriggered) {
                for (int d = 0; d < dffs.size(); d++) {
                    if (triggered[d])
                        state.value[dffs[d]] = nextQ[d];
                }
            }
        }

        // 3. Evaluate every combinational/tri-state/output gate once in topological order.
        for (int k = 0; k < order.size(); k++) {
            int id = order[k];
            GateType type = g.gate(id).type;
            if (type == GATE_INPUT || type == GATE_DFF)
                continue;
            state.value[id] = state.evaluate(id);
        }

        // Remember clock states after this vector settles for edge detection on the next vector.
        if (hasSeq) {
            for (int d = 0; d < dffs.size(); d++)
                prevClk[d] = state.inputValue(dffs[d], 1);
        }

        // 4. Record primary output values for this vector.
        vecTime.push_back(t);
        for (int k = 0; k < outs.size(); k++)
            results.push_back(state.value[outs[k]]);
    }
}

void LevelizedSim::print() const {
    printf("Levelized simulation (%d vectors):\n  time", numVectors());
    for (int k = 0; k < outs.size(); k++) {
        printf("\t");
        printNetName(g.gate(outs[k]).name);
    }
    printf("\n");
    for (int v = 0; v < numVectors(); v++) {
        printf("  %d", vecTime[v]);
        for (int k = 0; k < outs.size(); k++)
            printf("\t%c", outputValue(v, k));
        printf("\n");
    }
}

// Complexity:
//   O(V + E) per input vector -> O(vectors * (V + E)) total.
//   Space: O(V + vectors * outputs).
