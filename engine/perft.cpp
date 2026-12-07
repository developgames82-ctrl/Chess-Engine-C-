#include "perft.h"

#include "movegen.h"

namespace chess {

uint64_t perft(Position& pos, int depth) {
    MoveList list;
    generate_legal(pos, list);
    if (depth <= 1) return depth == 1 ? uint64_t(list.size()) : 1;
    uint64_t nodes = 0;
    for (const auto& em : list) {
        pos.do_move(em.move);
        nodes += perft(pos, depth - 1);
        pos.undo_move();
    }
    return nodes;
}

uint64_t perft_divide(Position& pos, int depth, std::ostream& out) {
    MoveList list;
    generate_legal(pos, list);
    uint64_t total = 0;
    for (const auto& em : list) {
        pos.do_move(em.move);
        uint64_t n = depth > 1 ? perft(pos, depth - 1) : 1;
        pos.undo_move();
        out << em.move.uci() << ": " << n << "\n";
        total += n;
    }
    out << "\nNodes searched: " << total << "\n";
    return total;
}

}  // namespace chess
