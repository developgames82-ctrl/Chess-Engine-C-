#pragma once

#include <cstdint>
#include <ostream>

#include "position.h"

namespace chess {

uint64_t perft(Position& pos, int depth);
// Prints the node count for each root move, returns the total
uint64_t perft_divide(Position& pos, int depth, std::ostream& out);

}  // namespace chess
