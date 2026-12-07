// Self-contained test suite (no external framework needed).

#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "bot.h"
#include "movegen.h"
#include "openings.h"
#include "perft.h"
#include "pgn.h"
#include "position.h"
#include "rating.h"
#include "review.h"
#include "search.h"

#include <random>
#include <set>
#include <sstream>

using namespace chess;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        ++checks;                                                                         \
        if (!(cond)) {                                                                    \
            ++failures;                                                                   \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond << "\n"; \
        }                                                                                 \
    } while (0)

#define CHECK_EQ(a, b)                                                                                \
    do {                                                                                              \
        ++checks;                                                                                     \
        auto va = (a);                                                                                \
        auto vb = (b);                                                                                \
        if (!(va == vb)) {                                                                            \
            ++failures;                                                                               \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK_EQ failed: " #a " == " #b << " (" << va \
                      << " vs " << vb << ")\n";                                                       \
        }                                                                                             \
    } while (0)

void test_perft() {
    struct Case {
        const char* fen;
        int depth;
        uint64_t nodes;
    };
    // Reference counts from the Chess Programming Wiki
    const Case cases[] = {
        {START_FEN, 1, 20},
        {START_FEN, 2, 400},
        {START_FEN, 3, 8902},
        {START_FEN, 4, 197281},
        {START_FEN, 5, 4865609},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 3, 97862},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 6, 11030083},
        {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333},
        {"r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1", 4, 422333},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487},
        {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594},
    };
    for (const auto& c : cases) {
        Position pos(c.fen);
        std::string before = pos.fen();
        Key keyBefore = pos.key();
        CHECK_EQ(perft(pos, c.depth), c.nodes);
        CHECK_EQ(pos.fen(), before);  // make/unmake restores everything
        CHECK_EQ(pos.key(), keyBefore);
    }
}

