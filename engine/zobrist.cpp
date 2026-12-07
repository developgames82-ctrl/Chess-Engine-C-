#include "zobrist.h"

namespace chess {
namespace zobrist {

Key PieceSquare[PIECE_NB][64];
Key EnPassantFile[8];
Key Castling[16];
Key SideToMove;

void init() {
    static bool initialized = false;
    if (initialized) return;
    initialized = true;

    uint64_t s = 0x2545F4914F6CDD1DULL;
    auto next = [&s]() {
        // splitmix64
        uint64_t z = (s += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    };
    for (int p = 0; p < PIECE_NB; ++p)
        for (int sq = 0; sq < 64; ++sq) PieceSquare[p][sq] = next();
    for (int f = 0; f < 8; ++f) EnPassantFile[f] = next();
    for (int c = 0; c < 16; ++c) Castling[c] = next();
    SideToMove = next();
}

}  // namespace zobrist
}  // namespace chess
