#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "search.h"

namespace chess {

// Move classifications in the style of popular chess sites
enum class MoveClass {
    Brilliant,   // a good piece sacrifice
    Great,       // the only good move in a critical position
    Best,        // the engine's top choice
    Excellent,
    Good,
    Book,        // known opening theory
    Inaccuracy,
    Mistake,
    Miss,        // failed to punish the opponent's mistake
    Blunder,
    Forced,      // the only legal move
    Count
};

const char* move_class_name(MoveClass c);
const char* move_class_symbol(MoveClass c);  // "!!", "!", "★", "?!", "?", "??" ...
uint32_t move_class_color(MoveClass c);       // RGB

// Expected score (0..100) of the side to move for an evaluation in centipawns
double win_percent(Value cp);
// Accuracy of a single move (0..100) from the mover's win percentage before/after
double move_accuracy(double winBefore, double winAfter);

struct ReviewedMove {
    Move move;
    std::string san;
    Color mover = WHITE;
    MoveClass cls = MoveClass::Good;
    Value evalBefore = 0;   // best achievable score, White's point of view
    Value evalAfter = 0;    // score after the played move, White's point of view
    Move bestMove;          // engine's choice in the position before the move
    std::string bestSan;
    double winBefore = 50;  // mover's win % with best play
    double winAfter = 50;   // mover's win % after the played move
    double accuracy = 100;
};

struct ReviewSide {
    double accuracy = 0;    // 0..100
    int estimatedElo = 0;   // rough "game rating"
    int counts[int(MoveClass::Count)] = {};
};

struct GameReview {
    std::vector<ReviewedMove> moves;
    std::vector<Value> evals;  // White POV, one per position (moves.size() + 1)
    ReviewSide side[COLOR_NB];
    std::string opening;
    bool complete = false;
};

struct ReviewOptions {
    int depth = 12;          // per position; 0 = use movetimeMs
    int movetimeMs = 0;
};

// Analyses a whole game. Runs synchronously; `progress(done, total)` is called after
// every position and `cancel` may be set from another thread to abort (the review
// is then returned with complete == false).
GameReview review_game(const Position& start, const std::vector<Move>& moves, Search& search,
                       const ReviewOptions& opt = {}, std::function<void(int, int)> progress = {},
                       const std::atomic<bool>* cancel = nullptr);

// Classifies one move from engine data (exposed for tests).
// bestScore / secondScore / playedScore: mover's point of view, before the move.
struct ClassifyInput {
    bool isBest = false;
    bool onlyLegalMove = false;
    bool isBook = false;
    bool isSacrifice = false;
    bool opponentJustErred = false;  // previous move was a mistake/blunder
    Value bestScore = 0;
    Value secondScore = -VALUE_INFINITE;  // -VALUE_INFINITE if there is no second move
    Value playedScore = 0;
};
MoveClass classify_move(const ClassifyInput& in);

}  // namespace chess
