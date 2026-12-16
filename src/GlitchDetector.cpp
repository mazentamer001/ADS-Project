// =============================================================================
// GlitchDetector.cpp -- see GlitchDetector.hpp
// =============================================================================
#include "GlitchDetector.hpp"
#include "Logic.hpp"
#include <cstdio>

void GlitchDetector::analyze(const Graph& g,
                             const DynArray<ValueChange>& changes,
                             const DynArray<StimEvent>& stim,
                             int maxWindow) {
    glitches_.clear();
    const int n = g.numGates();
    if (n <= 0 || changes.empty())
        return;

    // Collect distinct stimulus timestamps to identify input-vector intervals.
    DynArray<int> vecTimes;
    for (int i = 0; i < stim.size(); i++) {
        if (vecTimes.empty() || stim[i].time != vecTimes.back())
            vecTimes.push_back(stim[i].time);
    }

    DynArray<char> prevVal;
    DynArray<char> curVal;
    DynArray<int>  lastTime;
    DynArray<int>  lastVec;
    prevVal.resize(n, 'X');
    curVal.resize(n, 'X');
    lastTime.resize(n, -1);
    lastVec.resize(n, -1);

    int vecIdx = 0;
    for (int i = 0; i < changes.size(); i++) {
        int t = changes[i].getTime();
        int gate = changes[i].getGate();
        char nextVal = changes[i].getVal();
        if (gate < 0 || gate >= n)
            continue;

        // Advance active stimulus vector interval monotonically with timestamp t.
        while (vecIdx + 1 < vecTimes.size() && t >= vecTimes[vecIdx + 1])
            vecIdx++;

        GateType gt = g.gate(gate).type;
        if (gt == GATE_INPUT || gt == GATE_OUTPUT)
            continue;

        char before = prevVal[gate];
        char pulse  = curVal[gate];
        int  tStart = lastTime[gate];
        int  vStart = lastVec[gate];

        // A transient pulse occurs when a known state flips to the opposite known
        // state and flips back within the same vector (or <= maxWindow).
        if (tStart >= 0 && t > tStart &&
            isKnown(before) && isKnown(pulse) && isKnown(nextVal) &&
            before == nextVal && pulse != before) {
            int dur = t - tStart;
            bool inScope = (maxWindow >= 0) ? (dur <= maxWindow) : (vStart == vecIdx);
            if (inScope) {
                Glitch gl;
                gl.gate      = gate;
                gl.startTime = tStart;
                gl.endTime   = t;
                gl.duration  = dur;
                gl.beforeVal = before;
                gl.pulseVal  = pulse;
                gl.afterVal  = nextVal;
                glitches_.push_back(gl);
            }
        }

        prevVal[gate]  = curVal[gate];
        curVal[gate]   = nextVal;
        lastTime[gate] = t;
        lastVec[gate]  = vecIdx;
    }
}

void GlitchDetector::print(const Graph& g) const {
    if (glitches_.empty()) {
        printf("Glitch detection: 0 glitches detected\n");
        return;
    }
    printf("Glitch detection: %d glitch%s detected\n",
           glitches_.size(), glitches_.size() == 1 ? "" : "es");
    printf("  net\t\ttype\t\tstart\tend\twidth\tpattern\n");
    for (int i = 0; i < glitches_.size(); i++) {
        const Glitch& gl = glitches_[i];
        const char* kind = (gl.beforeVal == '0') ? "static-0" : "static-1";
        printf("  %-12s\t%s\t%d\t%d\t%d\t%c->%c->%c\n",
               g.gate(gl.gate).name, kind,
               gl.startTime, gl.endTime, gl.duration,
               gl.beforeVal, gl.pulseVal, gl.afterVal);
    }
}
