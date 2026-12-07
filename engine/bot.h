#pragma once

#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "search.h"

namespace chess {

// Playing style of a bot. All values are in centipawns-ish "taste" units: they are
// added to the engine's score of each candidate move, so they only change the
// choice between moves of similar quality (the weaker the bot, the bigger the effect).
struct BotStyle {
    int aggression = 0;     // likes checks, attacking moves near the enemy king and pawn storms
    int greed = 0;          // likes captures (sometimes even bad ones)
    int caution = 0;        // likes castling, defending, keeping the king's pawn shield
    int queenLove = 0;      // likes moving the queen (early!)
    int pawnLove = 0;       // likes pushing pawns
    int tradeLove = 0;      // likes exchanging pieces (negative = avoids trades)
    int kingWalk = 0;       // likes moving the king (yes, really)
};

enum class BotCategory { Beginner, Intermediate, Advanced, Master, Personality, Engine };

// Moments in a game a bot can comment on
enum class ChatEvent {
    Greeting,
    BotGoodMove,       // the bot is happy with its move (won material, strong move)
    BotBlunder,        // the bot just made a big mistake
    OpponentBlunder,   // the human just made a big mistake
    OpponentGoodMove,  // the human found a strong move
    BotGivesCheck,
    BotWinning,        // evaluation clearly favours the bot
    BotLosing,         // evaluation clearly favours the opponent
    BotWins,
    BotLoses,
    Draw,
    Count
};

struct BotProfile {
    std::string id;           // stable identifier (used in settings)
    std::string name;
    int elo = 1200;
    BotCategory category = BotCategory::Intermediate;
    std::string country;      // flag-free, just a label ("Canada")
    std::string tagline;      // short description shown on the bot card
    std::string bio;          // longer description
    uint32_t avatarColor = 0x4a90d9;  // background colour of the avatar (RGB)
    std::string avatarText;   // 1-2 letters drawn on the avatar
    BotStyle style;
    // Opening repertoire: lines in SAN from the start position. When empty the
    // bot uses the general opening table (if its level allows).
    std::vector<std::string> repertoireWhite;
    std::vector<std::string> repertoireBlack;
    std::vector<std::string> chat[int(ChatEvent::Count)];
};

// All built-in bots, ordered by rating within categories.
const std::vector<BotProfile>& all_bots();
const BotProfile* find_bot(const std::string& id);
const char* category_name(BotCategory c);

// How a bot of a given rating thinks: derived from the Elo, see bot.cpp.
struct BotSkill {
    int depth = 1;            // search depth (0 = time based)
    int movetimeMs = 0;       // thinking time when depth == 0
    int multiPV = 1;          // candidate moves considered
    double temperature = 0;   // softmax temperature in centipawns (0 = always best)
    double blunderChance = 0; // probability of an "intuitive" move ignoring the search
    double missMateChance = 0;// probability of overlooking a mate in one
    int bookPlies = 0;        // how deep the bot follows opening theory
    int thinkMinMs = 300;     // simulated thinking time range for the GUI
    int thinkMaxMs = 1200;
};
BotSkill skill_for_elo(int elo);

// Why a move was chosen (useful for debugging and for the bot's chat)
enum class BotMoveSource { Book, Search, Intuition, Forced };

struct BotDecision {
    Move move;
    BotMoveSource source = BotMoveSource::Search;
    Value bestScore = 0;      // engine score of the best move (side to move POV)
    Value chosenScore = 0;    // engine score of the chosen move
    std::vector<RootLine> candidates;
};

// Chooses a human-like move for `bot` in position `pos` (which must have legal moves).
// `history` is the list of moves from the standard start (for the opening book);
// pass nullptr to disable the book (e.g. for games from a custom position).
// `search` is reused between calls.
// `maxThinkMs` (optional) caps the search time, e.g. when the bot's clock is low.
BotDecision choose_bot_move(const BotProfile& bot, Search& search, const Position& pos, std::mt19937& rng,
                            const std::vector<Move>* gameFromStart = nullptr, int maxThinkMs = 0);

// Picks a random chat line for an event (empty if the bot has nothing to say).
std::string bot_chat(const BotProfile& bot, ChatEvent e, std::mt19937& rng);

}  // namespace chess
