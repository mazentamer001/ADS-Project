// =============================================================================
// SimParser.hpp -- reads the simulation stimulus (.stim file)
//
// This is the "testbench" of the simulator: it specifies WHEN each primary input
// changes to WHAT value, plus optional periodic CLOCK definitions and DFF INIT
// overrides. It uses the loaded Parser to turn net names into gate ids.
//
// FILE FORMAT (one statement per line, '#' starts a comment):
//     <time> <input net> <value>              e.g.   20  a  1
//     CLOCK  <input net> <period> <cycles> [startTime]
//                                             e.g.   CLOCK clk 10 8
//     INIT   <dff net>   <value>              e.g.   INIT  q0  1
//
// value is 0, 1, X or Z (either case). Explicit event times must be integers >= 0
// and non-decreasing. Clock edges are expanded and stably merged with explicit
// stimulus lines in non-decreasing time order.
// =============================================================================
#ifndef SIMPARSER_HPP
#define SIMPARSER_HPP

#include "Parser.hpp"
#include "DynArray.hpp"

// one input change: at 'time', primary input 'gate' (a gate id) becomes 'val'
struct StimEvent {
    int  time;
    int  gate;
    char val;     // '0' '1' 'X' 'Z'
};

// periodic clock definition expanded into 0/1 transitions in 'events'
struct ClockDef {
    int gate;
    int period;
    int cycles;
    int startTime;
};

// optional initial state override for a sequential element (DFF)
struct InitVal {
    int  gate;
    char val;     // '0' '1' 'X'
};

class SimParser {
public:
    DynArray<StimEvent> events;   // merged & sorted by time, file order kept on ties
    DynArray<ClockDef>  clocks;   // declared CLOCK directives
    DynArray<InitVal>   inits;    // declared INIT directives

    SimParser() : steps(0) {}

    // Returns false after printing "file:line: error: ..." for the first problem.
    bool load(const char* filename, const Parser& p);

    int numEvents() const { return events.size(); }
    int numTimeSteps() const { return steps; }                              // distinct time values
    int lastTime() const { return events.empty() ? 0 : events.back().time; }

private:
    int steps;
};

#endif
