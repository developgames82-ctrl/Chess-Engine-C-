#include "bitboard.h"

#include <cstdlib>
#include <cstring>
#include <vector>

namespace chess {
namespace bb {

Bitboard PawnAttacks[COLOR_NB][64];
Bitboard KnightAttacks[64];
Bitboard KingAttacks[64];
Bitboard Between[64][64];
Bitboard Line[64][64];
Bitboard PassedMask[COLOR_NB][64];
Bitboard AdjacentFiles[8];
int Distance[64][64];

namespace {

struct Magic {
    Bitboard mask;
    Bitboard magic;
    Bitboard* attacks;
    unsigned shift;

    unsigned index(Bitboard occ) const { return unsigned(((occ & mask) * magic) >> shift); }
};

Magic RookMagics[64];
Magic BishopMagics[64];
std::vector<Bitboard> RookTable;
std::vector<Bitboard> BishopTable;

// xorshift64* PRNG with fixed seed: deterministic magic generation
struct PRNG {
    uint64_t s;
    explicit PRNG(uint64_t seed) : s(seed) {}
    uint64_t rand64() {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return s * 2685821657736338717ULL;
    }
    uint64_t sparse() { return rand64() & rand64() & rand64(); }
};

Bitboard sliding_attack(const int deltas[4][2], int sq, Bitboard occ) {
    Bitboard attacks = 0;
    for (int d = 0; d < 4; ++d) {
        int f = file_of(sq), r = rank_of(sq);
        while (true) {
            f += deltas[d][0];
            r += deltas[d][1];
            if (f < 0 || f > 7 || r < 0 || r > 7) break;
            Bitboard b = square_bb(make_square(f, r));
            attacks |= b;
            if (occ & b) break;
        }
    }
    return attacks;
}

const int RookDeltas[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
const int BishopDeltas[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

void init_magics(Magic magics[64], std::vector<Bitboard>& table, const int deltas[4][2], uint64_t seed) {
    // First pass: compute masks and table size
    size_t total = 0;
    for (int s = 0; s < 64; ++s) {
        Bitboard edges = ((RANK_1_BB | RANK_8_BB) & ~rank_bb(rank_of(s))) |
                         ((FILE_A_BB | FILE_H_BB) & ~file_bb(file_of(s)));
        magics[s].mask = sliding_attack(deltas, s, 0) & ~edges;
        magics[s].shift = 64 - popcount(magics[s].mask);
        total += size_t(1) << popcount(magics[s].mask);
    }
    table.assign(total, 0);

    PRNG rng(seed);
    std::vector<Bitboard> occupancy(4096), reference(4096);
    std::vector<int> epoch(4096, 0);
    int cnt = 0;
    size_t offset = 0;

    for (int s = 0; s < 64; ++s) {
        Magic& m = magics[s];
        m.attacks = table.data() + offset;
        int size = 0;
        Bitboard b = 0;
        // Carry-rippler enumeration of all subsets of the mask
        do {
            occupancy[size] = b;
            reference[size] = sliding_attack(deltas, s, b);
            ++size;
            b = (b - m.mask) & m.mask;
        } while (b);

        for (int i = 0; i < size;) {
            for (m.magic = 0; popcount((m.magic * m.mask) >> 56) < 6;) m.magic = rng.sparse();
            ++cnt;
            for (i = 0; i < size; ++i) {
                unsigned idx = m.index(occupancy[i]);
                if (epoch[idx] < cnt) {
                    epoch[idx] = cnt;
                    m.attacks[idx] = reference[i];
                } else if (m.attacks[idx] != reference[i]) {
                    break;
                }
            }
        }
        offset += size_t(size);
    }
}

}  // namespace

Bitboard bishop_attacks(int s, Bitboard occ) {
    const Magic& m = BishopMagics[s];
    return m.attacks[m.index(occ)];
}

Bitboard rook_attacks(int s, Bitboard occ) {
    const Magic& m = RookMagics[s];
    return m.attacks[m.index(occ)];
}

Bitboard attacks(PieceType pt, int s, Bitboard occ) {
    switch (pt) {
        case KNIGHT: return KnightAttacks[s];
        case BISHOP: return bishop_attacks(s, occ);
        case ROOK: return rook_attacks(s, occ);
        case QUEEN: return queen_attacks(s, occ);
        case KING: return KingAttacks[s];
        default: return 0;
    }
}

void init() {
    static bool initialized = false;
    if (initialized) return;
    initialized = true;

    for (int s = 0; s < 64; ++s) {
        Bitboard b = square_bb(s);
        PawnAttacks[WHITE][s] = shift<7>(b) | shift<9>(b);
        PawnAttacks[BLACK][s] = shift<-7>(b) | shift<-9>(b);

        KnightAttacks[s] = 0;
        const int kn[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
        for (auto& d : kn) {
            int f = file_of(s) + d[0], r = rank_of(s) + d[1];
            if (f >= 0 && f < 8 && r >= 0 && r < 8) KnightAttacks[s] |= square_bb(make_square(f, r));
        }
        KingAttacks[s] = 0;
        for (int df = -1; df <= 1; ++df)
            for (int dr = -1; dr <= 1; ++dr) {
                if (!df && !dr) continue;
                int f = file_of(s) + df, r = rank_of(s) + dr;
                if (f >= 0 && f < 8 && r >= 0 && r < 8) KingAttacks[s] |= square_bb(make_square(f, r));
            }
    }

    for (int a = 0; a < 64; ++a)
        for (int b = 0; b < 64; ++b) {
            int df = std::abs(file_of(a) - file_of(b)), dr = std::abs(rank_of(a) - rank_of(b));
            Distance[a][b] = df > dr ? df : dr;
        }

    init_magics(RookMagics, RookTable, RookDeltas, 0x9E3779B97F4A7C15ULL);
    init_magics(BishopMagics, BishopTable, BishopDeltas, 0xD1B54A32D192ED03ULL);

    for (int a = 0; a < 64; ++a)
        for (int b = 0; b < 64; ++b) {
            Between[a][b] = 0;
            Line[a][b] = 0;
            if (a == b) continue;
            if (bishop_attacks(a, 0) & square_bb(b)) {
                Line[a][b] = (bishop_attacks(a, 0) & bishop_attacks(b, 0)) | square_bb(a) | square_bb(b);
                Between[a][b] = bishop_attacks(a, square_bb(b)) & bishop_attacks(b, square_bb(a));
            } else if (rook_attacks(a, 0) & square_bb(b)) {
                Line[a][b] = (rook_attacks(a, 0) & rook_attacks(b, 0)) | square_bb(a) | square_bb(b);
                Between[a][b] = rook_attacks(a, square_bb(b)) & rook_attacks(b, square_bb(a));
            }
        }

    for (int f = 0; f < 8; ++f)
        AdjacentFiles[f] = (f > 0 ? file_bb(f - 1) : 0) | (f < 7 ? file_bb(f + 1) : 0);

    for (int s = 0; s < 64; ++s) {
        Bitboard files = file_bb(file_of(s)) | AdjacentFiles[file_of(s)];
        Bitboard front_w = 0, front_b = 0;
        for (int r = rank_of(s) + 1; r < 8; ++r) front_w |= rank_bb(r);
        for (int r = rank_of(s) - 1; r >= 0; --r) front_b |= rank_bb(r);
        PassedMask[WHITE][s] = files & front_w;
        PassedMask[BLACK][s] = files & front_b;
    }
}

}  // namespace bb
}  // namespace chess
