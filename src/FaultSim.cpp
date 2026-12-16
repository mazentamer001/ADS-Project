// =============================================================================
// FaultSim.cpp -- see FaultSim.hpp
// =============================================================================
#include "FaultSim.hpp"
#include "LevelizedSim.hpp"
#include "Logic.hpp"
#include <cstdio>

static void printCleanName(const char* name) {
    for (int i = 0; name[i] != '\0' && name[i] != '$'; i++)
        putchar(name[i]);
}

FaultSim::FaultSim(const Graph& graph) : g_(graph), detected_(0) {}

void FaultSim::run(const DynArray<StimEvent>& stim,
                   const DynArray<int>& topoOrder,
                   const DynArray<InitVal>* inits) {
    results_.clear();
    detected_ = 0;

    // 1. Run golden (fault-free) simulation once.
    LevelizedSim golden(g_);
    golden.run(stim, topoOrder, inits);

    const int nVec = golden.numVectors();
    const int nOut = golden.numOutputs();

    // Reuse one faulty simulator instance across all injected faults.
    LevelizedSim faulty(g_);

    // 2. Test SA0 and SA1 on every circuit net (skipping GATE_OUTPUT probe wrappers).
    const char polarities[2] = { '0', '1' };
    for (int gid = 0; gid < g_.numGates(); gid++) {
        if (g_.gate(gid).type == GATE_OUTPUT)
            continue;

        for (int p = 0; p < 2; p++) {
            char sa = polarities[p];
            faulty.setFault(gid, sa);
            faulty.run(stim, topoOrder, inits);

            FaultResult res;
            res.gate         = gid;
            res.stuckVal     = sa;
            res.detected     = false;
            res.detectVector = -1;
            res.detectTime   = -1;
            res.detectOutput = INVALID;

            for (int v = 0; v < nVec && !res.detected; v++) {
                for (int k = 0; k < nOut; k++) {
                    char gv = golden.outputValue(v, k);
                    char fv = faulty.outputValue(v, k);
                    if (isKnown(gv) && isKnown(fv) && gv != fv) {
                        res.detected     = true;
                        res.detectVector = v;
                        res.detectTime   = golden.vectorTime(v);
                        res.detectOutput = golden.outputGate(k);
                        break;
                    }
                }
            }

            if (res.detected)
                detected_++;
            results_.push_back(res);
        }
    }
    faulty.clearFault();
}

void FaultSim::print() const {
    printf("Stuck-at fault simulation: %d / %d faults detected (%.2f%% coverage)\n",
           detected_, results_.size(), coveragePercent());
    printf("  net\t\tfault\tstatus\t\tfirst detection\n");
    for (int i = 0; i < results_.size(); i++) {
        const FaultResult& r = results_[i];
        printf("  %-12s\tSA%c\t%-10s\t",
               g_.gate(r.gate).name, r.stuckVal,
               r.detected ? "DETECTED" : "UNDETECTED");
        if (r.detected) {
            printf("t=%d (vec %d) on ", r.detectTime, r.detectVector);
            printCleanName(g_.gate(r.detectOutput).name);
            printf("\n");
        } else {
            printf("-\n");
        }
    }
}
