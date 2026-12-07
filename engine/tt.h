#pragma once

#include <cstddef>
#include <vector>

#include "types.h"

namespace chess {

enum Bound : uint8_t { BOUND_NONE = 0, BOUND_UPPER = 1, BOUND_LOWER = 2, BOUND_EXACT = 3 };

struct TTEntry {
    Key key = 0;
    uint16_t move = 0;
    int16_t value = 0;
    int16_t eval = 0;
    int8_t depth = 0;
    uint8_t bound = BOUND_NONE;
    uint8_t age = 0;
};

class TranspositionTable {
public:
    explicit TranspositionTable(size_t mb = 64) { resize(mb); }

    void resize(size_t mb);
    void clear();
    void new_search() { ++age; }

    // Returns a pointer to the entry if found, nullptr otherwise
    const TTEntry* probe(Key key) const;
    void store(Key key, Value value, Value eval, Bound bound, int depth, Move move);

    // Permill of entries used by the current search
    int hashfull() const;
    size_t size_mb() const { return sizeMb; }

private:
    std::vector<TTEntry> table;
    size_t mask = 0;
    size_t sizeMb = 0;
    uint8_t age = 0;
};

// Mate scores are stored relative to the node, not the root
inline Value value_to_tt(Value v, int ply) {
    if (v >= VALUE_MATE_IN_MAX_PLY) return v + ply;
    if (v <= -VALUE_MATE_IN_MAX_PLY) return v - ply;
    return v;
}

inline Value value_from_tt(Value v, int ply) {
    if (v >= VALUE_MATE_IN_MAX_PLY) return v - ply;
    if (v <= -VALUE_MATE_IN_MAX_PLY) return v + ply;
    return v;
}

}  // namespace chess
