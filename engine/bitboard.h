#pragma once

#include "types.h"

#if defined(_MSC_VER)
#include <intrin.h>
#endif

namespace chess {

constexpr Bitboard FILE_A_BB = 0x0101010101010101ULL;
constexpr Bitboard FILE_H_BB = FILE_A_BB << 7;
constexpr Bitboard RANK_1_BB = 0xFFULL;
constexpr Bitboard RANK_2_BB = RANK_1_BB << 8;
constexpr Bitboard RANK_3_BB = RANK_1_BB << 16;
constexpr Bitboard RANK_4_BB = RANK_1_BB << 24;
constexpr Bitboard RANK_5_BB = RANK_1_BB << 32;
constexpr Bitboard RANK_6_BB = RANK_1_BB << 40;
constexpr Bitboard RANK_7_BB = RANK_1_BB << 48;
constexpr Bitboard RANK_8_BB = RANK_1_BB << 56;

constexpr Bitboard square_bb(int s) { return 1ULL << s; }
constexpr Bitboard file_bb(int f) { return FILE_A_BB << f; }
constexpr Bitboard rank_bb(int r) { return RANK_1_BB << (8 * r); }

inline int popcount(Bitboard b) {
#if defined(_MSC_VER)
    return int(__popcnt64(b));
#else
    return __builtin_popcountll(b);
#endif
}

inline Square lsb(Bitboard b) {
#if defined(_MSC_VER)
    unsigned long idx;
    _BitScanForward64(&idx, b);
    return Square(idx);
#else
    return Square(__builtin_ctzll(b));
#endif
}

inline Square msb(Bitboard b) {
#if defined(_MSC_VER)
    unsigned long idx;
    _BitScanReverse64(&idx, b);
    return Square(idx);
#else
    return Square(63 ^ __builtin_clzll(b));
#endif
}

inline Square pop_lsb(Bitboard& b) {
    Square s = lsb(b);
    b &= b - 1;
    return s;
}

inline bool more_than_one(Bitboard b) { return b & (b - 1); }

template <int D>
constexpr Bitboard shift(Bitboard b) {
    return D == 8    ? b << 8
         : D == -8   ? b >> 8
         : D == 1    ? (b & ~FILE_H_BB) << 1
         : D == -1   ? (b & ~FILE_A_BB) >> 1
         : D == 9    ? (b & ~FILE_H_BB) << 9
         : D == 7    ? (b & ~FILE_A_BB) << 7
         : D == -7   ? (b & ~FILE_H_BB) >> 7
         : D == -9   ? (b & ~FILE_A_BB) >> 9
                     : 0;
}

namespace bb {

extern Bitboard PawnAttacks[COLOR_NB][64];
extern Bitboard KnightAttacks[64];
extern Bitboard KingAttacks[64];
extern Bitboard Between[64][64];  // squares strictly between a and b (if aligned)
extern Bitboard Line[64][64];     // full line through a and b (if aligned)
extern Bitboard PassedMask[COLOR_NB][64];
extern Bitboard AdjacentFiles[8];
extern int Distance[64][64];

void init();

Bitboard bishop_attacks(int s, Bitboard occ);
Bitboard rook_attacks(int s, Bitboard occ);
inline Bitboard queen_attacks(int s, Bitboard occ) { return bishop_attacks(s, occ) | rook_attacks(s, occ); }

Bitboard attacks(PieceType pt, int s, Bitboard occ);

}  // namespace bb

}  // namespace chess
