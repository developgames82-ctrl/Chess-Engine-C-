#include "search.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "evaluate.h"

namespace chess {

namespace {

int Reductions[64][64];

bool init_reductions() {
    for (int d = 0; d < 64; ++d)
        for (int m = 0; m < 64; ++m)
            Reductions[d][m] = (d == 0 || m == 0) ? 0 : int(0.75 + std::log(d) * std::log(m) / 2.25);
    return true;
}

const int MvvValue[PIECE_TYPE_NB] = {0, 100, 320, 330, 500, 950, 0};

constexpr int SCORE_TT = 10'000'000;
constexpr int SCORE_GOOD_CAPTURE = 1'000'000;
constexpr int SCORE_KILLER1 = 900'000;
constexpr int SCORE_KILLER2 = 800'000;
constexpr int SCORE_COUNTER = 700'000;
constexpr int SCORE_BAD_CAPTURE = -1'000'000;
constexpr int HISTORY_MAX = 16384;

// Null move pruning fails in zugzwang, which is common when the side to move
// has little material left: require at least a rook/queen or two minor pieces.
bool null_move_safe(const Position& pos) {
    Color us = pos.side_to_move();
    return pos.pieces(us, ROOK, QUEEN) || more_than_one(pos.pieces(us, KNIGHT, BISHOP));
}

}  // namespace

std::string score_to_uci(Value v) {
    if (v >= VALUE_MATE_IN_MAX_PLY) return "mate " + std::to_string((VALUE_MATE - v + 1) / 2);
    if (v <= -VALUE_MATE_IN_MAX_PLY) return "mate " + std::to_string(-(VALUE_MATE + v) / 2);
    return "cp " + std::to_string(v);
}

std::string score_to_string(Value v) {
    if (v >= VALUE_MATE_IN_MAX_PLY) return "#" + std::to_string((VALUE_MATE - v + 1) / 2);
    if (v <= -VALUE_MATE_IN_MAX_PLY) return "-#" + std::to_string((VALUE_MATE + v) / 2);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%+.2f", v / 100.0);
    return buf;
}

Search::Search() {
    static const bool reductionsReady = init_reductions();
    (void)reductionsReady;
    Position::init();
    new_game();
}

void Search::new_game() {
    tt.clear();
    std::memset(history, 0, sizeof(history));
    std::memset(killers, 0, sizeof(killers));
    std::memset(counterMoves, 0, sizeof(counterMoves));
}

int64_t Search::elapsed_ms() const {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startTime)
        .count();
}

void Search::setup_time(const SearchLimits& lim, Color us) {
    softLimit = hardLimit = 0;
    if (lim.infinite) return;
    const int64_t overhead = 30;
    if (lim.movetime > 0) {
        softLimit = hardLimit = std::max<int64_t>(1, lim.movetime - overhead);
        return;
    }
    int64_t t = lim.time[us];
    if (t <= 0) return;
    int64_t inc = lim.inc[us];
    int mtg = lim.movestogo > 0 ? std::min(lim.movestogo, 40) : 30;
    int64_t usable = std::max<int64_t>(1, t - overhead);
    int64_t base = usable / mtg + inc * 3 / 4;
    softLimit = std::min(base, usable / 2);
    hardLimit = std::min(base * 4, usable * 3 / 4);
    softLimit = std::max<int64_t>(1, softLimit);
    hardLimit = std::max<int64_t>(softLimit, hardLimit);
}

bool Search::should_stop_hard() {
    if (stopRequested.load(std::memory_order_relaxed)) return true;
    if (limits.nodes && nodes >= limits.nodes) return true;
    if (hardLimit && rootDepth > 1 && elapsed_ms() >= hardLimit) return true;
    return false;
}

void Search::score_moves(MoveList& list, Move ttMove, int ply) {
    Color us = pos.side_to_move();
    Move prev = pos.last_move();
    Move counter = (prev && prev != Move::null_move()) ? counterMoves[prev.from()][prev.to()] : Move::none();
    for (auto& em : list) {
        Move m = em.move;
        if (m == ttMove) {
            em.score = SCORE_TT;
        } else if (pos.is_capture(m)) {
            PieceType victim = m.flag() == EN_PASSANT ? PAWN : type_of(pos.piece_on(m.to()));
            PieceType attacker = type_of(pos.piece_on(m.from()));
            int mvvlva = MvvValue[victim] * 10 - MvvValue[attacker] / 10;
            if (m.is_promotion() && m.promotion() == QUEEN) mvvlva += 9000;
            em.score = (pos.see_ge(m, 0) ? SCORE_GOOD_CAPTURE : SCORE_BAD_CAPTURE) + mvvlva;
        } else if (m.is_promotion()) {
            em.score = m.promotion() == QUEEN ? SCORE_GOOD_CAPTURE + 5000 : SCORE_BAD_CAPTURE;
        } else if (m == killers[ply][0]) {
            em.score = SCORE_KILLER1;
        } else if (m == killers[ply][1]) {
            em.score = SCORE_KILLER2;
        } else if (m == counter) {
            em.score = SCORE_COUNTER;
        } else {
            em.score = history[us][m.from()][m.to()];
        }
    }
}