void test_fen() {
    const char* fens[] = {
        START_FEN,
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "rnbqkbnr/ppp1p1pp/8/3pPp2/8/8/PPPP1PPP/RNBQKBNR w KQkq f6 0 3",
        "8/8/8/8/8/8/8/K6k b - - 42 99",
    };
    for (auto f : fens) {
        Position pos(f);
        CHECK_EQ(pos.fen(), std::string(f));
    }
    Position pos;
    CHECK(!pos.set_fen("not a fen"));
    CHECK(!pos.set_fen("8/8/8/8/8/8/8/8 w - - 0 1"));  // no kings
    CHECK(!pos.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR x KQkq - 0 1"));
    CHECK_EQ(pos.fen(), std::string(START_FEN));  // failed set_fen keeps the old position

    // Irrelevant en-passant squares are dropped (keeps hashing consistent)
    Position p2("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1");
    CHECK_EQ(p2.ep_square(), SQ_NONE);
}

void test_hash_consistency() {
    // Incremental keys must match keys computed from scratch via FEN
    Position pos;
    const char* moves[] = {"e2e4", "d7d5", "e4e5", "f7f5", "e5f6", "g8f6", "g1f3", "b8c6",
                           "f1b5", "c8d7", "e1g1", "e7e6", "f1e1", "d8e7", "d2d3", "e8c8"};
    for (auto ms : moves) {
        Move m = pos.parse_uci(ms);
        CHECK(m);
        if (!m) return;
        pos.do_move(m);
        Position fresh(pos.fen());
        CHECK_EQ(pos.key(), fresh.key());
    }
}

void test_san() {
    Position pos("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
    MoveList list;
    generate_legal(pos, list);
    for (const auto& em : list) {
        std::string s = pos.san(em.move);
        CHECK(pos.parse_san(s) == em.move);
    }
    Position p2;
    CHECK_EQ(p2.san(p2.parse_uci("g1f3")), std::string("Nf3"));
    CHECK_EQ(p2.san(p2.parse_uci("e2e4")), std::string("e4"));

    // Disambiguation
    Position p3a("4k3/8/8/8/8/8/8/R4RK1 w - - 0 1");
    CHECK_EQ(p3a.san(p3a.parse_uci("a1d1")), std::string("Rad1"));
    Position p3b("4k3/8/8/R7/8/8/8/R5K1 w - - 0 1");
    CHECK_EQ(p3b.san(p3b.parse_uci("a1a3")), std::string("R1a3"));
    Position p3("4k3/8/8/8/8/8/8/R3K2R w KQ - 0 1");
    CHECK_EQ(p3.san(p3.parse_uci("e1g1")), std::string("O-O"));
    CHECK_EQ(p3.san(p3.parse_uci("e1c1")), std::string("O-O-O"));

    // Promotion with check and mate notation
    Position p4("8/P6k/8/8/8/8/8/K7 w - - 0 1");
    CHECK_EQ(p4.san(p4.parse_uci("a7a8q")), std::string("a8=Q"));
    Position p5("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1");
    CHECK_EQ(p5.san(p5.parse_uci("d1d8")), std::string("Rd8#"));
    CHECK(p5.parse_san("Rd8#") == p5.parse_uci("d1d8"));
}

void test_game_status() {
    // Fool's mate
    Position pos;
    for (auto s : {"f2f3", "e7e5", "g2g4", "d8h4"}) pos.do_move(pos.parse_uci(s));
    CHECK(pos.status() == GameStatus::Checkmate);
    CHECK(pos.result() == GameResult::BlackWins);

    Position stale("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
    CHECK(stale.status() == GameStatus::Stalemate);

    Position kk("8/8/4k3/8/8/3K4/8/8 w - - 0 1");
    CHECK(kk.status() == GameStatus::InsufficientMaterial);
    Position kbk("8/8/4k3/8/8/3KB3/8/8 w - - 0 1");
    CHECK(kbk.status() == GameStatus::InsufficientMaterial);
    Position krk("8/8/2k5/8/8/3KR3/8/8 w - - 0 1");
    CHECK(krk.status() == GameStatus::Ongoing);

    Position fifty("8/8/2k5/8/8/3KR3/8/8 w - - 100 80");
    CHECK(fifty.status() == GameStatus::FiftyMoveRule);

    // Threefold repetition by shuffling knights
    Position rep;
    for (int i = 0; i < 2; ++i)
        for (auto s : {"g1f3", "g8f6", "f3g1", "f6g8"}) rep.do_move(rep.parse_uci(s));
    CHECK_EQ(rep.repetition_count(), 3);
    CHECK(rep.status() == GameStatus::ThreefoldRepetition);
}

void test_rules() {
    // En passant that would expose the king is illegal
    Position pos("8/8/8/K2pP2r/8/8/8/7k w - d6 0 1");
    CHECK(!pos.parse_uci("e5d6"));
    // Castling through check is illegal
    Position c("4k3/8/8/8/8/8/5r2/R3K2R w KQ - 0 1");
    CHECK(!c.parse_uci("e1g1"));
    CHECK(c.parse_uci("e1c1"));
    // Castling rights are lost when the rook is captured
    Position r("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    r.do_move(r.parse_uci("a1a8"));
    CHECK_EQ(r.castling_rights(), int(WHITE_OO | BLACK_OO));
    // Under-promotion
    Position p("8/P6k/8/8/8/8/8/K7 w - - 0 1");
    Move m = p.parse_uci("a7a8n");
    CHECK(m);
    p.do_move(m);
    CHECK(p.piece_on(SQ_A8) == W_KNIGHT);
    p.undo_move();
    CHECK(p.piece_on(SQ_A7) == W_PAWN);
}

void test_see() {
    // Pawn takes defended knight: good
    Position p1("4k3/8/3p4/4n3/3P4/8/8/4K3 w - - 0 1");
    CHECK(p1.see_ge(p1.parse_uci("d4e5"), 0));
    // Queen takes pawn defended by pawn: bad
    Position p3("4k3/8/3p4/4p3/8/8/4Q3/4K3 w - - 0 1");
    CHECK(!p3.see_ge(p3.parse_uci("e2e5"), 0));
}

void test_search() {
    struct Puzzle {
        const char* fen;
        const char* best;
        int depth;
    };
    const Puzzle puzzles[] = {
        {"6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", "d1d8", 4},                         // back rank mate
        {"r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4", "h5f7", 4},  // scholar's mate
        {"kbK5/pp6/1P6/8/8/8/8/R7 w - - 0 1", "a1a6", 12},                              // mate in 2 (zugzwang)
        {"r5rk/5p1p/5R2/4B3/8/8/7P/7K w - - 0 1", "f6a6", 8},                           // mate in 3 (discovered)
    };
    Search search;
    for (const auto& pz : puzzles) {
        Position pos(pz.fen);
        SearchLimits limits;
        limits.depth = pz.depth;
        search.new_game();
        SearchResult r = search.go(pos, limits);
        if (r.bestMove.uci() != pz.best)
            std::cerr << "  puzzle " << pz.fen << " got " << r.bestMove.uci() << " (" << score_to_uci(r.score)
                      << ")\n";
        CHECK_EQ(r.bestMove.uci(), std::string(pz.best));
        CHECK(r.score >= VALUE_MATE_IN_MAX_PLY);
    }

    // Wins a hanging queen
    Position q("4k3/8/8/3q4/8/8/8/3RK3 w - - 0 1");
    SearchLimits l;
    l.depth = 6;
    CHECK_EQ(search.go(q, l).bestMove.uci(), std::string("d1d5"));

    // Stalemate / no moves
    Position stale("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
    CHECK(!search.go(stale, l).bestMove);

    // Time-limited search returns a legal move in time
    Position start;
    SearchLimits t;
    t.movetime = 200;
    auto t0 = std::chrono::steady_clock::now();
    Move m = search.go(start, t).bestMove;
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    CHECK(start.parse_uci(m.uci()) == m);
    CHECK(ms < 400);
}

void test_pgn() {
    const std::string text =
        "[Event \"Test\"]\n[White \"A\"]\n[Black \"B\"]\n[Result \"1-0\"]\n\n"
        "1. e4 e5 2. Nf3 {a comment} Nc6 3. Bb5 a6 (3... Nf6 4. O-O) 4. Ba4 Nf6 5. O-O $1 Be7 1-0\n";
    PgnGame g;
    std::string err;
    CHECK(read_pgn(text, g, &err));
    CHECK_EQ(g.moves.size(), size_t(10));
    CHECK_EQ(g.tag("White"), std::string("A"));
    CHECK_EQ(g.result, std::string("1-0"));

    std::string out = write_pgn(g);
    PgnGame g2;
    CHECK(read_pgn(out, g2, &err));
    CHECK(g2.moves == g.moves);

    PgnGame bad;
    CHECK(!read_pgn("1. e4 e5 2. Ke3", bad, &err));
}

void test_selfplay() {
    // Engine vs engine at low depth must always play legal moves and terminate
    Search search;
    Position pos;
    SearchLimits l;
    l.depth = 4;
    int plies = 0;
    while (pos.status() == GameStatus::Ongoing && plies < 300) {
        Move m = search.go(pos, l).bestMove;
        CHECK(pos.parse_uci(m.uci()) == m);
        if (!m) break;
        pos.do_move(m);
        ++plies;
    }
    CHECK(plies > 0);
}


void test_multipv() {
    Search search;
    Position pos;
    SearchLimits l;
    l.depth = 6;
    l.multiPV = 4;
    SearchResult r = search.go(pos, l);
    CHECK_EQ(r.lines.size(), size_t(4));
    std::set<uint16_t> distinct;
    for (size_t i = 0; i < r.lines.size(); ++i) {
        distinct.insert(r.lines[i].move.raw());
        CHECK(pos.parse_uci(r.lines[i].move.uci()) == r.lines[i].move);
        if (i) CHECK(r.lines[i - 1].score >= r.lines[i].score);
    }
    CHECK_EQ(distinct.size(), size_t(4));
    CHECK(r.bestMove == r.lines[0].move);

    // More lines than legal moves
    Position few("7k/8/8/8/8/8/8/K7 w - - 0 1");
    l.multiPV = 50;
    CHECK_EQ(search.go(few, l).lines.size(), size_t(3));

    // The mate stays on top with MultiPV
    Position mate("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1");
    l.multiPV = 3;
    SearchResult rm = search.go(mate, l);
    CHECK_EQ(rm.lines[0].move.uci(), std::string("d1d8"));
    CHECK(rm.lines[0].score >= VALUE_MATE_IN_MAX_PLY);
    CHECK(rm.lines[1].score < VALUE_MATE_IN_MAX_PLY);
}

void test_openings() {
    for (const auto& o : opening_table()) {
        Position p;
        std::istringstream ss(o.moves);
        std::string san;
        while (ss >> san) {
            Move m = p.parse_san(san);
            if (!m) std::cerr << "  bad opening line: " << o.name << " at " << san << "\n";
            CHECK(m);
            if (!m) break;
            p.do_move(m);
        }
    }
    auto play = [](const std::string& line) {
        std::vector<Move> v;
        Position p;
        std::istringstream ss(line);
        std::string san;
        while (ss >> san) {
            Move m = p.parse_san(san);
            v.push_back(m);
            p.do_move(m);
        }
        return v;
    };
    Position start;
    const Opening* o = identify_opening(start, play("e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 a6"));
    CHECK(o && std::string(o->name) == "Sicilian Defense: Najdorf Variation");
    // Transposition: QGD reached via 1.c4
    o = identify_opening(start, play("c4 e6 d4 d5"));
    CHECK(o && std::string(o->name) == "Queen's Gambit Declined");
    // Out of book keeps the last name
    o = identify_opening(start, play("e4 e5 Nf3 Nc6 Bc4 h6 a3"));
    CHECK(o && std::string(o->name) == "Italian Game");
    CHECK(is_book_position(start, play("e4 e5 Nf3 Nc6")));
    CHECK(!is_book_position(start, play("e4 e5 Nf3 Nc6 Bc4 h6")));
    CHECK(!book_moves(start).empty());
    CHECK(!identify_opening(Position("8/8/8/8/8/8/8/K6k w - - 0 1"), {}));
}

void test_bots() {
    std::set<std::string> ids;
    for (const auto& b : all_bots()) {
        CHECK(ids.insert(b.id).second);
        CHECK(!b.name.empty());
        CHECK(find_bot(b.id) == &b);
        for (const auto* rep : {&b.repertoireWhite, &b.repertoireBlack})
            for (const auto& line : *rep) {
                Position p;
                std::istringstream ss(line);
                std::string san;
                while (ss >> san) {
                    Move m = p.parse_san(san);
                    if (!m) std::cerr << "  bad repertoire line for " << b.name << ": " << line << "\n";
                    CHECK(m);
                    if (!m) break;
                    p.do_move(m);
                }
            }
    }
    CHECK(all_bots().size() >= 15);

    // Skill gets stronger with rating
    BotSkill prev = skill_for_elo(100);
    for (int elo = 200; elo <= 3200; elo += 100) {
        BotSkill s = skill_for_elo(elo);
        CHECK(s.temperature <= prev.temperature);
        CHECK(s.blunderChance <= prev.blunderChance);
        prev = s;
    }
    CHECK_EQ(skill_for_elo(3000).temperature, 0.0);

    // Every bot plays legal moves in a few positions
    std::mt19937 rng(12345);
    Search search;
    const char* fens[] = {START_FEN, "r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4",
                          "8/5k2/8/3K4/8/8/4P3/8 w - - 0 1"};
    for (const auto& b : all_bots()) {
        if (b.elo > 2200) continue;  // time based: covered below
        for (const char* fen : fens) {
            Position p(fen);
            std::vector<Move> none;
            BotDecision d = choose_bot_move(b, search, p, rng, &none);
            CHECK(p.parse_uci(d.move.uci()) == d.move);
        }
    }

    // The strongest bot finds the mate; book moves come from the repertoire
    const BotProfile* titan = find_bot("titan");
    CHECK(titan);
    BotProfile fastTitan = *titan;
    fastTitan.elo = 2200;  // depth based, so the test is quick
    fastTitan.style = BotStyle();
    Position mate("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1");
    CHECK_EQ(choose_bot_move(fastTitan, search, mate, rng).move.uci(), std::string("d1d8"));

    const BotProfile* bongo = find_bot("bongo");
    CHECK(bongo);
    Position s;
    std::vector<Move> game = {s.parse_san("e4")};
    s.do_move(game[0]);
    Move e5 = s.parse_san("e5");
    game.push_back(e5);
    s.do_move(e5);
    BotDecision d = choose_bot_move(*bongo, search, s, rng, &game);
    CHECK(d.source == BotMoveSource::Book);
    CHECK_EQ(d.move.uci(), std::string("e1e2"));

    // A strong bot beats a beginner
    const BotProfile* pip = find_bot("pip");
    const BotProfile* amara = find_bot("amara");
    CHECK(pip && amara);
    int strongPoints = 0;
    for (int g = 0; g < 2; ++g) {
        Position p;
        std::vector<Move> moves;
        const BotProfile* white = g == 0 ? amara : pip;
        const BotProfile* black = g == 0 ? pip : amara;
        while (p.status() == GameStatus::Ongoing && moves.size() < 300) {
            const BotProfile* b = p.side_to_move() == WHITE ? white : black;
            Move m = choose_bot_move(*b, search, p, rng, &moves).move;
            CHECK(p.parse_uci(m.uci()) == m);
            if (!m) break;
            moves.push_back(m);
            p.do_move(m);
        }
        GameResult r = p.result();
        if ((r == GameResult::WhiteWins && white == amara) || (r == GameResult::BlackWins && black == amara))
            strongPoints += 2;
        else if (r == GameResult::Draw || r == GameResult::Ongoing)
            strongPoints += 1;
    }
    CHECK(strongPoints >= 3);

    CHECK(!bot_chat(*pip, ChatEvent::Greeting, rng).empty());
    CHECK(!bot_chat(*pip, ChatEvent::OpponentGoodMove, rng).empty());  // generic fallback
}

void test_review() {
    CHECK(std::abs(win_percent(0) - 50.0) < 1e-9);
    CHECK(win_percent(300) > 70.0);
    CHECK(win_percent(-300) < 30.0);
    CHECK(win_percent(VALUE_MATE - 3) > 99.0);
    CHECK(move_accuracy(60, 60) > 99.9);
    CHECK(move_accuracy(80, 20) < 10.0);

    ClassifyInput in;
    in.isBest = true;
    in.bestScore = 30;
    in.secondScore = 20;
    CHECK(classify_move(in) == MoveClass::Best);
    in.secondScore = -400;  // only move
    CHECK(classify_move(in) == MoveClass::Great);
    in.isSacrifice = true;
    CHECK(classify_move(in) == MoveClass::Brilliant);
    ClassifyInput bl;
    bl.bestScore = 50;
    bl.playedScore = -600;
    CHECK(classify_move(bl) == MoveClass::Blunder);
    bl.playedScore = 10;
    CHECK(classify_move(bl) == MoveClass::Good);
    bl.playedScore = -35;
    CHECK(classify_move(bl) == MoveClass::Inaccuracy);
    bl.playedScore = -150;
    CHECK(classify_move(bl) == MoveClass::Mistake);
    ClassifyInput forced;
    forced.onlyLegalMove = true;
    CHECK(classify_move(forced) == MoveClass::Forced);

    // Scholar's mate: Black's 3...Nf6?? is a blunder, 4.Qxf7# is the best move
    Position start;
    std::vector<Move> moves;
    Position p;
    for (const char* san : {"e4", "e5", "Bc4", "Nc6", "Qh5", "Nf6", "Qxf7#"}) {
        Move m = p.parse_san(san);
        CHECK(m);
        moves.push_back(m);
        p.do_move(m);
    }
    Search search;
    ReviewOptions opt;
    opt.depth = 8;
    int calls = 0;
    GameReview rv = review_game(start, moves, search, opt, [&](int, int) { ++calls; });
    CHECK(rv.complete);
    CHECK_EQ(calls, 8);
    CHECK_EQ(rv.moves.size(), size_t(7));
    CHECK_EQ(rv.evals.size(), size_t(8));
    CHECK(rv.moves[0].cls == MoveClass::Book);
    CHECK(rv.moves[5].cls == MoveClass::Blunder);
    CHECK(rv.moves[6].cls == MoveClass::Best || rv.moves[6].cls == MoveClass::Great);
    CHECK(rv.side[WHITE].accuracy > rv.side[BLACK].accuracy);
    CHECK(rv.side[BLACK].counts[int(MoveClass::Blunder)] == 1);
    CHECK(!rv.opening.empty());
    CHECK(rv.evals.back() >= VALUE_MATE_IN_MAX_PLY);  // Black is mated: White POV

    std::atomic<bool> cancel{true};
    CHECK(!review_game(start, moves, search, opt, {}, &cancel).complete);
}

void test_rating() {
    CHECK(std::abs(expected_score(1200, 1200) - 0.5) < 1e-9);
    CHECK(expected_score(1600, 1200) > 0.9);
    CHECK(std::abs(expected_score(1000, 1400) + expected_score(1400, 1000) - 1.0) < 1e-9);
    CHECK_EQ(updated_rating(800, 800, 1.0, 0), 832);   // provisional K = 64
    CHECK_EQ(updated_rating(800, 800, 0.0, 50), 790);  // established K = 20
    CHECK_EQ(updated_rating(800, 800, 0.5, 50), 800);
    CHECK(updated_rating(800, 250, 1.0, 50) - 800 < 3);    // beating a much weaker bot gains little
    CHECK(800 - updated_rating(800, 2400, 0.0, 50) < 1);    // losing to a much stronger bot costs little
    CHECK(updated_rating(800, 2400, 1.0, 50) - 800 >= 19);  // ...but beating it pays
    CHECK_EQ(updated_rating(110, 3000, 0.0, 0), 110 - int(std::lround(64 * expected_score(110, 3000))));
    CHECK_EQ(updated_rating(100, 100, 0.0, 0), 100);  // floor
}

}  // namespace

int main() {
    Position::init();
    struct {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"perft", test_perft},   {"fen", test_fen},       {"hash", test_hash_consistency},
        {"san", test_san},       {"status", test_game_status}, {"rules", test_rules},
        {"see", test_see},       {"search", test_search}, {"pgn", test_pgn},
        {"selfplay", test_selfplay}, {"multipv", test_multipv}, {"openings", test_openings},
        {"bots", test_bots},     {"review", test_review}, {"rating", test_rating},
    };
    for (auto& t : tests) {
        int before = failures;
        t.fn();
        std::cout << (failures == before ? "[PASS] " : "[FAIL] ") << t.name << "\n";
    }
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}
