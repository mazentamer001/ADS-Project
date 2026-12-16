#ifndef LEVELIZEDSIM_HPP
#define LEVELIZEDSIM_HPP

#include "Graph.hpp"
#include "DynArray.hpp"
#include "SimState.hpp"
#include "SimParser.hpp"

// Levelized (compiled-order) simulation:
// For each stimulus timestamp (input vector), detects rising edges on DFF clocks,
// updates triggered DFFs, then evaluates every combinational gate once in
// topological order (ignoring propagation delays -> settled outputs only).
class LevelizedSim {
private:
    const Graph& g;
    SimState state;        // net values, evaluation counter, optional stuck-at fault
    DynArray<int> outs;    // ids of GATE_OUTPUT probes in graph order
    DynArray<int> dffs;    // ids of GATE_DFF nodes in graph order
    DynArray<int> vecTime; // vecTime[v] = timestamp of vector v
    DynArray<char> results;// flat outputs table: results[v * outs.size() + k]

public:
    LevelizedSim(const Graph& graph);

    LevelizedSim(const LevelizedSim&) = delete;
    LevelizedSim& operator=(const LevelizedSim&) = delete;

    // Optional stuck-at fault control (used by FaultSim).
    void setFault(int gateId, char stuckVal) { state.setFault(gateId, stuckVal); }
    void clearFault() { state.clearFault(); }

    // Runs every vector in stim; order must be a valid topological order of g.
    void run(const DynArray<StimEvent>& stim,
             const DynArray<int>& order,
             const DynArray<InitVal>* inits = nullptr);

    int evaluations() const { return state.evalCount; }
    int numVectors() const { return vecTime.size(); }
    int numOutputs() const { return outs.size(); }
    int vectorTime(int v) const { return vecTime[v]; }
    int outputGate(int k) const { return outs[k]; }

    // Value of output k after vector v.
    char outputValue(int v, int k) const { return results[v * outs.size() + k]; }

    // Prints one row per vector with timestamp and every primary output.
    void print() const;
};

#endif
