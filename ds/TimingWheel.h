#ifndef TIMINGWHEEL_H
#define TIMINGWHEEL_H

#include "EventQueue.h"
#include <iostream>

// =============================================================================
// TimingWheel -- Milestone 3 Challenge: O(1) discrete-event priority queue
//
// A hashed circular array of W FIFO slot queues (W is a power of 2) covering
// the active time window [wheelStart, wheelEnd), paired with an EventQueue
// overflow heap for events beyond the horizon (e.g., far-future stimulus steps).
//
// Invariants:
//   - wheelEnd == wheelStart + wheelSize
//   - Every event inside slots[] satisfies wheelStart <= ev.time < wheelEnd,
//     so two distinct timestamps never collide in the same slot (idx = t & mask).
//   - When wheelCount > 0, baseTime points to the earliest non-empty slot in
//     [wheelStart, wheelEnd), so peek()/nextTime() are O(1).
//   - When the wheel empties and overflow is non-empty, the wheel jumps directly
//     to overflow.nextTime() and drains all events within the new window.
//   - Every event gets a monotonically increasing global seq, guaranteeing exact
//     FIFO tie-breaking identical to EventQueue even across overflow boundaries.
//
// Complexity:
//   - Near-term push (time in [wheelStart, wheelEnd)): O(1)
//   - Pop from current tick: O(1) amortized (plus O(d) empty-slot scan across
//     small gate delays, and O(1) jump across large gaps via overflow)
//   - Overflow push/drain: O(log m) for the small fraction m of far-future events
//   - Space: O(wheelSize + peakQueuedEvents)
// =============================================================================
class TimingWheel {
private:
    struct SlotNode {
        Event ev;
        SlotNode* next;
        SlotNode(const Event& e = Event(), SlotNode* n = nullptr) : ev(e), next(n) {}
    };

    SlotNode** heads;     // FIFO head pointer per slot
    SlotNode** tails;     // FIFO tail pointer per slot
    SlotNode*  freeList;  // recycled nodes to avoid repeated heap allocations
    EventQueue overflow;  // events outside [wheelStart, wheelEnd)

    int wheelSize;        // power of 2
    int mask;             // wheelSize - 1
    int wheelStart;       // inclusive start of current wheel window
    int wheelEnd;         // exclusive end of current wheel window (wheelStart + wheelSize)
    int baseTime;         // earliest timestamp currently occupied in the wheel
    int wheelCount;       // number of events currently stored in slots[]
    int nextSeq;          // global monotonic FIFO sequence number

    static int roundPow2(int n) {
        int p = 16;
        while (p < n && p < (1 << 20))
            p <<= 1;
        return p;
    }

    SlotNode* allocNode(const Event& e) {
        if (freeList != nullptr) {
            SlotNode* node = freeList;
            freeList = freeList->next;
            node->ev = e;
            node->next = nullptr;
            return node;
        }
        return new SlotNode(e, nullptr);
    }

    void releaseNode(SlotNode* node) {
        node->next = freeList;
        freeList = node;
    }

    // Append an event into its wheel slot while preserving FIFO order.
    void insertIntoSlot(const Event& e) {
        int idx = e.getTime() & mask;
        SlotNode* node = allocNode(e);
        if (tails[idx] == nullptr) {
            heads[idx] = tails[idx] = node;
        } else {
            tails[idx]->next = node;
            tails[idx] = node;
        }
        if (wheelCount == 0 || e.getTime() < baseTime)
            baseTime = e.getTime();
        wheelCount++;
    }

    // Advance baseTime to the next occupied slot, or jump/refill from overflow.
    void syncNext() {
        if (wheelCount > 0) {
            while (baseTime < wheelEnd && heads[baseTime & mask] == nullptr)
                baseTime++;
            return;
        }
        if (!overflow.isEmpty()) {
            wheelStart = overflow.nextTime();
            wheelEnd = wheelStart + wheelSize;
            baseTime = wheelStart;
            while (!overflow.isEmpty() && overflow.nextTime() < wheelEnd) {
                Event e = overflow.pop();
                insertIntoSlot(e);
            }
        }
    }

