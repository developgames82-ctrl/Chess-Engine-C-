#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "movegen.h"
#include "position.h"
#include "tt.h"

namespace chess {

struct SearchLimits {
    int depth = 0;            // 0 = no depth limit
    int64_t movetime = 0;     // ms, 0 = not set
    int64_t time[COLOR_NB] = {0, 0};  // remaining clock time (ms), 0 = not set
    int64_t inc[COLOR_NB] = {0, 0};
    int movestogo = 0;
    uint64_t nodes = 0;       // 0 = no node limit
    bool infinite = false;
    int multiPV = 1;          // number of best root moves to report (>= 1)
};

struct SearchInfo {
    int depth = 0;
    int seldepth = 0;
    Value score = 0;          // from the side to move's point of view
    uint64_t nodes = 0;
    int64_t timeMs = 0;
    uint64_t nps = 0;
    int hashfull = 0;
    int multipv = 1;          // 1-based index of the line when multiPV > 1
    std::vector<Move> pv;
};

// One fully searched root move (used for MultiPV, bots and game review)
struct RootLine {
    Move move;
    Value score = 0;          // from the side to move's point of view
    std::vector<Move> pv;
};

struct SearchResult {
    Move bestMove;
    Move ponderMove;
    Value score = 0;
    int depth = 0;
    uint64_t nodes = 0;
    std::vector<RootLine> lines;  // best first; size == min(multiPV, legal moves)
};

// "cp 35" or "mate 3" / "mate -2"
std::string score_to_uci(Value v);
// Human readable: "+0.35", "#3", "-#2"
std::string score_to_string(Value v);

class Search {
public:
    using InfoCallback = std::function<void(const SearchInfo&)>;

    Search();

    void set_hash_size(size_t mb) { tt.resize(mb); }
    size_t hash_size() const { return tt.size_mb(); }
    void new_game();  // clears TT and history

    // Blocking search. Can be interrupted from another thread with stop().
    SearchResult go(const Position& pos, const SearchLimits& limits, InfoCallback onInfo = {});
    void stop() { stopRequested.store(true); }
    bool is_stopping() const { return stopRequested.load(); }

private:
    Value negamax(Value alpha, Value beta, int depth, int ply, bool cutNode);
    Value qsearch(Value alpha, Value beta, int ply);
    void score_moves(MoveList& list, Move ttMove, int ply);
    static void pick_move(MoveList& list, int index);
    void update_quiet_stats(Move best, int ply, int depth, const Move* quiets, int quietCount);
    bool should_stop_hard();
    int64_t elapsed_ms() const;
    void setup_time(const SearchLimits& limits, Color us);

    Position pos;
    TranspositionTable tt;
    SearchLimits limits;
    std::atomic<bool> stopRequested{false};
    bool stopped = false;

    std::chrono::steady_clock::time_point startTime;
    int64_t softLimit = 0;  // ms; 0 = none
    int64_t hardLimit = 0;  // ms; 0 = none

    uint64_t nodes = 0;
    int seldepth = 0;
    int rootDepth = 0;
    Move rootBestMove;
    Value rootBestScore = 0;
    std::vector<Move> excludedRootMoves;  // MultiPV: root moves already reported this iteration

    Move pvTable[MAX_PLY + 1][MAX_PLY + 1];
    int pvLength[MAX_PLY + 1];
    Move killers[MAX_PLY + 1][2];
    int history[COLOR_NB][64][64];
    Move counterMoves[64][64];
    Value staticEvals[MAX_PLY + 1];
};

}  // namespace chess
