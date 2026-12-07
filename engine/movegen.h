#pragma once

#include "position.h"
#include "types.h"

namespace chess {

struct ExtMove {
    Move move;
    int score = 0;
};

class MoveList {
public:
    static constexpr int MAX_MOVES = 256;

    void add(Move m) { moves[n++].move = m; }
    int size() const { return n; }
    bool empty() const { return n == 0; }
    void clear() { n = 0; }
    ExtMove& operator[](int i) { return moves[i]; }
    const ExtMove& operator[](int i) const { return moves[i]; }
    ExtMove* begin() { return moves; }
    ExtMove* end() { return moves + n; }
    const ExtMove* begin() const { return moves; }
    const ExtMove* end() const { return moves + n; }
    bool contains(Move m) const {
        for (int i = 0; i < n; ++i)
            if (moves[i].move == m) return true;
        return false;
    }
    void remove_at(int i) { moves[i] = moves[--n]; }

private:
    ExtMove moves[MAX_MOVES];
    int n = 0;
};

enum GenType { GEN_ALL, GEN_CAPTURES };

// Pseudo-legal moves (may leave own king in check)
void generate_pseudo(const Position& pos, MoveList& list, GenType type = GEN_ALL);
// Fully legal moves
void generate_legal(const Position& pos, MoveList& list, GenType type = GEN_ALL);

}  // namespace chess