void Search::pick_move(MoveList& list, int index) {
    int best = index;
    for (int i = index + 1; i < list.size(); ++i)
        if (list[i].score > list[best].score) best = i;
    if (best != index) std::swap(list[index], list[best]);
}

void Search::update_quiet_stats(Move best, int ply, int depth, const Move* quiets, int quietCount) {
    Color us = pos.side_to_move();
    if (killers[ply][0] != best) {
        killers[ply][1] = killers[ply][0];
        killers[ply][0] = best;
    }
    Move prev = pos.last_move();
    if (prev && prev != Move::null_move()) counterMoves[prev.from()][prev.to()] = best;

    int bonus = std::min(depth * depth, 400);
    auto apply = [&](Move m, int b) {
        int& h = history[us][m.from()][m.to()];
        h += b - h * std::abs(b) / HISTORY_MAX;  // gravity keeps values bounded
    };
    apply(best, bonus);
    for (int i = 0; i < quietCount; ++i)
        if (quiets[i] != best) apply(quiets[i], -bonus);
}

Value Search::qsearch(Value alpha, Value beta, int ply) {
    if ((++nodes & 2047) == 0 && should_stop_hard()) stopped = true;
    if (stopped) return 0;

    pvLength[ply] = ply;
    seldepth = std::max(seldepth, ply);

    if (pos.is_repetition(ply) || pos.rule50() >= 100 || pos.is_insufficient_material()) return VALUE_DRAW;
    if (ply >= MAX_PLY) return evaluate(pos);

    bool inCheck = pos.in_check();
    Key key = pos.key();
    const TTEntry* tte = tt.probe(key);
    Move ttMove = tte ? Move(tte->move) : Move::none();
    if (tte) {
        Value v = value_from_tt(tte->value, ply);
        if ((tte->bound == BOUND_EXACT) || (tte->bound == BOUND_LOWER && v >= beta) ||
            (tte->bound == BOUND_UPPER && v <= alpha))
            return v;
    }

    Value bestScore;
    Value standPat = -VALUE_INFINITE;
    if (inCheck) {
        bestScore = mated_in(ply);
    } else {
        standPat = tte ? Value(tte->eval) : evaluate(pos);
        bestScore = standPat;
        if (standPat >= beta) return standPat;
        if (standPat > alpha) alpha = standPat;
    }

    MoveList list;
    generate_legal(pos, list, inCheck ? GEN_ALL : GEN_CAPTURES);
    if (inCheck && list.empty()) return mated_in(ply);
    score_moves(list, ttMove, ply);

    Move bestMove = Move::none();
    Value origAlpha = alpha;
    for (int i = 0; i < list.size(); ++i) {
        pick_move(list, i);
        Move m = list[i].move;

        if (!inCheck) {
            // Under-promotions are not worth searching in quiescence
            if (m.is_promotion() && m.promotion() != QUEEN) continue;
            // Skip captures that lose material
            if (!pos.see_ge(m, 0)) continue;
            // Delta pruning
            if (!m.is_promotion()) {
                PieceType victim = m.flag() == EN_PASSANT ? PAWN : type_of(pos.piece_on(m.to()));
                if (standPat + MvvValue[victim] + 200 <= alpha) continue;
            }
        }

        pos.do_move(m);
        Value score = -qsearch(-beta, -alpha, ply + 1);
        pos.undo_move();
        if (stopped) return 0;

        if (score > bestScore) {
            bestScore = score;
            if (score > alpha) {
                bestMove = m;
                alpha = score;
                if (score >= beta) break;
            }
        }
    }

    Bound bound = bestScore >= beta ? BOUND_LOWER : (alpha > origAlpha ? BOUND_EXACT : BOUND_UPPER);
    tt.store(key, value_to_tt(bestScore, ply), inCheck ? 0 : standPat, bound, 0, bestMove);
    return bestScore;
}

