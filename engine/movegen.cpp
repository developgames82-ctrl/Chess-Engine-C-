#include "movegen.h"

namespace chess {

namespace {

void add_promotions(MoveList& list, int from, int to) {
    list.add(Move(from, to, PROMOTION, QUEEN));
    list.add(Move(from, to, PROMOTION, ROOK));
    list.add(Move(from, to, PROMOTION, BISHOP));
    list.add(Move(from, to, PROMOTION, KNIGHT));
}

template <Color Us>
void generate_pawn_moves(const Position& pos, MoveList& list, GenType type) {
    constexpr Color Them = Us == WHITE ? BLACK : WHITE;
    constexpr int Up = Us == WHITE ? 8 : -8;
    constexpr int UpLeft = Us == WHITE ? 7 : -9;
    constexpr int UpRight = Us == WHITE ? 9 : -7;
    constexpr Bitboard Rank7 = Us == WHITE ? RANK_7_BB : RANK_2_BB;
    constexpr Bitboard Rank3 = Us == WHITE ? RANK_3_BB : RANK_6_BB;

    const Bitboard empty = ~pos.pieces();
    const Bitboard enemies = pos.pieces(Them);
    const Bitboard pawns = pos.pieces(Us, PAWN);
    const Bitboard pawnsOn7 = pawns & Rank7;
    const Bitboard pawnsNotOn7 = pawns & ~Rank7;

    // Quiet pushes
    if (type == GEN_ALL) {
        Bitboard b1 = shift<Up>(pawnsNotOn7) & empty;
        Bitboard b2 = shift<Up>(b1 & Rank3) & empty;
        while (b1) {
            Square to = pop_lsb(b1);
            list.add(Move(to - Up, to));
        }
        while (b2) {
            Square to = pop_lsb(b2);
            list.add(Move(to - Up - Up, to));
        }
    }

    // Promotions (all of them are generated in both modes)
    if (pawnsOn7) {
        Bitboard b1 = shift<UpLeft>(pawnsOn7) & enemies;
        Bitboard b2 = shift<UpRight>(pawnsOn7) & enemies;
        Bitboard b3 = shift<Up>(pawnsOn7) & empty;
        while (b1) {
            Square to = pop_lsb(b1);
            add_promotions(list, to - UpLeft, to);
        }
        while (b2) {
            Square to = pop_lsb(b2);
            add_promotions(list, to - UpRight, to);
        }
        while (b3) {
            Square to = pop_lsb(b3);
            add_promotions(list, to - Up, to);
        }
    }

    // Captures
    Bitboard b1 = shift<UpLeft>(pawnsNotOn7) & enemies;
    Bitboard b2 = shift<UpRight>(pawnsNotOn7) & enemies;
    while (b1) {
        Square to = pop_lsb(b1);
        list.add(Move(to - UpLeft, to));
    }
    while (b2) {
        Square to = pop_lsb(b2);
        list.add(Move(to - UpRight, to));
    }

    if (pos.ep_square() != SQ_NONE) {
        Bitboard b = pawnsNotOn7 & bb::PawnAttacks[Them][pos.ep_square()];
        while (b) list.add(Move(pop_lsb(b), pos.ep_square(), EN_PASSANT));
    }
}

void generate_piece_moves(const Position& pos, MoveList& list, PieceType pt, Bitboard target) {
    Color us = pos.side_to_move();
    Bitboard pcs = pos.pieces(us, pt);
    Bitboard occ = pos.pieces();
    while (pcs) {
        Square from = pop_lsb(pcs);
        Bitboard b = bb::attacks(pt, from, occ) & target;
        while (b) list.add(Move(from, pop_lsb(b)));
    }
}

void generate_castling(const Position& pos, MoveList& list) {
    Color us = pos.side_to_move();
    if (pos.in_check()) return;
    Bitboard occ = pos.pieces();
    if (us == WHITE) {
        if (pos.can_castle(WHITE_OO) && !(occ & (square_bb(SQ_F1) | square_bb(SQ_G1))))
            list.add(Move(SQ_E1, SQ_G1, CASTLING));
        if (pos.can_castle(WHITE_OOO) &&
            !(occ & (square_bb(SQ_B1) | square_bb(SQ_C1) | square_bb(SQ_D1))))
            list.add(Move(SQ_E1, SQ_C1, CASTLING));
    } else {
        if (pos.can_castle(BLACK_OO) && !(occ & (square_bb(SQ_F8) | square_bb(SQ_G8))))
            list.add(Move(SQ_E8, SQ_G8, CASTLING));
        if (pos.can_castle(BLACK_OOO) &&
            !(occ & (square_bb(SQ_B8) | square_bb(SQ_C8) | square_bb(SQ_D8))))
            list.add(Move(SQ_E8, SQ_C8, CASTLING));
    }
}

}  // namespace

void generate_pseudo(const Position& pos, MoveList& list, GenType type) {
    Color us = pos.side_to_move();
    Bitboard target = type == GEN_CAPTURES ? pos.pieces(~us) : ~pos.pieces(us);

    if (us == WHITE)
        generate_pawn_moves<WHITE>(pos, list, type);
    else
        generate_pawn_moves<BLACK>(pos, list, type);

    for (PieceType pt : {KNIGHT, BISHOP, ROOK, QUEEN, KING}) generate_piece_moves(pos, list, pt, target);

    if (type == GEN_ALL) generate_castling(pos, list);
}

void generate_legal(const Position& pos, MoveList& list, GenType type) {
    list.clear();
    generate_pseudo(pos, list, type);
    for (int i = 0; i < list.size();) {
        if (!pos.is_legal(list[i].move))
            list.remove_at(i);
        else
            ++i;
    }
}

}  // namespace chess
