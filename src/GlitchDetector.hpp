// =============================================================================
// GlitchDetector.hpp -- Milestone 3 Challenge: Logic Hazard / Glitch Detection
//
// Scans the chronological ValueChange log produced by EventSim and detects
// transient pulses (glitches) on non-input, non-probe nets caused by unequal
// path delays (e.g. 0 -> 1 -> 0 static-0 hazard or 1 -> 0 -> 1 static-1 hazard).
//
// Detection modes:
//   - maxWindow < 0 (default): vector-scoped detection. Flags any known pulse
//     (before == after != pulse) whose two edges occur within the same stimulus
//     input-vector interval before the next primary input change.
//   - maxWindow >= 0: fixed time-window detection. Flags any known pulse with
//     0 < (endTime - startTime) <= maxWindow.
// =============================================================================
#ifndef GLITCHDETECTOR_HPP
#define GLITCHDETECTOR_HPP

#include "Graph.hpp"
#include "DynArray.hpp"
#include "EventSim.hpp"
#include "SimParser.hpp"

struct Glitch {
    int  gate;       // net/gate id where the glitch occurred
    int  startTime;  // timestamp when the spurious pulse began
    int  endTime;    // timestamp when the net returned to its prior value
    int  duration;   // endTime - startTime
    char beforeVal;  // value before the pulse ('0' or '1')
    char pulseVal;   // transient glitch value ('1' or '0')
    char afterVal;   // value after the pulse (equals beforeVal)
};

class GlitchDetector {
public:
    // Scans EventSim changes and records every detected glitch. O(changes + stim + V).
    void analyze(const Graph& g,
                 const DynArray<ValueChange>& changes,
                 const DynArray<StimEvent>& stim,
                 int maxWindow = -1);

    int count() const { return glitches_.size(); }
    const DynArray<Glitch>& glitches() const { return glitches_; }

    // Prints a summary and (if any) a table of detected glitches.
    void print(const Graph& g) const;

private:
    DynArray<Glitch> glitches_;
};

#endif
