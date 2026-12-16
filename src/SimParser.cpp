// =============================================================================
// SimParser.cpp -- see SimParser.hpp for the file format
// =============================================================================
#include "SimParser.hpp"
#include "ParseUtil.hpp"
#include "Logic.hpp"

// Stable merge of two already time-sorted StimEvent arrays.
// Ties prefer elements from 'a' (explicit stimulus lines) before 'b' (clock edges).
static void mergeEvents(const DynArray<StimEvent>& a,
                        const DynArray<StimEvent>& b,
                        DynArray<StimEvent>& out) {
    out.clear();
    out.reserve(a.size() + b.size());
    int i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i].time <= b[j].time) out.push_back(a[i++]);
        else                        out.push_back(b[j++]);
    }
    while (i < a.size()) out.push_back(a[i++]);
    while (j < b.size()) out.push_back(b[j++]);
}

bool SimParser::load(const char* filename, const Parser& p) {
    events.clear();
    clocks.clear();
    inits.clear();
    steps = 0;

    FILE* f = fopen(filename, "r");
    if (!f) { fprintf(stderr, "cannot open '%s'\n", filename); return false; }

    DynArray<StimEvent> manualEvents;
    char  line[MAX_LINE];
    char* tok[MAX_TOK];
    int   lineNo = 0;
    int   prevTime = -1;
    bool  ok = true;

    while (ok && fgets(line, sizeof line, f)) {
        lineNo++;
        int n = tokenize(line, tok, MAX_TOK);
        if (n < 0) { parseError(filename, lineNo, "too many words on one line"); ok = false; break; }
        if (n == 0) continue;

        // ---------------- CLOCK <net> <period> <cycles> [startTime] ----------------
        if (eqNoCase(tok[0], "CLOCK")) {
            if (n != 4 && n != 5) {
                parseError(filename, lineNo, "expected: CLOCK <input net> <period> <cycles> [startTime]");
                ok = false; break;
            }
            ClockDef cd;
            cd.gate = p.findNet(tok[1]);
            if (cd.gate == INVALID) { parseError(filename, lineNo, "unknown net '%s'", tok[1]); ok = false; break; }
            if (p.g.gate(cd.gate).type != GATE_INPUT) {
                parseError(filename, lineNo, "'%s' is not a primary input, only INPUT nets can be driven by CLOCK", tok[1]);
                ok = false; break;
            }
            if (!parseNonNegInt(tok[2], cd.period) || cd.period < 2) {
                parseError(filename, lineNo, "CLOCK period '%s' must be an integer >= 2", tok[2]);
                ok = false; break;
            }
            if (!parseNonNegInt(tok[3], cd.cycles) || cd.cycles < 1) {
                parseError(filename, lineNo, "CLOCK cycles '%s' must be an integer >= 1", tok[3]);
                ok = false; break;
            }
            cd.startTime = 0;
            if (n == 5 && !parseNonNegInt(tok[4], cd.startTime)) {
                parseError(filename, lineNo, "CLOCK start time '%s' is not a non-negative integer", tok[4]);
                ok = false; break;
            }
            clocks.push_back(cd);
            continue;
        }

        // ---------------- INIT <dff net> <value> ----------------
        if (eqNoCase(tok[0], "INIT")) {
            if (n != 3) {
                parseError(filename, lineNo, "expected: INIT <dff net> <0|1|X>");
                ok = false; break;
            }
            InitVal iv;
            iv.gate = p.findNet(tok[1]);
            if (iv.gate == INVALID) { parseError(filename, lineNo, "unknown net '%s'", tok[1]); ok = false; break; }
            if (p.g.gate(iv.gate).type != GATE_DFF) {
                parseError(filename, lineNo, "'%s' is not a DFF, INIT only applies to DFF nets", tok[1]);
                ok = false; break;
            }
            iv.val = (tok[2][1] == '\0') ? normalizeValue(tok[2][0]) : 0;
            if (iv.val != '0' && iv.val != '1' && iv.val != 'X') {
                parseError(filename, lineNo, "INIT value '%s' must be 0, 1 or X", tok[2]);
                ok = false; break;
            }
            inits.push_back(iv);
            continue;
        }

        // ---------------- <time> <input net> <value> ----------------
        if (n != 3) { parseError(filename, lineNo, "expected: <time> <input net> <value>"); ok = false; break; }

        StimEvent e;
        if (!parseNonNegInt(tok[0], e.time)) {
            parseError(filename, lineNo, "time '%s' is not a non-negative integer", tok[0]);
            ok = false; break;
        }
        if (e.time < prevTime) {
            parseError(filename, lineNo, "time %d goes backwards (previous line had %d)", e.time, prevTime);
            ok = false; break;
        }
        e.gate = p.findNet(tok[1]);
        if (e.gate == INVALID) { parseError(filename, lineNo, "unknown net '%s'", tok[1]); ok = false; break; }
        if (p.g.gate(e.gate).type != GATE_INPUT) {
            parseError(filename, lineNo, "'%s' is not a primary input, only INPUT nets can be driven", tok[1]);
            ok = false; break;
        }
        e.val = (tok[2][1] == '\0') ? normalizeValue(tok[2][0]) : 0;    // must be exactly one character
        if (e.val == 0) {
            parseError(filename, lineNo, "value '%s' must be 0, 1, X or Z", tok[2]);
            ok = false; break;
        }

        prevTime = e.time;
        manualEvents.push_back(e);
    }
    fclose(f);

    if (!ok) {
        events.clear();
        clocks.clear();
        inits.clear();
        steps = 0;
        return false;
    }

    // Expand each CLOCK directive into its sequence of 0/1 transitions and merge in time order.
    events = manualEvents;
    for (int c = 0; c < clocks.size(); c++) {
        const ClockDef& cd = clocks[c];
        int halfLo = cd.period / 2;
        DynArray<StimEvent> clkEvents;
        clkEvents.reserve(cd.cycles * 2 + 1);
        for (int k = 0; k < cd.cycles; k++) {
            int t0 = cd.startTime + k * cd.period;
            StimEvent low  = { t0,          cd.gate, '0' };
            StimEvent high = { t0 + halfLo, cd.gate, '1' };
            clkEvents.push_back(low);
            clkEvents.push_back(high);
        }
        // Final falling edge at end of last cycle so final rising-edge transitions can settle.
        StimEvent endLow = { cd.startTime + cd.cycles * cd.period, cd.gate, '0' };
        clkEvents.push_back(endLow);

        DynArray<StimEvent> merged;
        mergeEvents(events, clkEvents, merged);
        events = merged;
    }

    // Count distinct timestamps in the merged event stream.
    steps = 0;
    int lastT = -1;
    for (int i = 0; i < events.size(); i++) {
        if (events[i].time != lastT) {
            steps++;
            lastT = events[i].time;
        }
    }
    return true;
}
