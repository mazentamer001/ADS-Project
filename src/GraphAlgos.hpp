// =============================================================================
// GraphAlgos.hpp -- Graph algorithms for circuit preprocessing
//   1. levelize() -- Kahn's algorithm using Queue and combInDegree
//   2. findLoop() -- Iterative 3-color (White/Gray/Black) DFS using Stack to
//      locate and return the exact sequence of gates forming a combinational
//      feedback cycle so error reporting can name them.
// =============================================================================
#ifndef GRAPHALGOS_HPP
#define GRAPHALGOS_HPP

#include "Graph.hpp"
#include "DynArray.hpp"

// Computes a combinational topological order and logic level for every gate.
//   topoOrder -- cleared and populated with gate IDs ordered so every
//                combinational driver precedes its consumers. Incomplete if a
//                combinational cycle exists.
//   levels    -- cleared and resized to g.numGates(); levels[id] is the longest
//                combinational path length from any level-0 source (INPUT/DFF)
//                to gate 'id'.
// Returns true if the combinational subgraph is acyclic, false if a loop exists.
bool levelize(const Graph& g, DynArray<int>& topoOrder, DynArray<int>& levels);

// Searches for a combinational feedback cycle using iterative 3-color DFS.
//   cycleGates -- cleared and populated with the gate IDs on the cycle in order.
// Returns true if a combinational cycle is found, false if the circuit is acyclic.
bool findLoop(const Graph& g, DynArray<int>& cycleGates);

#endif
