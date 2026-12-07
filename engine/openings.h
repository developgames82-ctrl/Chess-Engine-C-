#pragma once

#include <random>
#include <string>
#include <vector>

#include "position.h"

namespace chess {

struct Opening {
    const char* eco;   // ECO code, e.g. "B90"
    const char* name;  // e.g. "Sicilian Defense: Najdorf Variation"
    const char* moves; // SAN moves from the initial position, space separated
};

// All built-in named openings (validated by the test suite).
const std::vector<Opening>& opening_table();

// Name of the most specific opening matching the moves played from the standard
// start position, or nullptr when the game left the table immediately or did not
// start from the initial position. Transpositions are recognised.
const Opening* identify_opening(const Position& start, const std::vector<Move>& moves);

// True while the game (from the standard start) is still inside the opening table,
// i.e. every position reached so far also occurs in some named line.
bool is_book_position(const Position& start, const std::vector<Move>& moves);

// Book moves for the current game, i.e. moves that continue one of the named lines
// from this exact position. Each move is listed once with the number of lines using it.
struct BookMove {
    Move move;
    int weight = 0;
};
std::vector<BookMove> book_moves(const Position& current);

}  // namespace chess
