//Pure functions: "given gate type T and input values, what is the output?"
//no data structures, no circuit knowledge. Combinational gates + tri-state buffer.
// Values are the characters '0' '1' 'X' (unknown) 'Z' (high impedance i.e. disconnected).
// A 'Z' arriving at a normal logic gate input is treated like 'X'.
// A TRIBUF (tri-state buffer) outputs 'Z' when enable == '0'.

#ifndef LOGIC_HPP
#define LOGIC_HPP

#include "Graph.hpp"   // only for the GateType enum

// Turns user text ('0','1','x','X','z','Z') into one of '0' '1' 'X' 'Z'.
// Returns 0 (the null char) if c is not a logic value.
inline char normalizeValue(char c) {
    switch (c) {
        case '0': return '0';
        case '1': return '1';
        case 'x': case 'X': return 'X';
        case 'z': case 'Z': return 'Z';
        default:  return 0;
    }
}

// true only for a definite 0 or 1
inline bool isKnown(char v) { return v == '0' || v == '1'; }

// NOT: 0->1, 1->0, anything unknown stays X
inline char logicNot(char a) {
    if (a == '0') return '1';
    if (a == '1') return '0';
    return 'X';
}

// AND: a single 0 forces the output to 0 even if the other input is unknown
inline char logicAnd(char a, char b) {
    if (a == '0' || b == '0') return '0';
    if (a == '1' && b == '1') return '1';
    return 'X';
}

// OR: a single 1 forces the output to 1 even if the other input is unknown
inline char logicOr(char a, char b) {
    if (a == '1' || b == '1') return '1';
    if (a == '0' && b == '0') return '0';
    return 'X';
}

// XOR: no input can force the result, so any unknown input gives X
inline char logicXor(char a, char b) {
    if (!isKnown(a) || !isKnown(b)) return 'X';
    return (a == b) ? '0' : '1';
}

// TRIBUF: pin 0 = data, pin 1 = enable.
//   en == '0' -> 'Z' (high impedance)
//   en == '1' -> data ('0' or '1', while 'X'/'Z' data yields 'X')
//   en == 'X'/'Z' -> 'X'
inline char logicTribuf(char data, char en) {
    if (en == '0') return 'Z';
    if (en == '1') return isKnown(data) ? data : 'X';
    return 'X';
}

// Output of one combinational/tri-state gate of type t (1- or 2-input convenience form).
//   GATE_OUTPUT is just a probe on a net, so it passes its input through untouched.
//   GATE_INPUT / GATE_DFF are not computed here: returns 'X' as a safe default.
inline char evalGate(GateType t, char a, char b) {
    switch (t) {
        case GATE_NOT:    return logicNot(a);
        case GATE_AND:    return logicAnd(a, b);
        case GATE_OR:     return logicOr(a, b);
        case GATE_XOR:    return logicXor(a, b);
        case GATE_NAND:   return logicNot(logicAnd(a, b));
        case GATE_TRIBUF: return logicTribuf(a, b);
        case GATE_OUTPUT: return a;
        default:          return 'X';
    }
}

// Multi-input version: folds AND/OR/XOR/NAND across count >= 2 input pins.
inline char evalGateMulti(GateType t, const char* in, int count) {
    if (count <= 0) return 'X';
    switch (t) {
        case GATE_NOT:    return logicNot(in[0]);
        case GATE_OUTPUT: return in[0];
        case GATE_TRIBUF: return logicTribuf(in[0], count > 1 ? in[1] : 'X');
        case GATE_AND: {
            char acc = in[0];
            for (int i = 1; i < count; i++) acc = logicAnd(acc, in[i]);
            return acc;
        }
        case GATE_OR: {
            char acc = in[0];
            for (int i = 1; i < count; i++) acc = logicOr(acc, in[i]);
            return acc;
        }
        case GATE_XOR: {
            char acc = in[0];
            for (int i = 1; i < count; i++) acc = logicXor(acc, in[i]);
            return acc;
        }
        case GATE_NAND: {
            char acc = in[0];
            for (int i = 1; i < count; i++) acc = logicAnd(acc, in[i]);
            return logicNot(acc);
        }
        default:
            return 'X';
    }
}

#endif