    // True when the wheel holds an event that strictly precedes overflow's top.
    bool wheelBeforeOverflow() const {
        if (wheelCount == 0)
            return false;
        if (overflow.isEmpty())
            return true;
        const Event& w = heads[baseTime & mask]->ev;
        Event o = overflow.peek();
        if (w.getTime() != o.getTime())
            return w.getTime() < o.getTime();
        return w.getSeq() < o.getSeq();
    }

public:
    explicit TimingWheel(int sizeHint = 256)
        : heads(nullptr), tails(nullptr), freeList(nullptr), overflow(64),
          wheelSize(roundPow2(sizeHint)), mask(wheelSize - 1),
          wheelStart(0), wheelEnd(wheelSize), baseTime(0),
          wheelCount(0), nextSeq(0) {
        heads = new SlotNode*[wheelSize]();
        tails = new SlotNode*[wheelSize]();
    }

    ~TimingWheel() {
        clear();
        while (freeList != nullptr) {
            SlotNode* nxt = freeList->next;
            delete freeList;
            freeList = nxt;
        }
        delete[] heads;
        delete[] tails;
    }

    TimingWheel(const TimingWheel&) = delete;
    TimingWheel& operator=(const TimingWheel&) = delete;

    // Schedule an event. O(1) when time falls inside the active wheel window.
    bool push(int time, int netId, char val) {
        int seq = nextSeq++;
        Event e(time, seq, netId, val);

        if (wheelCount == 0 && overflow.isEmpty()) {
            wheelStart = time;
            wheelEnd = time + wheelSize;
            baseTime = time;
            insertIntoSlot(e);
            return true;
        }

        if (time >= wheelStart && time < wheelEnd) {
            insertIntoSlot(e);
            return true;
        }

        return overflow.pushWithSeq(time, seq, netId, val);
    }

    // Remove and return the earliest event (FIFO tie-break on equal times).
    Event pop() {
        if (isEmpty()) {
            std::cout << "error: pop on empty timing wheel" << std::endl;
            return Event();
        }

        if (wheelBeforeOverflow()) {
            int idx = baseTime & mask;
            SlotNode* node = heads[idx];
            Event result = node->ev;
            heads[idx] = node->next;
            if (heads[idx] == nullptr)
                tails[idx] = nullptr;
            releaseNode(node);
            wheelCount--;
            syncNext();
            return result;
        }

        Event result = overflow.pop();
        if (wheelCount == 0)
            syncNext();
        return result;
    }

    Event peek() const {
        if (isEmpty()) {
            std::cout << "error: peek on empty timing wheel" << std::endl;
            return Event();
        }
        if (wheelBeforeOverflow())
            return heads[baseTime & mask]->ev;
        return overflow.peek();
    }

    int nextTime() const {
        if (isEmpty())
            return -1;
        if (wheelBeforeOverflow())
            return baseTime;
        return overflow.nextTime();
    }

    bool isEmpty() const {
        return wheelCount == 0 && overflow.isEmpty();
    }

    int size() const {
        return wheelCount + overflow.size();
    }

    int capacity() const {
        return wheelSize;
    }

    void clear() {
        if (wheelCount > 0) {
            for (int i = 0; i < wheelSize; i++) {
                SlotNode* cur = heads[i];
                while (cur != nullptr) {
                    SlotNode* nxt = cur->next;
                    releaseNode(cur);
                    cur = nxt;
                }
                heads[i] = tails[i] = nullptr;
            }
            wheelCount = 0;
        }
        overflow.clear();
        wheelStart = 0;
        wheelEnd = wheelSize;
        baseTime = 0;
        nextSeq = 0;
    }
};

#endif
