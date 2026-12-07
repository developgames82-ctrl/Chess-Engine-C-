#include "evaluate.h"

#include <algorithm>

#include "bitboard.h"

namespace chess {

namespace {

// Tapered evaluation based on the PeSTO piece-square tables (Ronald Friederich),
// extended with pawn structure, mobility, king safety and other classical terms.

const int MgValue[PIECE_TYPE_NB] = {0, 82, 337, 365, 477, 1025, 0};
const int EgValue[PIECE_TYPE_NB] = {0, 94, 281, 297, 512, 936, 0};
const int PhaseInc[PIECE_TYPE_NB] = {0, 0, 1, 1, 2, 4, 0};

// Tables are laid out from White's point of view with a8 at index 0
// (as printed). For a white piece on square s use [s ^ 56], for black [s].
// clang-format off
const int MgPawn[64] = {
      0,   0,   0,   0,   0,   0,  0,   0,
     98, 134,  61,  95,  68, 126, 34, -11,
     -6,   7,  26,  31,  65,  56, 25, -20,
    -14,  13,   6,  21,  23,  12, 17, -23,
    -27,  -2,  -5,  12,  17,   6, 10, -25,
    -26,  -4,  -4, -10,   3,   3, 33, -12,
    -35,  -1, -20, -23, -15,  24, 38, -22,
      0,   0,   0,   0,   0,   0,  0,   0};
const int EgPawn[64] = {
      0,   0,   0,   0,   0,   0,   0,   0,
    178, 173, 158, 134, 147, 132, 165, 187,
     94, 100,  85,  67,  56,  53,  82,  84,
     32,  24,  13,   5,  -2,   4,  17,  17,
     13,   9,  -3,  -7,  -7,  -8,   3,  -1,
      4,   7,  -6,   1,   0,  -5,  -1,  -8,
     13,   8,   8,  10,  13,   0,   2,  -7,
      0,   0,   0,   0,   0,   0,   0,   0};
const int MgKnight[64] = {
    -167, -89, -34, -49,  61, -97, -15, -107,
     -73, -41,  72,  36,  23,  62,   7,  -17,
     -47,  60,  37,  65,  84, 129,  73,   44,
      -9,  17,  19,  53,  37,  69,  18,   22,
     -13,   4,  16,  13,  28,  19,  21,   -8,
     -23,  -9,  12,  10,  19,  17,  25,  -16,
     -29, -53, -12,  -3,  -1,  18, -14,  -19,
    -105, -21, -58, -33, -17, -28, -19,  -23};
const int EgKnight[64] = {
    -58, -38, -13, -28, -31, -27, -63, -99,
    -25,  -8, -25,  -2,  -9, -25, -24, -52,
    -24, -20,  10,   9,  -1,  -9, -19, -41,
    -17,   3,  22,  22,  22,  11,   8, -18,
    -18,  -6,  16,  25,  16,  17,   4, -18,
    -23,  -3,  -1,  15,  10,  -3, -20, -22,
    -42, -20, -10,  -5,  -2, -20, -23, -44,
    -29, -51, -23, -15, -22, -18, -50, -64};
const int MgBishop[64] = {
    -29,   4, -82, -37, -25, -42,   7,  -8,
    -26,  16, -18, -13,  30,  59,  18, -47,
    -16,  37,  43,  40,  35,  50,  37,  -2,
     -4,   5,  19,  50,  37,  37,   7,  -2,
     -6,  13,  13,  26,  34,  12,  10,   4,
      0,  15,  15,  15,  14,  27,  18,  10,
      4,  15,  16,   0,   7,  21,  33,   1,
    -33,  -3, -14, -21, -13, -12, -39, -21};
const int EgBishop[64] = {
    -14, -21, -11,  -8, -7,  -9, -17, -24,
     -8,  -4,   7, -12, -3, -13,  -4, -14,
      2,  -8,   0,  -1, -2,   6,   0,   4,
     -3,   9,  12,   9, 14,  10,   3,   2,
     -6,   3,  13,  19,  7,  10,  -3,  -9,
    -12,  -3,   8,  10, 13,   3,  -7, -15,
    -14, -18,  -7,  -1,  4,  -9, -15, -27,
    -23,  -9, -23,  -5, -9, -16,  -5, -17};
const int MgRook[64] = {
     32,  42,  32,  51, 63,  9,  31,  43,
     27,  32,  58,  62, 80, 67,  26,  44,
     -5,  19,  26,  36, 17, 45,  61,  16,
    -24, -11,   7,  26, 24, 35,  -8, -20,
    -36, -26, -12,  -1,  9, -7,   6, -23,
    -45, -25, -16, -17,  3,  0,  -5, -33,
    -44, -16, -20,  -9, -1, 11,  -6, -71,
    -19, -13,   1,  17, 16,  7, -37, -26};
const int EgRook[64] = {
    13, 10, 18, 15, 12,  12,   8,   5,
    11, 13, 13, 11, -3,   3,   8,   3,
     7,  7,  7,  5,  4,  -3,  -5,  -3,
     4,  3, 13,  1,  2,   1,  -1,   2,
     3,  5,  8,  4, -5,  -6,  -8, -11,
    -4,  0, -5, -1, -7, -12,  -8, -16,
    -6, -6,  0,  2, -9,  -9, -11,  -3,
    -9,  2,  3, -1, -5, -13,   4, -20};
const int MgQueen[64] = {
    -28,   0,  29,  12,  59,  44,  43,  45,
    -24, -39,  -5,   1, -16,  57,  28,  54,
    -13, -17,   7,   8,  29,  56,  47,  57,
    -27, -27, -16, -16,  -1,  17,  -2,   1,
     -9, -26,  -9, -10,  -2,  -4,   3,  -3,
    -14,   2, -11,  -2,  -5,   2,  14,   5,
    -35,  -8,  11,   2,   8,  15,  -3,   1,
     -1, -18,  -9,  10, -15, -25, -31, -50};
const int EgQueen[64] = {
     -9,  22,  22,  27,  27,  19,  10,  20,
    -17,  20,  32,  41,  58,  25,  30,   0,
    -20,   6,   9,  49,  47,  35,  19,   9,
      3,  22,  24,  45,  57,  40,  57,  36,
    -18,  28,  19,  47,  31,  34,  39,  23,
    -16, -27,  15,   6,   9,  17,  10,   5,
    -22, -23, -30, -16, -16, -23, -36, -32,
    -33, -28, -22, -43,  -5, -32, -20, -41};
const int MgKing[64] = {
    -65,  23,  16, -15, -56, -34,   2,  13,
     29,  -1, -20,  -7,  -8,  -4, -38, -29,
     -9,  24,   2, -16, -20,   6,  22, -22,
    -17, -20, -12, -27, -30, -25, -14, -36,
    -49,  -1, -27, -39, -46, -44, -33, -51,
    -14, -14, -22, -46, -44, -30, -15, -27,
      1,   7,  -8, -64, -43, -16,   9,   8,
    -15,  36,  12, -54,   8, -28,  24,  14};
const int EgKing[64] = {
    -74, -35, -18, -18, -11,  15,   4, -17,
    -12,  17,  14,  17,  17,  38,  23,  11,
     10,  17,  23,  15,  20,  45,  44,  13,
     -8,  22,  24,  27,  26,  33,  26,   3,
    -18,  -4,  21,  24,  27,  23,   9, -11,
    -19,  -3,  11,  21,  23,  16,   7,  -9,
    -27, -11,   4,  13,  14,   4,  -5, -17,
    -53, -34, -21, -11, -28, -14, -24, -43};
// clang-format on

const int* MgTables[PIECE_TYPE_NB] = {nullptr, MgPawn, MgKnight, MgBishop, MgRook, MgQueen, MgKing};
const int* EgTables[PIECE_TYPE_NB] = {nullptr, EgPawn, EgKnight, EgBishop, EgRook, EgQueen, EgKing};

// Precomputed [piece][square] -> value (material + PST), from White's view
int MgPst[PIECE_NB][64];
int EgPst[PIECE_NB][64];
bool init_tables() {
    for (int pt = PAWN; pt <= KING; ++pt)
        for (int s = 0; s < 64; ++s) {
            MgPst[make_piece(WHITE, PieceType(pt))][s] = MgValue[pt] + MgTables[pt][s ^ 56];
            EgPst[make_piece(WHITE, PieceType(pt))][s] = EgValue[pt] + EgTables[pt][s ^ 56];
            MgPst[make_piece(BLACK, PieceType(pt))][s] = MgValue[pt] + MgTables[pt][s];
            EgPst[make_piece(BLACK, PieceType(pt))][s] = EgValue[pt] + EgTables[pt][s];
        }
    return true;
}

struct Score {
    int mg = 0, eg = 0;
    void add(int m, int e) {
        mg += m;
        eg += e;
    }
};

// Bonuses indexed by relative rank of the passed pawn
const int PassedMg[8] = {0, 2, 5, 10, 25, 45, 70, 0};
const int PassedEg[8] = {0, 8, 12, 25, 45, 80, 120, 0};

const int KnightMobMg = 4, KnightMobEg = 4;
const int BishopMobMg = 5, BishopMobEg = 5;
const int RookMobMg = 2, RookMobEg = 4;
const int QueenMobMg = 1, QueenMobEg = 2;

// Weight of attacks near the enemy king, by attacking piece type
const int KingAttackWeight[PIECE_TYPE_NB] = {0, 0, 20, 20, 40, 80, 0};
const int SafetyTable[16] = {0, 0, 5, 15, 30, 50, 75, 100, 130, 165, 200, 240, 280, 320, 360, 400};

template <Color Us>
Score evaluate_side(const Position& pos, int& attackersCount) {
    constexpr Color Them = Us == WHITE ? BLACK : WHITE;
    Score sc;
    const Bitboard occ = pos.pieces();
    const Bitboard ourPawns = pos.pieces(Us, PAWN);
    const Bitboard theirPawns = pos.pieces(Them, PAWN);
    const Square theirKing = pos.king_square(Them);
    const Bitboard kingZone = bb::KingAttacks[theirKing] | square_bb(theirKing);

    // Squares attacked by enemy pawns are excluded from mobility
    Bitboard theirPawnAttacks = Us == WHITE ? (shift<-7>(theirPawns) | shift<-9>(theirPawns))
                                            : (shift<7>(theirPawns) | shift<9>(theirPawns));
    Bitboard mobilityArea = ~(pos.pieces(Us, PAWN, KING) | theirPawnAttacks);

    int attackWeight = 0;
    int attackers = 0;

    // ---- Pawns ----
    Bitboard b = ourPawns;
    while (b) {
        Square s = pop_lsb(b);
        int f = file_of(s);
        int rr = relative_rank(Us, s);

        // Passed pawn
        if (!(bb::PassedMask[Us][s] & theirPawns)) {
            int mg = PassedMg[rr], eg = PassedEg[rr];
            Square stop = Square(s + (Us == WHITE ? 8 : -8));
            // Blocked passer is worth less
            if (pos.piece_on(stop) != NO_PIECE) eg -= eg / 3;
            // King proximity in the endgame
            eg += (bb::Distance[stop][theirKing] * 5 - bb::Distance[stop][pos.king_square(Us)] * 2) * rr / 3;
            sc.add(mg, eg);
        }
        // Isolated pawn
        if (!(bb::AdjacentFiles[f] & ourPawns)) sc.add(-10, -15);
        // Doubled pawn (counted for the rear pawn)
        if (bb::PassedMask[Us][s] & file_bb(f) & ourPawns) sc.add(-10, -20);
    }

    // ---- Knights ----
    b = pos.pieces(Us, KNIGHT);
    while (b) {
        Square s = pop_lsb(b);
        Bitboard att = bb::KnightAttacks[s];
        int mob = popcount(att & mobilityArea);
        sc.add(KnightMobMg * (mob - 4), KnightMobEg * (mob - 4));
        if (att & kingZone) {
            ++attackers;
            attackWeight += KingAttackWeight[KNIGHT] * popcount(att & kingZone);
        }
    }

    // ---- Bishops ----
    b = pos.pieces(Us, BISHOP);
    if (more_than_one(b)) sc.add(30, 50);  // bishop pair
    while (b) {
        Square s = pop_lsb(b);
        Bitboard att = bb::bishop_attacks(s, occ ^ pos.pieces(Us, QUEEN));
        int mob = popcount(att & mobilityArea);
        sc.add(BishopMobMg * (mob - 6), BishopMobEg * (mob - 6));
        if (att & kingZone) {
            ++attackers;
            attackWeight += KingAttackWeight[BISHOP] * popcount(att & kingZone);
        }
    }

    // ---- Rooks ----
    b = pos.pieces(Us, ROOK);
    while (b) {
        Square s = pop_lsb(b);
        Bitboard att = bb::rook_attacks(s, occ ^ pos.pieces(Us, ROOK, QUEEN));
        int mob = popcount(att & mobilityArea);
        sc.add(RookMobMg * (mob - 7), RookMobEg * (mob - 7));
        Bitboard fileB = file_bb(file_of(s));
        if (!(fileB & ourPawns)) {
            if (!(fileB & theirPawns))
                sc.add(40, 15);  // open file
            else
                sc.add(18, 8);  // semi-open file
        }
        if (relative_rank(Us, s) == 6 && relative_rank(Us, theirKing) == 7) sc.add(20, 30);
        if (att & kingZone) {
            ++attackers;
            attackWeight += KingAttackWeight[ROOK] * popcount(att & kingZone);
        }
    }

    // ---- Queens ----
    b = pos.pieces(Us, QUEEN);
    while (b) {
        Square s = pop_lsb(b);
        Bitboard att = bb::queen_attacks(s, occ);
        int mob = popcount(att & mobilityArea);
        sc.add(QueenMobMg * (mob - 13), QueenMobEg * (mob - 13));
        if (att & kingZone) {
            ++attackers;
            attackWeight += KingAttackWeight[QUEEN] * popcount(att & kingZone);
        }
    }

    // ---- King safety (our attack on their king) ----
    if (attackers >= 2 && pos.count(Us, QUEEN)) {
        int idx = std::min(15, attackWeight / 20);
        sc.add(SafetyTable[idx], 0);
    }
    attackersCount = attackers;

    // ---- Our king's pawn shield ----
    Square ksq = pos.king_square(Us);
    if (relative_rank(Us, ksq) <= 1) {
        int kf = std::max(1, std::min(6, file_of(ksq)));
        int shieldPenalty = 0;
        for (int f = kf - 1; f <= kf + 1; ++f) {
            Bitboard filePawns = ourPawns & file_bb(f);
            if (!filePawns) {
                shieldPenalty += 25;
                if (!(theirPawns & file_bb(f))) shieldPenalty += 15;  // open file near king
            } else {
                Square closest = Us == WHITE ? lsb(filePawns) : msb(filePawns);
                int rr = relative_rank(Us, closest);
                if (rr > 2) shieldPenalty += 10 * (rr - 2);
            }
        }
        sc.add(-shieldPenalty, 0);
    }

    return sc;
}

}  // namespace

Value evaluate(const Position& pos) {
    static const bool tablesReady = init_tables();  // thread-safe one-time init
    (void)tablesReady;

    Score sc;
    int phase = 0;
    for (int s = 0; s < 64; ++s) {
        Piece p = pos.piece_on(s);
        if (p == NO_PIECE) continue;
        int sign = color_of(p) == WHITE ? 1 : -1;
        sc.add(sign * MgPst[p][s], sign * EgPst[p][s]);
        phase += PhaseInc[type_of(p)];
    }

    int wAtt = 0, bAtt = 0;
    Score w = evaluate_side<WHITE>(pos, wAtt);
    Score b = evaluate_side<BLACK>(pos, bAtt);
    sc.add(w.mg - b.mg, w.eg - b.eg);

    phase = std::min(phase, 24);
    int value = (sc.mg * phase + sc.eg * (24 - phase)) / 24;

    // Scale down drawish endgames: the stronger side without pawns
    // and only a small material edge can't usually win.
    Color strong = value > 0 ? WHITE : BLACK;
    if (!pos.pieces(strong, PAWN)) {
        int strongMat = 0, weakMat = 0;
        for (int pt = KNIGHT; pt <= QUEEN; ++pt) {
            strongMat += pos.count(strong, PieceType(pt)) * EgValue[pt];
            weakMat += pos.count(~strong, PieceType(pt)) * EgValue[pt];
        }
        if (strongMat - weakMat < 400) value /= 8;  // e.g. KN vs K, KR vs KB
    }

    // Mop-up: drive the losing king to the edge in won endgames
    if (phase <= 6 && std::abs(value) > 300) {
        Square loserK = pos.king_square(~strong);
        Square winnerK = pos.king_square(strong);
        int centerDist = std::max(3 - std::min(file_of(loserK), 7 - file_of(loserK)),
                                  3 - std::min(rank_of(loserK), 7 - rank_of(loserK)));
        int bonus = 10 * centerDist + 4 * (14 - bb::Distance[loserK][winnerK] * 2);
        value += strong == WHITE ? bonus : -bonus;
    }

    if (pos.is_insufficient_material()) return VALUE_DRAW;

    value = pos.side_to_move() == WHITE ? value : -value;
    return value + 15;  // tempo
}

}  // namespace chess
