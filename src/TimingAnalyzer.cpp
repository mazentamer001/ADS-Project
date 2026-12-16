// =============================================================================
// TimingAnalyzer.cpp -- see TimingAnalyzer.hpp
// =============================================================================
#include "TimingAnalyzer.hpp"
#include "GraphAlgos.hpp"
#include <cstdio>

// Uses GraphAlgos::levelize() (Kahn's algorithm, O(V + E)).
bool TimingAnalyzer::buildOrder(const Graph& g) {
    int n = g.numGates();
    order_.clear();
    levels_.clear();
    loop_.clear();

    if (levelize(g, order_, levels_))
        return true;

    // Collect every gate that could not be ordered (on a loop or downstream of one).
    DynArray<char> placed;
    placed.resize(n, 0);
    for (int i = 0; i < order_.size(); i++)
        placed[order_[i]] = 1;
    for (int i = 0; i < n; i++)
        if (!placed[i]) loop_.push_back(i);
    return false;
}

// arrival[g] = delay[g] + max(arrival[driver]); walking in topological order
// guarantees every combinational driver is finished before g is evaluated.
void TimingAnalyzer::runDP(const Graph& g) {
    int n = g.numGates();
    arrival_.clear();  arrival_.resize(n, 0);
    pred_.clear();     pred_.resize(n, INVALID);

    for (int i = 0; i < order_.size(); i++) {
        int u = order_[i];
        const Gate& gt = g.gate(u);
        int best = 0, bestDriver = INVALID;
        for (int k = 0; k < gt.fanin.size(); k++) {
            int e = gt.fanin[k];
            if (!g.isCombinationalEdge(e)) continue;      // DFF starts a new clock-to-Q path
            int d = g.edge(e).from;
            if (bestDriver == INVALID || arrival_[d] > best) {
                best = arrival_[d];
                bestDriver = d;
            }
        }
        arrival_[u] = gt.delay + (bestDriver == INVALID ? 0 : best);
        pred_[u] = bestDriver;
    }

    // Pick the longest path among primary OUTPUT probes and DFF D-pin (pin 0) inputs.
    // Fall back to all gates if the circuit has neither outputs nor DFFs.
    endpoint_ = INVALID;
    endDff_ = INVALID;
    delay_ = 0;

    bool hasEndpoint = false;
    for (int i = 0; i < n; i++) {
        GateType t = g.gate(i).type;
        if (t == GATE_OUTPUT || t == GATE_DFF) { hasEndpoint = true; break; }
    }

    for (int i = 0; i < n; i++) {
        const Gate& gt = g.gate(i);
        if (gt.type == GATE_OUTPUT) {
            if (endpoint_ == INVALID || arrival_[i] > delay_) {
                endpoint_ = i;
                endDff_ = INVALID;
                delay_ = arrival_[i];
            }
        } else if (gt.type == GATE_DFF) {
            // Check arrival time of the driver connected to pin 0 (D).
            for (int k = 0; k < gt.fanin.size(); k++) {
                const Edge& e = g.edge(gt.fanin[k]);
                if (e.pin == 0) {
                    int d = e.from;
                    if (endpoint_ == INVALID || arrival_[d] > delay_) {
                        endpoint_ = d;
                        endDff_ = i;
                        delay_ = arrival_[d];
                    }
                    break;
                }
            }
        } else if (!hasEndpoint) {
            if (endpoint_ == INVALID || arrival_[i] > delay_) {
                endpoint_ = i;
                endDff_ = INVALID;
                delay_ = arrival_[i];
            }
        }
    }
}

bool TimingAnalyzer::analyze(const Graph& g) {
    if (!buildOrder(g)) return false;
    runDP(g);
    return true;
}

bool TimingAnalyzer::analyze(const Graph& g, const DynArray<int>& order) {
    if (order.size() != g.numGates()) return false;
    order_ = order;
    levels_.clear();
    loop_.clear();
    runDP(g);
    return true;
}

void TimingAnalyzer::criticalPath(DynArray<int>& path) const {
    path.clear();
    DynArray<int> rev;
    for (int u = endpoint_; u != INVALID; u = pred_[u]) rev.push_back(u);
    for (int i = rev.size() - 1; i >= 0; i--) path.push_back(rev[i]);
}

void TimingAnalyzer::print(const Graph& g) const {
    if (endpoint_ == INVALID) { printf("Timing: circuit is empty\n"); return; }
    DynArray<int> path;
    criticalPath(path);
    printf("Critical path (delay %d):\n  ", delay_);
    for (int i = 0; i < path.size(); i++) {
        bool last = (i + 1 == path.size() && endDff_ == INVALID);
        printf("%s(%d)%s", g.gate(path[i]).name, arrival_[path[i]], last ? "\n" : " -> ");
    }
    if (endDff_ != INVALID)
        printf("%s.D(%d)\n", g.gate(endDff_).name, delay_);
}
