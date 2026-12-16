// =============================================================================
// GraphAlgos.cpp -- levelize() and findLoop()
// =============================================================================
#include "GraphAlgos.hpp"
#include "Queue.h"
#include "Stack.h"

bool levelize(const Graph& g, DynArray<int>& topoOrder, DynArray<int>& levels) {
    const int n = g.numGates();
    topoOrder.clear();
    levels.clear();
    topoOrder.reserve(n);
    levels.resize(n, 0);

    DynArray<int> indeg;
    indeg.resize(n, 0);
    for (int i = 0; i < n; i++)
        indeg[i] = g.combInDegree(i);

    Queue q; // gates whose combinational drivers have all been placed
    for (int i = 0; i < n; i++)
        if (indeg[i] == 0) q.enqueue(i);

    int u;
    while (q.front(u)) {
        q.dequeue();
        topoOrder.push_back(u);

        const Gate& gu = g.gate(u);
        for (int k = 0; k < gu.fanout.size(); k++) {
            int eid = gu.fanout[k];
            if (!g.isCombinationalEdge(eid)) continue;   // edge into a DFF starts next cycle
            int v = g.edge(eid).to;
            if (levels[u] + 1 > levels[v]) levels[v] = levels[u] + 1;
            if (--indeg[v] == 0) q.enqueue(v);
        }
    }
    return topoOrder.size() == n;   // false => combinational loop exists
}

bool findLoop(const Graph& g, DynArray<int>& cycleGates) {
    const int n = g.numGates();
    cycleGates.clear();
    enum { WHITE = 0, GRAY = 1, BLACK = 2 }; // WHITE=unvisited, GRAY=on DFS stack, BLACK=done

    DynArray<int> color, parent, nextEdge;
    color.resize(n, WHITE);
    parent.resize(n, -1);
    nextEdge.resize(n, 0);

    Stack st;
    for (int root = 0; root < n; root++) {
        if (color[root] != WHITE) continue;
        color[root] = GRAY;
        st.push(root);

        int u;
        while (st.top(u)) {
            const Gate& gu = g.gate(u);
            if (nextEdge[u] < gu.fanout.size()) {
                int eid = gu.fanout[nextEdge[u]++];
                if (!g.isCombinationalEdge(eid)) continue;
                int v = g.edge(eid).to;

                if (color[v] == WHITE) {
                    color[v] = GRAY;
                    parent[v] = u;
                    st.push(v);
                } else if (color[v] == GRAY) {
                    // Back-edge u -> v closes a combinational cycle; walk parents back to v.
                    DynArray<int> rev;
                    int x = u;
                    while (x != v) {
                        rev.push_back(x);
                        x = parent[x];
                    }
                    rev.push_back(v);
                    for (int i = rev.size() - 1; i >= 0; i--)
                        cycleGates.push_back(rev[i]);
                    return true;
                }
            } else {
                color[u] = BLACK;
                st.pop();
            }
        }
    }
    return false;
}