Value Search::negamax(Value alpha, Value beta, int depth, int ply, bool cutNode) {
    const bool rootNode = ply == 0;
    const bool pvNode = beta - alpha > 1;

    pvLength[ply] = ply;
    if (ply >= MAX_PLY) return evaluate(pos);

    if ((++nodes & 2047) == 0 && should_stop_hard()) stopped = true;
    if (stopped) return 0;
    seldepth = std::max(seldepth, ply);

    const bool inCheck = pos.in_check();
    if (inCheck) ++depth;  // check extension
    if (depth <= 0) {
        --nodes;  // counted again in qsearch
        return qsearch(alpha, beta, ply);
    }

    if (!rootNode) {
        if (pos.is_repetition(ply) || pos.rule50() >= 100 || pos.is_insufficient_material()) return VALUE_DRAW;
        // Mate distance pruning
        alpha = std::max(alpha, mated_in(ply));
        beta = std::min(beta, mate_in(ply + 1));
        if (alpha >= beta) return alpha;
    }

    Key key = pos.key();
    const TTEntry* tte = tt.probe(key);
    Move ttMove = tte ? Move(tte->move) : Move::none();
    Value ttValue = tte ? value_from_tt(tte->value, ply) : VALUE_NONE;

    if (!pvNode && tte && tte->depth >= depth) {
        if ((tte->bound == BOUND_EXACT) || (tte->bound == BOUND_LOWER && ttValue >= beta) ||
            (tte->bound == BOUND_UPPER && ttValue <= alpha))
            return ttValue;
    }

    Value staticEval;
    if (inCheck)
        staticEval = VALUE_NONE;
    else if (tte)
        staticEval = tte->eval;
    else
        staticEval = evaluate(pos);
    staticEvals[ply] = staticEval;
    const bool improving = !inCheck && ply >= 2 && staticEvals[ply - 2] != VALUE_NONE && staticEval > staticEvals[ply - 2];

    // Use the TT value as a better estimate when it's consistent with the bound
    Value eval = staticEval;
    if (!inCheck && tte && ttValue != VALUE_NONE &&
        ((tte->bound & BOUND_LOWER && ttValue > eval) || (tte->bound & BOUND_UPPER && ttValue < eval)))
        eval = ttValue;

    if (!pvNode && !inCheck) {
        // Reverse futility pruning
        if (depth <= 7 && eval - 80 * (depth - improving) >= beta && std::abs(beta) < VALUE_MATE_IN_MAX_PLY)
            return eval;

        // Razoring
        if (depth <= 3 && eval + 250 + 250 * depth * depth <= alpha) {
            Value v = qsearch(alpha, alpha + 1, ply);
            if (v <= alpha) return v;
        }

        // Null move pruning
        if (depth >= 3 && eval >= beta && pos.last_move() != Move::null_move() &&
            staticEval >= beta && null_move_safe(pos)) {
            int R = 3 + depth / 4 + std::min(3, (eval - beta) / 200);
            pos.do_null_move();
            Value v = -negamax(-beta, -beta + 1, depth - 1 - R, ply + 1, !cutNode);
            pos.undo_null_move();
            if (stopped) return 0;
            if (v >= beta) return v >= VALUE_MATE_IN_MAX_PLY ? beta : v;
        }
    }

    // Internal iterative reduction: no TT move means poor move ordering
    if (!ttMove && depth >= 4 && (pvNode || cutNode)) --depth;

    MoveList list;
    generate_legal(pos, list);
    if (list.empty()) return inCheck ? mated_in(ply) : VALUE_DRAW;
    score_moves(list, ttMove, ply);

    Value bestScore = -VALUE_INFINITE;
    Move bestMove = Move::none();
    Value origAlpha = alpha;
    Move quiets[MoveList::MAX_MOVES];
    int quietCount = 0;
    int moveCount = 0;
    bool skipQuiets = false;

    for (int i = 0; i < list.size(); ++i) {
        pick_move(list, i);
        Move m = list[i].move;
        if (rootNode && !excludedRootMoves.empty() &&
            std::find(excludedRootMoves.begin(), excludedRootMoves.end(), m) != excludedRootMoves.end())
            continue;
        bool isQuiet = !pos.is_capture_or_promotion(m);
        if (isQuiet && skipQuiets) continue;

        // Pruning of moves at shallow depth
        if (!rootNode && bestScore > -VALUE_MATE_IN_MAX_PLY && pos.has_non_pawn_material(pos.side_to_move())) {
            if (isQuiet) {
                // Late move pruning
                if (!pvNode && !inCheck && depth <= 5 && moveCount >= 3 + depth * depth / (2 - improving)) {
                    skipQuiets = true;
                    continue;
                }
                // History-based pruning
                if (!inCheck && depth <= 3 && list[i].score < -1000 * depth && moveCount > 1) continue;
            } else if (depth <= 6 && !inCheck && !pos.see_ge(m, -90 * depth)) {
                continue;  // SEE pruning of losing captures
            }
        }

        pos.do_move(m);
        ++moveCount;
        bool givesCheck = pos.in_check();

        // Futility pruning for quiet moves that don't give check
        if (!rootNode && !pvNode && isQuiet && !inCheck && !givesCheck && depth <= 6 && moveCount > 1 &&
            staticEval + 100 + 100 * depth <= alpha && bestScore > -VALUE_MATE_IN_MAX_PLY) {
            pos.undo_move();
            continue;
        }

        if (isQuiet && quietCount < MoveList::MAX_MOVES) quiets[quietCount++] = m;

        Value score;
        int newDepth = depth - 1;

        if (moveCount == 1) {
            score = -negamax(-beta, -alpha, newDepth, ply + 1, false);
        } else {
            // Late move reductions
            int R = 0;
            if (depth >= 3 && moveCount > 1 + int(pvNode) && isQuiet) {
                R = Reductions[std::min(depth, 63)][std::min(moveCount, 63)];
                if (pvNode) --R;
                if (cutNode) ++R;
                if (!improving) ++R;
                if (givesCheck) --R;
                if (list[i].score >= SCORE_COUNTER) --R;  // killers / counter moves
                if (rootNode)
                    --R;  // be careful with reductions of root moves
                else
                    R -= std::max(-2, std::min(2, list[i].score / 5000));
                R = std::max(0, std::min(R, newDepth - 1));
            }
            score = -negamax(-alpha - 1, -alpha, newDepth - R, ply + 1, true);
            if (score > alpha && R > 0) score = -negamax(-alpha - 1, -alpha, newDepth, ply + 1, !cutNode);
            if (score > alpha && score < beta) score = -negamax(-beta, -alpha, newDepth, ply + 1, false);
        }
        pos.undo_move();
        if (stopped) return 0;

        if (score > bestScore) {
            bestScore = score;
            if (score > alpha) {
                bestMove = m;
                alpha = score;
                // Update the PV
                pvTable[ply][ply] = m;
                for (int j = ply + 1; j < pvLength[ply + 1]; ++j) pvTable[ply][j] = pvTable[ply + 1][j];
                pvLength[ply] = std::max(pvLength[ply + 1], ply + 1);
                if (rootNode) {
                    rootBestMove = m;
                    rootBestScore = score;
                }
                if (score >= beta) {
                    if (isQuiet) update_quiet_stats(m, ply, depth, quiets, quietCount);
                    break;
                }
            }
        }
    }

    if (moveCount == 0) {
        // All moves were pruned: fall back to a fail-low
        return alpha;
    }

    // With excluded root moves the result is not valid for the full position
    if (!(rootNode && !excludedRootMoves.empty())) {
        Bound bound = bestScore >= beta ? BOUND_LOWER : (alpha > origAlpha ? BOUND_EXACT : BOUND_UPPER);
        tt.store(key, value_to_tt(bestScore, ply), inCheck ? 0 : staticEval, bound, depth, bestMove);
    }
    return bestScore;
}

