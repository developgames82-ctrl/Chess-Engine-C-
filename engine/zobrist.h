#pragma once

#include "types.h"

namespace chess {
namespace zobrist {

extern Key PieceSquare[PIECE_NB][64];
extern Key EnPassantFile[8];
extern Key Castling[16];
extern Key SideToMove;

void init();

}  // namespace zobrist
}  // namespace chess
