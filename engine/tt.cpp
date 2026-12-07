#include "tt.h"

#include <algorithm>

namespace chess {

void TranspositionTable::resize(size_t mb) {
    mb = std::max<size_t>(1, std::min<size_t>(mb, 4096));
    size_t count = (mb * 1024 * 1024) / sizeof(TTEntry);
    size_t pow2 = 1;
    while (pow2 * 2 <= count) pow2 *= 2;
    table.assign(pow2, TTEntry{});
    mask = pow2 - 1;
    sizeMb = mb;
    age = 0;
}

void TranspositionTable::clear() {
    std::fill(table.begin(), table.end(), TTEntry{});
    age = 0;
}

const TTEntry* TranspositionTable::probe(Key key) const {
    const TTEntry& e = table[key & mask];
    return (e.key == key && e.bound != BOUND_NONE) ? &e : nullptr;
}

void TranspositionTable::store(Key key, Value value, Value eval, Bound bound, int depth, Move move) {
    TTEntry& e = table[key & mask];
    // Replacement: prefer new searches, deeper results and exact bounds
    if (e.key == key) {
        if (!move) move = Move(e.move);  // keep the old best move if we have none
        if (bound != BOUND_EXACT && depth + 2 < e.depth && e.age == age) return;
    } else if (e.bound != BOUND_NONE && e.age == age && depth < e.depth - 3) {
        return;
    }
    e.key = key;
    e.move = move.raw();
    e.value = int16_t(value);
    e.eval = int16_t(eval);
    e.depth = int8_t(std::max(-1, std::min(depth, 127)));
    e.bound = uint8_t(bound);
    e.age = age;
}

int TranspositionTable::hashfull() const {
    int used = 0;
    size_t n = std::min<size_t>(1000, table.size());
    for (size_t i = 0; i < n; ++i)
        if (table[i].bound != BOUND_NONE && table[i].age == age) ++used;
    return int(used * 1000 / n);
}

}  // namespace chess