SearchResult Search::go(const Position& rootPos, const SearchLimits& lim, InfoCallback onInfo) {
    startTime = std::chrono::steady_clock::now();
    stopRequested.store(false);
    pos = rootPos;
    limits = lim;
    stopped = false;
    nodes = 0;
    seldepth = 0;
    rootBestMove = Move::none();
    rootBestScore = 0;
    tt.new_search();
    setup_time(lim, pos.side_to_move());
    std::memset(killers, 0, sizeof(killers));
    // Age history so that old information slowly fades out
    for (auto& c : history)
        for (auto& f : c)
            for (auto& t : f) t /= 2;

    SearchResult result;
    MoveList rootMoves;
    generate_legal(pos, rootMoves);
    if (rootMoves.empty()) {
        result.score = pos.in_check() ? -VALUE_MATE : VALUE_DRAW;
        stopRequested.store(false);
        return result;
    }
    result.bestMove = rootMoves[0].move;

    int maxDepth = lim.depth > 0 ? std::min(lim.depth, MAX_PLY - 1) : MAX_PLY - 1;
    const int multiPV = std::max(1, std::min(lim.multiPV, rootMoves.size()));
    std::vector<Move> pv;
    Move lastBest = Move::none();
    int stableIterations = 0;
    Value prevScore = 0;
    std::vector<RootLine> lines;  // lines of the last completed iteration
    excludedRootMoves.clear();

    for (rootDepth = 1; rootDepth <= maxDepth; ++rootDepth) {
        std::vector<RootLine> iterLines;
        excludedRootMoves.clear();

        for (int pvIdx = 0; pvIdx < multiPV && !stopped; ++pvIdx) {
            seldepth = 0;
            rootBestMove = Move::none();
            Value alpha = -VALUE_INFINITE, beta = VALUE_INFINITE;
            Value delta = 25;
            // Aspiration windows only for the main line of a single-PV search
            if (rootDepth >= 5 && multiPV == 1) {
                alpha = std::max(prevScore - delta, -VALUE_INFINITE);
                beta = std::min(prevScore + delta, VALUE_INFINITE);
            }

            Value score;
            while (true) {
                score = negamax(alpha, beta, rootDepth, 0, false);
                if (stopped) break;
                if (score <= alpha) {
                    beta = (alpha + beta) / 2;
                    alpha = std::max(score - delta, -VALUE_INFINITE);
                } else if (score >= beta) {
                    beta = std::min(score + delta, VALUE_INFINITE);
                } else {
                    break;
                }
                delta += delta / 2 + 10;
                if (delta > 1000) {
                    alpha = -VALUE_INFINITE;
                    beta = VALUE_INFINITE;
                }
            }

            if (stopped) {
                // A move fully searched in the interrupted main line is still usable
                if (pvIdx == 0 && rootBestMove && rootMoves.contains(rootBestMove)) {
                    result.bestMove = rootBestMove;
                    if (pv.empty() || pv[0] != rootBestMove) pv = {rootBestMove};
                }
                break;
            }

            std::vector<Move> linePv(pvTable[0], pvTable[0] + pvLength[0]);
            Move lineMove = !linePv.empty() && rootMoves.contains(linePv[0]) ? linePv[0] : rootBestMove;
            if (!lineMove || !rootMoves.contains(lineMove) ||
                std::find(excludedRootMoves.begin(), excludedRootMoves.end(), lineMove) != excludedRootMoves.end())
                break;  // should not happen: every remaining move was pruned
            if (linePv.empty() || linePv[0] != lineMove) linePv = {lineMove};
            iterLines.push_back({lineMove, score, linePv});
            excludedRootMoves.push_back(lineMove);

            if (pvIdx == 0) {
                prevScore = score;
                pv = linePv;
                result.bestMove = pv[0];
                result.score = score;
                result.depth = rootDepth;
            }

            if (onInfo) {
                SearchInfo info;
                info.depth = rootDepth;
                info.seldepth = seldepth;
                info.score = score;
                info.nodes = nodes;
                info.timeMs = elapsed_ms();
                info.nps = info.timeMs > 0 ? nodes * 1000 / uint64_t(info.timeMs) : nodes;
                info.hashfull = tt.hashfull();
                info.multipv = pvIdx + 1;
                info.pv = linePv;
                onInfo(info);
            }
        }
        excludedRootMoves.clear();

        if (stopped) break;
        // Lines are searched one after the other: keep them sorted best first
        std::stable_sort(iterLines.begin(), iterLines.end(),
                         [](const RootLine& a, const RootLine& b) { return a.score > b.score; });
        lines = iterLines;

        if (stopRequested.load()) break;
        if (limits.nodes && nodes >= limits.nodes) break;
        // Found a forced mate: no need to keep searching (unless infinite)
        if (!lim.infinite && multiPV == 1 && std::abs(result.score) >= VALUE_MATE_IN_MAX_PLY &&
            rootDepth > (VALUE_MATE - std::abs(result.score)) + 2)
            break;
        // Only one legal move: answer quickly
        if (!lim.infinite && rootMoves.size() == 1 && rootDepth >= 4 && (softLimit || lim.movetime)) break;

        if (softLimit) {
            stableIterations = (pv[0] == lastBest) ? stableIterations + 1 : 0;
            lastBest = pv[0];
            // Spend less time when the best move is stable, more when it changes
            double factor = stableIterations >= 4 ? 0.5 : stableIterations >= 2 ? 0.8 : 1.2;
            if (lim.movetime > 0) factor = 1.0;
            int64_t el = elapsed_ms();
            if (lim.movetime > 0 ? el >= softLimit : el >= int64_t(softLimit * factor * 0.6)) break;
        }
    }

    if (lines.empty()) lines.push_back({result.bestMove, result.score, pv.empty() ? std::vector<Move>{result.bestMove} : pv});
    result.lines = lines;
    if (pv.size() >= 2) result.ponderMove = pv[1];
    result.nodes = nodes;
    stopRequested.store(false);
    return result;
}

}  // namespace chess
