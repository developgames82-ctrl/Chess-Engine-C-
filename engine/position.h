#pragma once

#include <string>
#include <vector>

#include "bitboard.h"
#include "types.h"

namespace chess {

extern const char* const START_FEN;

// Per-ply state that cannot be recovered on undo_move()
struct StateInfo {
    Key key = 0;
    int castling = NO_CASTLING;
    Square epSquare = SQ_NONE;
    int rule50 = 0;
    int pliesFromNull = 0;
    Piece captured = NO_PIECE;
    Move move;
    Bitboard checkers = 0;
    Bitboard blockers[COLOR_NB] = {0, 0};  // pieces (of either color) shielding each king from sliders
};

enum class GameResult { Ongoing, WhiteWins, BlackWins, Draw };

enum class GameStatus {
    Ongoing,
    Checkmate,
    Stalemate,
    FiftyMoveRule,
    ThreefoldRepetition,
    InsufficientMaterial
};

class Position {
public:
    // Must be called once before any Position is used (safe to call repeatedly).
    static void init();

    Position();
    explicit Position(const std::string& fen);

    bool set_fen(const std::string& fen);
    std::string fen() const;

    // Accessors
    Piece piece_on(int s) const { return board[s]; }
    bool empty(int s) const { return board[s] == NO_PIECE; }
    Bitboard pieces() const { return byColor[WHITE] | byColor[BLACK]; }
    Bitboard pieces(Color c) const { return byColor[c]; }
    Bitboard pieces(PieceType pt) const { return byType[pt]; }
    Bitboard pieces(PieceType a, PieceType b) const { return byType[a] | byType[b]; }
    Bitboard pieces(Color c, PieceType pt) const { return byColor[c] & byType[pt]; }
    Bitboard pieces(Color c, PieceType a, PieceType b) const { return byColor[c] & (byType[a] | byType[b]); }
    Square king_square(Color c) const { return lsb(pieces(c, KING)); }
    int count(Color c, PieceType pt) const { return popcount(pieces(c, pt)); }

    Color side_to_move() const { return sideToMove; }
    Square ep_square() const { return st().epSquare; }
    int castling_rights() const { return st().castling; }
    bool can_castle(int cr) const { return st().castling & cr; }
    int rule50() const { return st().rule50; }
    int game_ply() const { return gamePly; }
    int fullmove_number() const { return 1 + gamePly / 2; }
    Key key() const { return st().key; }
    Bitboard checkers() const { return st().checkers; }
    bool in_check() const { return st().checkers != 0; }
    Bitboard blockers_for_king(Color c) const { return st().blockers[c]; }
    Piece captured_piece() const { return st().captured; }
    Move last_move() const { return st().move; }
    const std::vector<Move>& move_history() const { return moves; }
    Key pawn_key() const;  // not incrementally maintained; computed on demand

    // Attacks
    Bitboard attackers_to(int s, Bitboard occ) const;
    Bitboard attackers_to(int s) const { return attackers_to(s, pieces()); }
    bool is_attacked(int s, Color by) const;
    bool is_attacked(int s, Color by, Bitboard occ) const;

    // Move legality
    bool is_legal(Move m) const;         // m must be pseudo-legal
    bool is_pseudo_legal(Move m) const;  // validates an arbitrary move (e.g. from the TT)
    bool is_capture(Move m) const {
        return (!empty(m.to()) && m.flag() != CASTLING) || m.flag() == EN_PASSANT;
    }
    bool is_capture_or_promotion(Move m) const { return is_capture(m) || m.is_promotion(); }
    bool gives_check(Move m);  // makes and unmakes the move

    // Making moves
    void do_move(Move m);
    void undo_move();
    void do_null_move();
    void undo_null_move();

    // Static exchange evaluation: true if the move wins at least `threshold`
    bool see_ge(Move m, int threshold = 0) const;

    // Draw detection
    bool is_repetition(int searchPly) const;  // any repetition since root (or 2-fold before)
    int repetition_count() const;             // occurrences of current position (incl. this one)
    bool is_insufficient_material() const;
    bool has_non_pawn_material(Color c) const {
        return pieces(c) & ~pieces(PAWN) & ~pieces(KING);
    }

    GameStatus status() const;
    GameResult result() const;

    // Move notation
    Move parse_uci(const std::string& s) const;  // returns Move::none() if illegal
    Move parse_san(const std::string& s) const;  // returns Move::none() if illegal/ambiguous
    std::string san(Move m) const;               // m must be legal

    std::string pretty() const;  // ASCII board

private:
    void clear();
    void put_piece(Piece p, int s);
    void remove_piece(int s);
    void move_piece(int from, int to);
    void update_check_info();
    Bitboard slider_blockers(Bitboard sliders, int s) const;
    Key compute_key() const;

    StateInfo& st() { return states.back(); }
    const StateInfo& st() const { return states.back(); }

    Piece board[64];
    Bitboard byType[PIECE_TYPE_NB];
    Bitboard byColor[COLOR_NB];
    Color sideToMove = WHITE;
    int gamePly = 0;
    int castlingMask[64];
    std::vector<StateInfo> states;
    std::vector<Move> moves;
};

}  // namespace chess
