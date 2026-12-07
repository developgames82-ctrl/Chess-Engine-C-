#pragma once

#include <string>
#include <utility>
#include <vector>

#include "position.h"

namespace chess {

struct PgnGame {
    std::vector<std::pair<std::string, std::string>> tags;  // in file order
    std::string startFen = START_FEN;
    std::vector<Move> moves;
    std::string result = "*";

    std::string tag(const std::string& name) const;
    void set_tag(const std::string& name, const std::string& value);
};

// Serialises a game to PGN. Uses game.startFen (adds SetUp/FEN tags if needed).
std::string write_pgn(const PgnGame& game);

// Parses the first game found in `text`. Comments, NAGs and variations are skipped.
bool read_pgn(const std::string& text, PgnGame& game, std::string* error = nullptr);

// "1-0", "0-1", "1/2-1/2" or "*" for a final position
std::string result_string(GameResult r);

}  // namespace chess
