// =============================================================================
// TimingAnalyzer.hpp -- Static Timing Analysis (longest path in the DAG)
//
// Longest-path DP over a combinational topological order of the circuit graph:
//     arrival[g] = delay[g] + max(arrival[d])  over combinational drivers d of g
// (a source with no combinational drivers — primary INPUT or DFF clock-to-Q —
// has arrival[g] = delay[g]).
//
// Endpoints considered:
//   - Primary OUTPUT nodes (arrival[out])
//   - Data inputs (pin 0 = D) of DFFs (register-to-register paths: arrival[driver(D)])
// If a circuit has neither outputs nor DFFs, all gates are considered.
// =============================================================================
#ifndef TIMINGANALYZER_HPP
#define TIMINGANALYZER_HPP

#include "Graph.hpp"
#include "DynArray.hpp"

class TimingAnalyzer {
public:
    TimingAnalyzer() : endpoint_(INVALID), endDff_(INVALID), delay_(0) {}

    // Builds topological order via GraphAlgos::levelize() and runs DP.
    // Returns false if a combinational loop is found (loopGates() lists blocked gates).
    bool analyze(const Graph& g);

    // Uses an externally supplied topological order (must hold every gate once).
    bool analyze(const Graph& g, const DynArray<int>& order);

    int criticalDelay() const { return delay_; }
    int criticalEndpoint() const { return endpoint_; }       // last gate on path (or INVALID)
    int criticalEndDff() const { return endDff_; }           // DFF whose D pin ends path, or INVALID
    int arrival(int id) const { return arrival_[id]; }
    const DynArray<int>& topoOrder() const { return order_; }
    const DynArray<int>& levels() const { return levels_; }
    const DynArray<int>& loopGates() const { return loop_; }

    // Critical path from startpoint to endpoint (gate ids, in signal order).
    void criticalPath(DynArray<int>& path) const;

    // Prints the critical path and its delay.
    void print(const Graph& g) const;

private:
    DynArray<int> order_;     // topological order
    DynArray<int> levels_;    // logic level per gate (from levelize)
    DynArray<int> arrival_;   // arrival time per gate
    DynArray<int> pred_;      // predecessor driver on longest path, or INVALID
    DynArray<int> loop_;      // gates not placed when a combinational loop blocks Kahn
    int endpoint_;
    int endDff_;              // INVALID unless critical path terminates at a DFF's D pin
    int delay_;

    bool buildOrder(const Graph& g);
    void runDP(const Graph& g);
};

#endif
