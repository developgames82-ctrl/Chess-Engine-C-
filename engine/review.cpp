#include "review.h"

#include <algorithm>
#include <cmath>

#include "movegen.h"
#include "openings.h"

namespace chess {

namespace {

Value to_white(Value v, Color stm) { return stm == WHITE ? v : -v; }

// Rough mapping from game accuracy to a playing strength ("game rating")
int accuracy_to_elo(double acc) {
    struct P {
        double acc;
        int elo;
    };
    static const P pts[] = {{0, 100},     {40, 400},    {55, 800},    {65, 1100},   {75, 1500}, {82, 1800},
                            {88, 2100},   {92, 2400},   {95, 2700},   {98, 3000},   {100, 3200}};
    const int n = int(sizeof(pts) / sizeof(pts[0]));
    if (acc <= pts[0].acc) return pts[0].elo;
    for (int i = 0; i + 1 < n; ++i)
        if (acc <= pts[i + 1].acc) {
            double t = (acc - pts[i].acc) / (pts[i + 1].acc - pts[i].acc);
            return int(std::lround(pts[i].elo + t * (pts[i + 1].elo - pts[i].elo)) / 50 * 50);
        }
    return pts[n - 1].elo;
}

bool is_sacrifice(const Position& pos, Move m) {
    PieceType pt = type_of(pos.piece_on(m.from()));
    if (pt == PAWN || pt == KING || m.is_promotion()) return false;
    // The piece can be taken and the exchange loses material (at least a pawn and a half)
    return !pos.see_ge(m, -150);
}

}  // namespace

const char* move_class_name(MoveClass c) {
    switch (c) {
        case MoveClass::Brilliant: return "Brilliant";
        case MoveClass::Great: return "Great";
        case MoveClass::Best: return "Best";
        case MoveClass::Excellent: return "Excellent";
        case MoveClass::Good: return "Good";
        case MoveClass::Book: return "Book";
        case MoveClass::Inaccuracy: return "Inaccuracy";
        case MoveClass::Mistake: return "Mistake";
        case MoveClass::Miss: return "Miss";
        case MoveClass::Blunder: return "Blunder";
        case MoveClass::Forced: return "Forced";
        case MoveClass::Count: break;
    }
    return "";
}

const char* move_class_symbol(MoveClass c) {
    switch (c) {
        case MoveClass::Brilliant: return "!!";
        case MoveClass::Great: return "!";
        case MoveClass::Best: return "\xE2\x98\x85";  // ★
        case MoveClass::Excellent: return "\xE2\x9C\x93";  // ✓ (shown as a thumbs-up on some sites)
        case MoveClass::Good: return "\xE2\x9C\x93";
        case MoveClass::Book: return "\xF0\x9F\x93\x96";  // 📖 (GUI draws its own icon)
        case MoveClass::Inaccuracy: return "?!";
        case MoveClass::Mistake: return "?";
        case MoveClass::Miss: return "\xC3\x97";  // ×
        case MoveClass::Blunder: return "??";
        case MoveClass::Forced: return "\xE2\x86\x92";  // →
        case MoveClass::Count: break;
    }
    return "";
}

uint32_t move_class_color(MoveClass c) {
    switch (c) {
        case MoveClass::Brilliant: return 0x1BACA6;
        case MoveClass::Great: return 0x5C8BB0;
        case MoveClass::Best: return 0x81B64C;
        case MoveClass::Excellent: return 0x81B64C;
        case MoveClass::Good: return 0x95B776;
        case MoveClass::Book: return 0xA88865;
        case MoveClass::Inaccuracy: return 0xF7C631;
        case MoveClass::Mistake: return 0xFFA459;
        case MoveClass::Miss: return 0xFF7769;
        case MoveClass::Blunder: return 0xFA412D;
        case MoveClass::Forced: return 0x97AF8B;
        case MoveClass::Count: break;
    }
    return 0x808080;
}

double win_percent(Value cp) {
    double c = std::max(-1500, std::min(1500, cp));
    return 50.0 + 50.0 * (2.0 / (1.0 + std::exp(-0.00368208 * c)) - 1.0);
}

double move_accuracy(double winBefore, double winAfter) {
    double loss = std::max(0.0, winBefore - winAfter);
    double acc = 103.1668 * std::exp(-0.04354 * loss) - 3.1669;
    return std::max(0.0, std::min(100.0, acc));
}

MoveClass classify_move(const ClassifyInput& in) {
    if (in.onlyLegalMove) return MoveClass::Forced;
    if (in.isBook) return MoveClass::Book;

    const double winBest = win_percent(in.bestScore);
    const double winPlayed = win_percent(in.isBest ? in.bestScore : in.playedScore);
    const double loss = std::max(0.0, winBest - winPlayed);
    const bool hasSecond = in.secondScore > -VALUE_INFINITE;
    const double winSecond = hasSecond ? win_percent(in.secondScore) : 0.0;

    if (in.isBest || loss < 2.0) {
        // A sacrifice that keeps a good game, when the game wasn't already over
        if (in.isSacrifice && winPlayed >= 45.0 && winBest <= 97.0) return MoveClass::Brilliant;
        if (in.isBest || loss < 0.5) {
            // The only move: every alternative is much worse
            if (hasSecond && winBest - winSecond >= 20.0 && winBest <= 97.0 && winPlayed >= 25.0)
                return MoveClass::Great;
            return MoveClass::Best;
        }
        return MoveClass::Excellent;
    }
    if (loss < 5.0) return MoveClass::Good;
    if (loss < 10.0) return MoveClass::Inaccuracy;
    if (in.opponentJustErred && winBest >= 60.0 && winPlayed >= 30.0) return MoveClass::Miss;
    if (loss < 20.0) return MoveClass::Mistake;
    return MoveClass::Blunder;
}

GameReview review_game(const Position& start, const std::vector<Move>& moves, Search& search,
                       const ReviewOptions& opt, std::function<void(int, int)> progress,
                       const std::atomic<bool>* cancel) {
    GameReview rv;
    const int n = int(moves.size());
    search.new_game();

    if (const Opening* o = identify_opening(start, moves)) rv.opening = std::string(o->eco) + " " + o->name;

    // 1. Analyse every position of the game
    struct PosData {
        Value score = 0;  // side to move POV
        Value second = -VALUE_INFINITE;
        Move best;
        int legal = 0;
    };
    std::vector<PosData> data(size_t(n) + 1);
    Position pos = start;
    for (int i = 0; i <= n; ++i) {
        if (cancel && cancel->load()) return rv;
        MoveList legal;
        generate_legal(pos, legal);
        PosData& d = data[size_t(i)];
        d.legal = legal.size();
        if (legal.empty()) {
            d.score = pos.in_check() ? -VALUE_MATE : VALUE_DRAW;
        } else if (pos.rule50() >= 100 || pos.repetition_count() >= 3 || pos.is_insufficient_material()) {
            d.score = VALUE_DRAW;
            d.best = legal[0].move;
        } else {
            SearchLimits lim;
            lim.depth = opt.depth;
            lim.movetime = opt.depth ? 0 : std::max(10, opt.movetimeMs);
            lim.multiPV = 2;
            SearchResult r = search.go(pos, lim);
            if (cancel && cancel->load()) return rv;
            d.best = r.lines.empty() ? r.bestMove : r.lines[0].move;
            d.score = r.lines.empty() ? r.score : r.lines[0].score;
            if (r.lines.size() >= 2) d.second = r.lines[1].score;
        }
        rv.evals.push_back(to_white(d.score, pos.side_to_move()));
        if (progress) progress(i + 1, n + 1);
        if (i < n) pos.do_move(moves[size_t(i)]);
    }

    // 2. Classify the moves
    pos = start;
    std::vector<Move> sofar;
    bool bookSoFar = true;
    bool prevErred = false;
    double accSum[COLOR_NB] = {0, 0}, accInvSum[COLOR_NB] = {0, 0};
    int accCount[COLOR_NB] = {0, 0};

    for (int i = 0; i < n; ++i) {
        const Move m = moves[size_t(i)];
        const PosData& d = data[size_t(i)];
        ReviewedMove rm;
        rm.move = m;
        rm.san = pos.san(m);
        rm.mover = pos.side_to_move();
        rm.bestMove = d.best;
        rm.bestSan = d.best && pos.parse_uci(d.best.uci()) == d.best ? pos.san(d.best) : "";

        sofar.push_back(m);
        bookSoFar = bookSoFar && i < 24 && is_book_position(start, sofar);

        ClassifyInput in;
        in.isBest = m == d.best;
        in.onlyLegalMove = d.legal == 1;
        in.isBook = bookSoFar;
        in.isSacrifice = is_sacrifice(pos, m);
        in.opponentJustErred = prevErred;
        in.bestScore = d.score;
        in.secondScore = d.second;
        in.playedScore = -data[size_t(i) + 1].score;
        if (in.isBest) in.playedScore = d.score;
        if (in.playedScore > in.bestScore) in.bestScore = in.playedScore;  // search noise
        rm.cls = classify_move(in);

        rm.winBefore = win_percent(in.bestScore);
        rm.winAfter = win_percent(in.playedScore);
        rm.accuracy = (rm.cls == MoveClass::Book || rm.cls == MoveClass::Forced) ? 100.0
                                                                                  : move_accuracy(rm.winBefore, rm.winAfter);
        rm.evalBefore = to_white(in.bestScore, rm.mover);
        rm.evalAfter = to_white(in.playedScore, rm.mover);

        Color c = rm.mover;
        rv.side[c].counts[int(rm.cls)]++;
        accSum[c] += rm.accuracy;
        accInvSum[c] += 1.0 / std::max(1.0, rm.accuracy);
        accCount[c]++;

        prevErred = rm.cls == MoveClass::Mistake || rm.cls == MoveClass::Blunder || rm.cls == MoveClass::Miss;
        rv.moves.push_back(rm);
        pos.do_move(m);
    }

    for (Color c : {WHITE, BLACK}) {
        if (!accCount[c]) {
            rv.side[c].accuracy = 0;
            continue;
        }
        double mean = accSum[c] / accCount[c];
        double harmonic = accCount[c] / accInvSum[c];
        rv.side[c].accuracy = (mean + harmonic) / 2.0;
        rv.side[c].estimatedElo = accuracy_to_elo(rv.side[c].accuracy);
    }
    rv.complete = true;
    return rv;
}

}  // namespace chess
