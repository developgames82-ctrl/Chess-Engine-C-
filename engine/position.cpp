#include "position.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>

#include "movegen.h"
#include "zobrist.h"

namespace chess {

const char* const START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

namespace {
const char* PieceChars = " PNBRQK  pnbrqk";
const int SeeValue[PIECE_TYPE_NB] = {0, 100, 320, 330, 500, 950, 20000};
}  // namespace

void Position::init() {
    bb::init();
    zobrist::init();
}

Position::Position() {
    init();
    set_fen(START_FEN);
}

Position::Position(const std::string& fen) {
    init();
    if (!set_fen(fen)) set_fen(START_FEN);
}

void Position::clear() {
    std::fill(std::begin(board), std::end(board), NO_PIECE);
    std::fill(std::begin(byType), std::end(byType), 0);
    std::fill(std::begin(byColor), std::end(byColor), 0);
    sideToMove = WHITE;
    gamePly = 0;
    states.clear();
    states.emplace_back();
    moves.clear();
    for (int s = 0; s < 64; ++s) castlingMask[s] = 0;
    castlingMask[SQ_E1] = WHITE_OO | WHITE_OOO;
    castlingMask[SQ_H1] = WHITE_OO;
    castlingMask[SQ_A1] = WHITE_OOO;
    castlingMask[SQ_E8] = BLACK_OO | BLACK_OOO;
    castlingMask[SQ_H8] = BLACK_OO;
    castlingMask[SQ_A8] = BLACK_OOO;
}

void Position::put_piece(Piece p, int s) {
    board[s] = p;
    byType[type_of(p)] |= square_bb(s);
    byColor[color_of(p)] |= square_bb(s);
}

void Position::remove_piece(int s) {
    Piece p = board[s];
    byType[type_of(p)] ^= square_bb(s);
    byColor[color_of(p)] ^= square_bb(s);
    board[s] = NO_PIECE;
}

void Position::move_piece(int from, int to) {
    Piece p = board[from];
    Bitboard fromTo = square_bb(from) | square_bb(to);
    byType[type_of(p)] ^= fromTo;
    byColor[color_of(p)] ^= fromTo;
    board[from] = NO_PIECE;
    board[to] = p;
}

bool Position::set_fen(const std::string& fenStr) {
    init();
    Position backup = *this;
    clear();
    std::istringstream ss(fenStr);
    std::string placement, side, castling, ep;
    int halfmove = 0, fullmove = 1;
    if (!(ss >> placement >> side)) {
        *this = backup;
        return false;
    }
    if (!(ss >> castling)) castling = "-";
    if (!(ss >> ep)) ep = "-";
    if (!(ss >> halfmove)) halfmove = 0;
    if (!(ss >> fullmove)) fullmove = 1;

    int rank = 7, file = 0;
    for (char c : placement) {
        if (c == '/') {
            if (file != 8) {
                *this = backup;
                return false;
            }
            --rank;
            file = 0;
        } else if (c >= '1' && c <= '8') {
            file += c - '0';
        } else {
            const char* p = std::strchr(PieceChars, c);
            if (!p || c == ' ' || file > 7 || rank < 0) {
                *this = backup;
                return false;
            }
            put_piece(Piece(p - PieceChars), make_square(file, rank));
            ++file;
        }
        if (file > 8) {
            *this = backup;
            return false;
        }
    }
    if (rank != 0 || file != 8 || popcount(pieces(WHITE, KING)) != 1 || popcount(pieces(BLACK, KING)) != 1 ||
        (pieces(PAWN) & (RANK_1_BB | RANK_8_BB))) {
        *this = backup;
        return false;
    }

    if (side == "w")
        sideToMove = WHITE;
    else if (side == "b")
        sideToMove = BLACK;
    else {
        *this = backup;
        return false;
    }

    StateInfo& s = st();
    s.castling = NO_CASTLING;
    for (char c : castling) {
        if (c == 'K' && piece_on(SQ_E1) == W_KING && piece_on(SQ_H1) == W_ROOK) s.castling |= WHITE_OO;
        if (c == 'Q' && piece_on(SQ_E1) == W_KING && piece_on(SQ_A1) == W_ROOK) s.castling |= WHITE_OOO;
        if (c == 'k' && piece_on(SQ_E8) == B_KING && piece_on(SQ_H8) == B_ROOK) s.castling |= BLACK_OO;
        if (c == 'q' && piece_on(SQ_E8) == B_KING && piece_on(SQ_A8) == B_ROOK) s.castling |= BLACK_OOO;
    }

    s.epSquare = SQ_NONE;
    if (ep.size() == 2 && ep[0] >= 'a' && ep[0] <= 'h' && (ep[1] == '3' || ep[1] == '6')) {
        Square eps = make_square(ep[0] - 'a', ep[1] - '1');
        // Only keep the e.p. square if a capture is actually possible
        if (relative_rank(sideToMove, eps) == 5 &&
            (bb::PawnAttacks[~sideToMove][eps] & pieces(sideToMove, PAWN)))
            s.epSquare = eps;
    }

    s.rule50 = std::max(0, halfmove);
    gamePly = std::max(0, 2 * (std::max(1, fullmove) - 1)) + (sideToMove == BLACK);
    s.key = compute_key();
    update_check_info();

    // The side not to move must not be in check
    if (is_attacked(king_square(~sideToMove), sideToMove)) {
        *this = backup;
        return false;
    }
    return true;
}

std::string Position::fen() const {
    std::string f;
    for (int r = 7; r >= 0; --r) {
        int emptyCnt = 0;
        for (int fl = 0; fl < 8; ++fl) {
            Piece p = board[make_square(fl, r)];
            if (p == NO_PIECE) {
                ++emptyCnt;
            } else {
                if (emptyCnt) f += char('0' + emptyCnt);
                emptyCnt = 0;
                f += PieceChars[p];
            }
        }
        if (emptyCnt) f += char('0' + emptyCnt);
        if (r) f += '/';
    }
    f += sideToMove == WHITE ? " w " : " b ";
    int cr = castling_rights();
    if (!cr) f += '-';
    if (cr & WHITE_OO) f += 'K';
    if (cr & WHITE_OOO) f += 'Q';
    if (cr & BLACK_OO) f += 'k';
    if (cr & BLACK_OOO) f += 'q';
    f += ' ';
    f += ep_square() == SQ_NONE ? "-" : square_name(ep_square());
    f += ' ' + std::to_string(rule50()) + ' ' + std::to_string(fullmove_number());
    return f;
}

Key Position::compute_key() const {
    Key k = 0;
    for (int s = 0; s < 64; ++s)
        if (board[s] != NO_PIECE) k ^= zobrist::PieceSquare[board[s]][s];
    k ^= zobrist::Castling[castling_rights()];
    if (ep_square() != SQ_NONE) k ^= zobrist::EnPassantFile[file_of(ep_square())];
    if (sideToMove == BLACK) k ^= zobrist::SideToMove;
    return k;
}

Key Position::pawn_key() const {
    Key k = 0;
    Bitboard b = pieces(PAWN);
    while (b) {
        Square s = pop_lsb(b);
        k ^= zobrist::PieceSquare[board[s]][s];
    }
    return k;
}

Bitboard Position::attackers_to(int s, Bitboard occ) const {
    return (bb::PawnAttacks[BLACK][s] & pieces(WHITE, PAWN)) | (bb::PawnAttacks[WHITE][s] & pieces(BLACK, PAWN)) |
           (bb::KnightAttacks[s] & pieces(KNIGHT)) | (bb::rook_attacks(s, occ) & pieces(ROOK, QUEEN)) |
           (bb::bishop_attacks(s, occ) & pieces(BISHOP, QUEEN)) | (bb::KingAttacks[s] & pieces(KING));
}

bool Position::is_attacked(int s, Color by, Bitboard occ) const {
    return (bb::PawnAttacks[~by][s] & pieces(by, PAWN)) || (bb::KnightAttacks[s] & pieces(by, KNIGHT)) ||
           (bb::KingAttacks[s] & pieces(by, KING)) || (bb::rook_attacks(s, occ) & pieces(by, ROOK, QUEEN)) ||
           (bb::bishop_attacks(s, occ) & pieces(by, BISHOP, QUEEN));
}

bool Position::is_attacked(int s, Color by) const { return is_attacked(s, by, pieces()); }

Bitboard Position::slider_blockers(Bitboard sliders, int s) const {
    Bitboard blockers = 0;
    Bitboard snipers = ((bb::rook_attacks(s, 0) & pieces(QUEEN, ROOK)) |
                        (bb::bishop_attacks(s, 0) & pieces(QUEEN, BISHOP))) &
                       sliders;
    Bitboard occ = pieces() ^ snipers;
    while (snipers) {
        Square sniper = pop_lsb(snipers);
        Bitboard b = bb::Between[s][sniper] & occ;
        if (b && !more_than_one(b)) blockers |= b;
    }
    return blockers;
}

void Position::update_check_info() {
    StateInfo& s = st();
    s.checkers = attackers_to(king_square(sideToMove)) & pieces(~sideToMove);
    s.blockers[WHITE] = slider_blockers(pieces(BLACK), king_square(WHITE));
    s.blockers[BLACK] = slider_blockers(pieces(WHITE), king_square(BLACK));
}

bool Position::is_legal(Move m) const {
    Color us = sideToMove, them = ~us;
    Square from = m.from(), to = m.to();
    Square ksq = king_square(us);

    if (m.flag() == EN_PASSANT) {
        Square capsq = Square(to + (us == WHITE ? -8 : 8));
        Bitboard occ = (pieces() ^ square_bb(from) ^ square_bb(capsq)) | square_bb(to);
        return !(attackers_to(ksq, occ) & pieces(them) & ~square_bb(capsq));
    }

    if (m.flag() == CASTLING) {
        if (in_check()) return false;
        int step = to > from ? 1 : -1;
        for (int s = from + step; s != to + step; s += step)
            if (is_attacked(s, them)) return false;
        return true;
    }

    if (type_of(piece_on(from)) == KING) return !is_attacked(to, them, pieces() ^ square_bb(from));

    Bitboard chk = checkers();
    if (chk) {
        if (more_than_one(chk)) return false;
        Square checker = lsb(chk);
        if (!((bb::Between[ksq][checker] | chk) & square_bb(to))) return false;
    }

    return !(blockers_for_king(us) & square_bb(from)) || (bb::Line[from][to] & square_bb(ksq));
}

bool Position::is_pseudo_legal(Move m) const {
    if (!m || m == Move::null_move()) return false;
    Piece pc = piece_on(m.from());
    if (pc == NO_PIECE || color_of(pc) != sideToMove) return false;
    MoveList list;
    generate_pseudo(*this, list, GEN_ALL);
    return list.contains(m);
}

void Position::do_move(Move m) {
    Color us = sideToMove, them = ~us;
    Square from = m.from(), to = m.to();
    Piece pc = piece_on(from);

    StateInfo prev = st();
    states.emplace_back();
    StateInfo& s = st();
    s.key = prev.key;
    s.castling = prev.castling;
    s.rule50 = prev.rule50 + 1;
    s.pliesFromNull = prev.pliesFromNull + 1;
    s.move = m;
    s.epSquare = SQ_NONE;
    s.captured = NO_PIECE;
    moves.push_back(m);
    ++gamePly;

    Key k = s.key ^ zobrist::SideToMove;
    if (prev.epSquare != SQ_NONE) k ^= zobrist::EnPassantFile[file_of(prev.epSquare)];

    if (m.flag() == CASTLING) {
        bool kingSide = to > from;
        Square rfrom = kingSide ? Square(from + 3) : Square(from - 4);
        Square rto = kingSide ? Square(from + 1) : Square(from - 1);
        Piece rook = piece_on(rfrom);
        move_piece(from, to);
        move_piece(rfrom, rto);
        k ^= zobrist::PieceSquare[pc][from] ^ zobrist::PieceSquare[pc][to];
        k ^= zobrist::PieceSquare[rook][rfrom] ^ zobrist::PieceSquare[rook][rto];
    } else {
        Square capsq = to;
        if (m.flag() == EN_PASSANT) capsq = Square(to + (us == WHITE ? -8 : 8));
        Piece captured = piece_on(capsq);
        if (captured != NO_PIECE) {
            remove_piece(capsq);
            k ^= zobrist::PieceSquare[captured][capsq];
            s.captured = captured;
            s.rule50 = 0;
        }
        move_piece(from, to);
        k ^= zobrist::PieceSquare[pc][from] ^ zobrist::PieceSquare[pc][to];

        if (type_of(pc) == PAWN) {
            s.rule50 = 0;
            if ((to ^ from) == 16 && (bb::PawnAttacks[us][from + (us == WHITE ? 8 : -8)] & pieces(them, PAWN))) {
                s.epSquare = Square(from + (us == WHITE ? 8 : -8));
                k ^= zobrist::EnPassantFile[file_of(s.epSquare)];
            } else if (m.is_promotion()) {
                Piece promo = make_piece(us, m.promotion());
                remove_piece(to);
                put_piece(promo, to);
                k ^= zobrist::PieceSquare[pc][to] ^ zobrist::PieceSquare[promo][to];
            }
        }
    }

    int newCastling = s.castling & ~(castlingMask[from] | castlingMask[to]);
    if (newCastling != s.castling) {
        k ^= zobrist::Castling[s.castling] ^ zobrist::Castling[newCastling];
        s.castling = newCastling;
    }

    s.key = k;
    sideToMove = them;
    update_check_info();
}

void Position::undo_move() {
    if (states.size() <= 1 || moves.empty()) return;
    sideToMove = ~sideToMove;
    Color us = sideToMove;
    const StateInfo& s = st();
    Move m = s.move;
    Square from = m.from(), to = m.to();

    if (m.flag() == CASTLING) {
        bool kingSide = to > from;
        Square rfrom = kingSide ? Square(from + 3) : Square(from - 4);
        Square rto = kingSide ? Square(from + 1) : Square(from - 1);
        move_piece(to, from);
        move_piece(rto, rfrom);
    } else {
        if (m.is_promotion()) {
            remove_piece(to);
            put_piece(make_piece(us, PAWN), to);
        }
        move_piece(to, from);
        if (s.captured != NO_PIECE) {
            Square capsq = to;
            if (m.flag() == EN_PASSANT) capsq = Square(to + (us == WHITE ? -8 : 8));
            put_piece(s.captured, capsq);
        }
    }
    states.pop_back();
    moves.pop_back();
    --gamePly;
}

void Position::do_null_move() {
    StateInfo prev = st();
    states.emplace_back();
    StateInfo& s = st();
    s = prev;
    s.move = Move::null_move();
    s.captured = NO_PIECE;
    s.rule50 = prev.rule50 + 1;
    s.pliesFromNull = 0;
    if (s.epSquare != SQ_NONE) {
        s.key ^= zobrist::EnPassantFile[file_of(s.epSquare)];
        s.epSquare = SQ_NONE;
    }
    s.key ^= zobrist::SideToMove;
    moves.push_back(Move::null_move());
    ++gamePly;
    sideToMove = ~sideToMove;
    update_check_info();
}

void Position::undo_null_move() {
    states.pop_back();
    moves.pop_back();
    --gamePly;
    sideToMove = ~sideToMove;
}

bool Position::gives_check(Move m) {
    do_move(m);
    bool chk = in_check();
    undo_move();
    return chk;
}

bool Position::see_ge(Move m, int threshold) const {
    if (m.flag() != NORMAL) return 0 >= threshold;

    Square from = m.from(), to = m.to();
    int swap = SeeValue[type_of(piece_on(to))] - threshold;
    if (swap < 0) return false;
    swap = SeeValue[type_of(piece_on(from))] - swap;
    if (swap <= 0) return true;

    Bitboard occ = pieces() ^ square_bb(from) ^ square_bb(to);
    Color stm = sideToMove;
    Bitboard attackers = attackers_to(to, occ);
    int res = 1;

    while (true) {
        stm = ~stm;
        attackers &= occ;
        Bitboard stmAttackers = attackers & pieces(stm);
        if (!stmAttackers) break;
        res ^= 1;

        Bitboard b;
        if ((b = stmAttackers & pieces(PAWN))) {
            if ((swap = SeeValue[PAWN] - swap) < res) break;
            occ ^= square_bb(lsb(b));
            attackers |= bb::bishop_attacks(to, occ) & pieces(BISHOP, QUEEN);
        } else if ((b = stmAttackers & pieces(KNIGHT))) {
            if ((swap = SeeValue[KNIGHT] - swap) < res) break;
            occ ^= square_bb(lsb(b));
        } else if ((b = stmAttackers & pieces(BISHOP))) {
            if ((swap = SeeValue[BISHOP] - swap) < res) break;
            occ ^= square_bb(lsb(b));
            attackers |= bb::bishop_attacks(to, occ) & pieces(BISHOP, QUEEN);
        } else if ((b = stmAttackers & pieces(ROOK))) {
            if ((swap = SeeValue[ROOK] - swap) < res) break;
            occ ^= square_bb(lsb(b));
            attackers |= bb::rook_attacks(to, occ) & pieces(ROOK, QUEEN);
        } else if ((b = stmAttackers & pieces(QUEEN))) {
            if ((swap = SeeValue[QUEEN] - swap) < res) break;
            occ ^= square_bb(lsb(b));
            attackers |= (bb::bishop_attacks(to, occ) & pieces(BISHOP, QUEEN)) |
                         (bb::rook_attacks(to, occ) & pieces(ROOK, QUEEN));
        } else {
            // King: can only capture if the opponent has no more attackers
            return (attackers & ~pieces(stm)) ? res ^ 1 : res;
        }
    }
    return bool(res);
}

bool Position::is_repetition(int searchPly) const {
    int n = int(states.size()) - 1;
    int end = std::min(st().rule50, st().pliesFromNull);
    int count = 0;
    for (int i = 4; i <= end && n - i >= 0; i += 2) {
        if (states[n - i].key == st().key) {
            if (i <= searchPly) return true;  // repetition inside the search tree
            if (++count >= 2) return true;    // threefold including game history
        }
    }
    return false;
}

int Position::repetition_count() const {
    int n = int(states.size()) - 1;
    int end = std::min(st().rule50, st().pliesFromNull);
    int count = 1;
    for (int i = 4; i <= end && n - i >= 0; i += 2)
        if (states[n - i].key == st().key) ++count;
    return count;
}

bool Position::is_insufficient_material() const {
    if (pieces(PAWN) || pieces(ROOK) || pieces(QUEEN)) return false;
    int minors = popcount(pieces(KNIGHT) | pieces(BISHOP));
    if (minors <= 1) return true;  // K vs K, K+minor vs K
    // Only bishops, all on the same square color
    if (!pieces(KNIGHT)) {
        constexpr Bitboard DarkSquares = 0xAA55AA55AA55AA55ULL;
        Bitboard bishops = pieces(BISHOP);
        if (!(bishops & DarkSquares) || !(bishops & ~DarkSquares)) return true;
    }
    return false;
}

GameStatus Position::status() const {
    MoveList list;
    generate_legal(*this, list);
    if (list.empty()) return in_check() ? GameStatus::Checkmate : GameStatus::Stalemate;
    if (is_insufficient_material()) return GameStatus::InsufficientMaterial;
    if (rule50() >= 100) return GameStatus::FiftyMoveRule;
    if (repetition_count() >= 3) return GameStatus::ThreefoldRepetition;
    return GameStatus::Ongoing;
}

GameResult Position::result() const {
    switch (status()) {
        case GameStatus::Ongoing: return GameResult::Ongoing;
        case GameStatus::Checkmate: return sideToMove == WHITE ? GameResult::BlackWins : GameResult::WhiteWins;
        default: return GameResult::Draw;
    }
}

Move Position::parse_uci(const std::string& str) const {
    MoveList list;
    generate_legal(*this, list);
    std::string s = str;
    for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (const auto& em : list)
        if (em.move.uci() == s) return em.move;
    return Move::none();
}

std::string Position::san(Move m) const {
    if (!m) return "--";
    std::string s;
    Square from = m.from(), to = m.to();
    PieceType pt = type_of(piece_on(from));

    if (m.flag() == CASTLING) {
        s = to > from ? "O-O" : "O-O-O";
    } else {
        if (pt != PAWN) {
            s += " PNBRQK"[pt];
            // Disambiguation
            MoveList list;
            generate_legal(*this, list);
            bool ambiguous = false, sameFile = false, sameRank = false;
            for (const auto& em : list) {
                Move o = em.move;
                if (o == m || o.to() != to || o.from() == from) continue;
                if (type_of(piece_on(o.from())) != pt) continue;
                ambiguous = true;
                if (file_of(o.from()) == file_of(from)) sameFile = true;
                if (rank_of(o.from()) == rank_of(from)) sameRank = true;
            }
            if (ambiguous) {
                if (!sameFile)
                    s += char('a' + file_of(from));
                else if (!sameRank)
                    s += char('1' + rank_of(from));
                else
                    s += square_name(from);
            }
        }
        if (is_capture(m)) {
            if (pt == PAWN) s += char('a' + file_of(from));
            s += 'x';
        }
        s += square_name(to);
        if (m.is_promotion()) {
            s += '=';
            s += " PNBRQK"[m.promotion()];
        }
    }

    Position copy = *this;
    copy.do_move(m);
    if (copy.in_check()) {
        MoveList replies;
        generate_legal(copy, replies);
        s += replies.empty() ? '#' : '+';
    }
    return s;
}

Move Position::parse_san(const std::string& input) const {
    std::string s;
    for (char c : input)
        if (!std::strchr("+#!?", c)) s += c;
    // strip trailing annotations like "e.p."
    if (s.size() > 4 && s.substr(s.size() - 4) == "e.p.") s = s.substr(0, s.size() - 4);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    if (s.empty()) return Move::none();

    MoveList list;
    generate_legal(*this, list);

    if (s == "O-O" || s == "0-0" || s == "O-O-O" || s == "0-0-0") {
        bool kingSide = s.size() == 3;
        for (const auto& em : list)
            if (em.move.flag() == CASTLING && ((em.move.to() > em.move.from()) == kingSide)) return em.move;
        return Move::none();
    }

    // Maybe it's in UCI form already
    Move u = parse_uci(s);
    if (u) return u;

    PieceType pt = PAWN;
    size_t i = 0;
    if (std::strchr("NBRQK", s[0])) {
        pt = PieceType(std::strchr(" PNBRQK", s[0]) - " PNBRQK");
        i = 1;
    }
    PieceType promo = NO_PIECE_TYPE;
    size_t eq = s.find('=');
    if (eq != std::string::npos && eq + 1 < s.size()) {
        const char* p = std::strchr(" PNBRQK", std::toupper(static_cast<unsigned char>(s[eq + 1])));
        if (p) promo = PieceType(p - " PNBRQK");
        s = s.substr(0, eq);
    } else if (pt == PAWN && s.size() >= 3 && std::strchr("NBRQnbrq", s.back()) &&
               (s[s.size() - 2] == '8' || s[s.size() - 2] == '1')) {
        promo = PieceType(std::strchr(" PNBRQK", std::toupper(static_cast<unsigned char>(s.back()))) - " PNBRQK");
        s.pop_back();
    }

    // Collect remaining: [file][rank][x]target
    std::string rest;
    for (size_t j = i; j < s.size(); ++j)
        if (s[j] != 'x' && s[j] != ':' && s[j] != '-') rest += s[j];
    if (rest.size() < 2) return Move::none();
    std::string target = rest.substr(rest.size() - 2);
    std::string disamb = rest.substr(0, rest.size() - 2);
    if (target[0] < 'a' || target[0] > 'h' || target[1] < '1' || target[1] > '8') return Move::none();
    Square to = make_square(target[0] - 'a', target[1] - '1');
    int dFile = -1, dRank = -1;
    for (char c : disamb) {
        if (c >= 'a' && c <= 'h')
            dFile = c - 'a';
        else if (c >= '1' && c <= '8')
            dRank = c - '1';
        else
            return Move::none();
    }

    Move found = Move::none();
    int matches = 0;
    for (const auto& em : list) {
        Move m = em.move;
        if (m.to() != to || m.flag() == CASTLING) continue;
        if (type_of(piece_on(m.from())) != pt) continue;
        if (dFile >= 0 && file_of(m.from()) != dFile) continue;
        if (dRank >= 0 && rank_of(m.from()) != dRank) continue;
        if (m.is_promotion()) {
            if (m.promotion() != (promo == NO_PIECE_TYPE ? QUEEN : promo)) continue;
        } else if (promo != NO_PIECE_TYPE) {
            continue;
        }
        found = m;
        ++matches;
    }
    return matches == 1 ? found : Move::none();
}

std::string Position::pretty() const {
    std::ostringstream os;
    os << "  +---+---+---+---+---+---+---+---+\n";
    for (int r = 7; r >= 0; --r) {
        os << (r + 1) << " ";
        for (int f = 0; f < 8; ++f) os << "| " << PieceChars[board[make_square(f, r)]] << " ";
        os << "|\n  +---+---+---+---+---+---+---+---+\n";
    }
    os << "    a   b   c   d   e   f   g   h\n\nFen: " << fen() << "\nKey: " << std::hex << key() << std::dec
       << "\n";
    return os.str();
}

}  // namespace chess
