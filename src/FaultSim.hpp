// =============================================================================
// FaultSim.hpp -- Milestone 3 Challenge: Single Stuck-At Fault Simulation
//
// Evaluates which single stuck-at-0 (SA0) and stuck-at-1 (SA1) faults across
// all circuit nets are detected by a given stimulus test vector set.
//
// Algorithm:
//   1. Run one fault-free (golden) LevelizedSim pass over the stimulus vectors.
//   2. For every non-probe net (INPUT, combinational gate, TRIBUF, DFF) and each
//      fault polarity ('0' = SA0, '1' = SA1):
//      - Inject the fault via LevelizedSim::setFault(gate, polarity).
//      - Re-run LevelizedSim and compare settled primary outputs against golden.
//      - Mark the fault DETECTED on the first vector/output where a known
//        discrepancy (0 vs 1) appears.
//   3. Report detected/undetected faults and overall fault coverage percentage.
// =============================================================================
#ifndef FAULTSIM_HPP
#define FAULTSIM_HPP

#include "Graph.hpp"
#include "DynArray.hpp"
#include "SimParser.hpp"

struct FaultResult {
    int  gate;          // faulty net/gate id
    char stuckVal;      // '0' (SA0) or '1' (SA1)
    bool detected;      // true if at least one vector propagated fault to an output
    int  detectVector;  // vector index that first detected the fault, or -1
    int  detectTime;    // timestamp of detecting vector, or -1
    int  detectOutput;  // GATE_OUTPUT id where mismatch was first observed, or INVALID
};

class FaultSim {
public:
    explicit FaultSim(const Graph& graph);

    FaultSim(const FaultSim&) = delete;
    FaultSim& operator=(const FaultSim&) = delete;

    // Runs golden + all SA0/SA1 fault simulations over stim.
    void run(const DynArray<StimEvent>& stim,
             const DynArray<int>& topoOrder,
             const DynArray<InitVal>* inits = nullptr);

    int totalFaults() const { return results_.size(); }
    int detectedCount() const { return detected_; }
    int undetectedCount() const { return results_.size() - detected_; }
    double coveragePercent() const {
        return results_.empty() ? 0.0 : (100.0 * detected_) / results_.size();
    }
    const DynArray<FaultResult>& results() const { return results_; }

    // Prints fault coverage summary and per-fault detection table.
    void print() const;

private:
    const Graph& g_;
    DynArray<FaultResult> results_;
    int detected_;
};

#endif
