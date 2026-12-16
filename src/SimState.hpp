#ifndef SIMSTATE_HPP
#define SIMSTATE_HPP

#include "Graph.hpp"
#include "DynArray.hpp"
#include "Logic.hpp"

// Shared simulation state used by both LevelizedSim and EventSim:
// holds current net values, gate evaluation counter, and optional stuck-at fault.
// Convention: net == gate id (every gate drives exactly one net).
class SimState {
private:
    const Graph& g; // circuit graph (read-only)

public:
    DynArray<char> value; // value[id] = current 4-valued logic state on net id
    int  evalCount;       // total gate evaluations since last reset
    int  faultGate;       // INVALID (-1) when fault-free; otherwise net forced stuck
    char faultVal;        // '0' or '1' when faultGate != INVALID

    SimState(const Graph& graph)
        : g(graph), evalCount(0), faultGate(INVALID), faultVal('0') {
        value.resize(g.numGates(), 'X');
    }

    // Holds a reference to Graph, so copying is disabled.
    SimState(const SimState&) = delete;
    SimState& operator=(const SimState&) = delete;

    // Configure or clear a stuck-at fault (SA0 / SA1) on a net.
    void setFault(int gateId, char stuckVal) {
        faultGate = gateId;
        faultVal = stuckVal;
    }

    void clearFault() {
        faultGate = INVALID;
        faultVal = '0';
    }

    // Reset all nets to 'X' (and DFF outputs to power-on reset '0' if initDffZero is true).
    void reset(bool initDffZero = true) {
        for (int i = 0; i < value.size(); i++) {
            if (initDffZero && g.gate(i).type == GATE_DFF)
                value[i] = '0';
            else
                value[i] = 'X';
        }
        evalCount = 0;
        if (faultGate != INVALID && faultGate >= 0 && faultGate < value.size())
            value[faultGate] = faultVal;
    }

    // Value arriving at input pin 'pin' of gate 'id', or 'X' if unconnected.
    char inputValue(int id, int pin) const {
        const Gate& gate = g.gate(id);
        for (int k = 0; k < gate.fanin.size(); k++) {
            const Edge& e = g.edge(gate.fanin[k]);
            if (e.pin == pin)
                return value[e.from];
        }
        return 'X';
    }

    // Evaluate a combinational/tri-state/output gate from its current inputs.
    // Counts the evaluation and returns the new value without storing it.
    char evaluate(int id) {
        evalCount++;
        if (id == faultGate)
            return faultVal;

        const Gate& gate = g.gate(id);
        int nIn = gate.fanin.size();
        if (nIn <= 2)
            return evalGate(gate.type, inputValue(id, 0), inputValue(id, 1));

        // Multi-input variadic gate (> 2 inputs): collect inputs by pin index.
        char stackBuf[128];
        if (nIn <= 128) {
            for (int i = 0; i < nIn; i++) stackBuf[i] = 'X';
            for (int k = 0; k < nIn; k++) {
                const Edge& e = g.edge(gate.fanin[k]);
                if (e.pin >= 0 && e.pin < nIn) stackBuf[e.pin] = value[e.from];
            }
            return evalGateMulti(gate.type, stackBuf, nIn);
        }

        DynArray<char> heapBuf;
        heapBuf.resize(nIn, 'X');
        for (int k = 0; k < nIn; k++) {
            const Edge& e = g.edge(gate.fanin[k]);
            if (e.pin >= 0 && e.pin < nIn) heapBuf[e.pin] = value[e.from];
        }
        return evalGateMulti(gate.type, &heapBuf[0], nIn);
    }

    // Evaluate a D flip-flop on a rising clock edge: samples D (pin 0).
    // Counts the evaluation and converts high-impedance 'Z' on D to 'X'.
    char evaluateDFF(int id) {
        evalCount++;
        if (id == faultGate)
            return faultVal;
        char d = inputValue(id, 0);
        return isKnown(d) ? d : 'X';
    }
};

#endif
