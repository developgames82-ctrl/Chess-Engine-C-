#pragma once

#include "position.h"

namespace chess {

// Static evaluation in centipawns from the side to move's point of view
Value evaluate(const Position& pos);

}  // namespace chess
