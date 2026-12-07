#include "bot.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "movegen.h"
#include "openings.h"

namespace chess {

namespace {

// ---------------------------------------------------------------- skill model
//
// A bot's strength comes from four knobs, all derived from its rating:
//  * search depth / time            -> how far ahead it can calculate
//  * softmax temperature            -> how often it picks a slightly (or much) worse move
//  * "intuition" blunder chance     -> plays a natural-looking move without calculating
//  * missed mate chance             -> overlooks mate in one
// The table was tuned by self-play so neighbouring levels score roughly 60-70 %
// against each other; ratings are a guide, not an official scale.

struct SkillRow {
    int elo, depth, movetime, multiPV;
    double temperature, blunder, missMate;
    int bookPlies;
};

// clang-format off
const SkillRow SkillTable[] = {
    { 250, 1,    0, 64, 420, 0.45,  0.60,  2},
    { 400, 1,    0, 64, 300, 0.35,  0.45,  2},
    { 550, 2,    0, 64, 210, 0.26,  0.30,  4},
    { 700, 2,    0, 64, 150, 0.19,  0.20,  4},
    { 850, 2,    0, 64, 110, 0.13,  0.12,  6},
    {1000, 3,    0, 40,  80, 0.09,  0.07,  6},
    {1100, 3,    0, 32,  65, 0.07,  0.05,  8},
    {1200, 4,    0, 24,  50, 0.05,  0.03,  8},
    {1350, 4,    0, 16,  38, 0.035, 0.02, 10},
    {1500, 5,    0, 12,  28, 0.02,  0.01, 10},
    {1650, 6,    0, 10,  20, 0.012, 0.0,  12},
    {1800, 7,    0,  8,  14, 0.006, 0.0,  14},
    {2000, 8,    0,  6,   9, 0.002, 0.0,  16},
    {2200, 10,   0,  5,   5, 0.0,   0.0,  18},
    {2400, 0,  500,  4, 2.5, 0.0,   0.0,  20},
    {2600, 0, 1000,  3,   1, 0.0,   0.0,  24},
    {3000, 0, 2000,  1,   0, 0.0,   0.0,  30},
};
// clang-format on

const int PieceValue[PIECE_TYPE_NB] = {0, 100, 320, 330, 500, 950, 0};

// ---------------------------------------------------------------- bot roster

struct ChatSet {
    std::vector<std::string> lines[int(ChatEvent::Count)];
};

// Generic lines used when a bot has nothing specific to say
const ChatSet& generic_chat() {
    static ChatSet c = [] {
        ChatSet s;
        auto& L = s.lines;
        L[int(ChatEvent::Greeting)] = {"Hi! Good luck, have fun.", "Let's play!", "Ready when you are."};
        L[int(ChatEvent::BotGoodMove)] = {"I like that move.", "Hmm, that worked out nicely.", "Did you see that coming?"};
        L[int(ChatEvent::BotBlunder)] = {"Oops.", "Wait, I didn't mean that!", "Uh oh, that was a mistake."};
        L[int(ChatEvent::OpponentBlunder)] = {"Are you sure about that?", "Thank you!", "I think you missed something."};
        L[int(ChatEvent::OpponentGoodMove)] = {"Nice move!", "Ooh, strong.", "Good one."};
        L[int(ChatEvent::BotGivesCheck)] = {"Check!", "Check.", "Your king looks a bit nervous."};
        L[int(ChatEvent::BotWinning)] = {"I think I'm doing well here.", "Things are going my way."};
        L[int(ChatEvent::BotLosing)] = {"You're playing really well.", "I'm in trouble, aren't I?"};
        L[int(ChatEvent::BotWins)] = {"Good game! Want a rematch?", "GG! That was fun."};
        L[int(ChatEvent::BotLoses)] = {"Well played! You earned that one.", "GG, you were better today."};
        L[int(ChatEvent::Draw)] = {"A draw! Nobody loses.", "Good game, we're even."};
        return s;
    }();
    return c;
}

struct BotBuilder {
    BotProfile p;
    BotBuilder(std::string id, std::string name, int elo, BotCategory cat, uint32_t color, std::string text) {
        p.id = std::move(id);
        p.name = std::move(name);
        p.elo = elo;
        p.category = cat;
        p.avatarColor = color;
        p.avatarText = std::move(text);
    }
    BotBuilder& from(std::string c) { p.country = std::move(c); return *this; }
    BotBuilder& tagline(std::string t) { p.tagline = std::move(t); return *this; }
    BotBuilder& bio(std::string b) { p.bio = std::move(b); return *this; }
    BotBuilder& style(BotStyle s) { p.style = s; return *this; }
    BotBuilder& white(std::vector<std::string> v) { p.repertoireWhite = std::move(v); return *this; }
    BotBuilder& black(std::vector<std::string> v) { p.repertoireBlack = std::move(v); return *this; }
    BotBuilder& say(ChatEvent e, std::vector<std::string> v) { p.chat[int(e)] = std::move(v); return *this; }
    operator BotProfile() const { return p; }
};

BotStyle S(int aggression, int greed, int caution, int queenLove, int pawnLove, int tradeLove, int kingWalk = 0) {
    BotStyle s;
    s.aggression = aggression;
    s.greed = greed;
    s.caution = caution;
    s.queenLove = queenLove;
    s.pawnLove = pawnLove;
    s.tradeLove = tradeLove;
    s.kingWalk = kingWalk;
    return s;
}

using E = ChatEvent;
using C = BotCategory;

std::vector<BotProfile> make_bots() {
    std::vector<BotProfile> v;
    // ---------------- Beginner
    v.push_back(BotBuilder("pip", "Pip", 250, C::Beginner, 0xF5A623, "Pi")
                    .from("Toy Box")
                    .tagline("A wind-up robot puppy taking its very first steps.")
                    .bio("Pip learned how the pieces move yesterday and is very excited about it. "
                         "It loves grabbing anything that isn't nailed down, and it forgets to look "
                         "behind itself. A perfect first opponent.")
                    .style(S(0, 45, 0, 10, 10, 0))
                    .say(E::Greeting, {"Beep boop! Pip wants to play!", "Woof! *whirr* Hello!"})
                    .say(E::BotGoodMove, {"Beep! Pip got a piece!", "*happy whirring*"})
                    .say(E::BotBlunder, {"Bzzt... Pip is confused.", "*sad beep*"})
                    .say(E::BotWins, {"Pip won?! BEEP BEEP BEEP!"})
                    .say(E::BotLoses, {"Good game! Pip will practice more. *wags tail*"}));
    v.push_back(BotBuilder("mabel", "Mabel", 400, C::Beginner, 0xC37BC9, "Ma")
                    .from("England")
                    .tagline("Retired librarian who read one chess book. Half of it.")
                    .bio("Mabel spent forty years shelving books and finally has time for chess. "
                         "She plays carefully, keeps her king tucked away, and offers you tea "
                         "between moves. She does not always notice when her pieces are attacked.")
                    .style(S(0, 15, 30, 0, 5, 10))
                    .white({"e4 e5 Nf3", "d4 d5"})
                    .black({"e4 e5", "d4 d5"})
                    .say(E::Greeting, {"Oh, hello dear. Shall we have a quiet game?", "Tea's brewing. Your move first, love."})
                    .say(E::BotBlunder, {"Oh dear, I don't think I should have done that.", "Goodness, my reading glasses!"})
                    .say(E::OpponentBlunder, {"Are you quite sure, dear?"})
                    .say(E::BotWins, {"Well, would you look at that! Another cup to celebrate?"})
                    .say(E::BotLoses, {"Lovely game, dear. You're far too clever for me."}));
    v.push_back(BotBuilder("otto", "Otto", 550, C::Beginner, 0x4FC3F7, "Ot")
                    .from("Germany")
                    .tagline("Nine years old. The queen is his favourite piece. By far.")
                    .bio("Otto discovered that the queen can move anywhere and has never looked "
                         "back. Expect her to come out early and go hunting. If you can trap her, "
                         "Otto will be very upset.")
                    .style(S(20, 25, 0, 45, 0, -10))
                    .white({"e4 e5 Qh5", "e4 e5 Bc4 Nc6 Qh5", "e4 e5 Qf3"})
                    .black({"e4 e5", "d4 e5"})
                    .say(E::Greeting, {"My queen is going to get you!", "Hi! Do you like queens? I LOVE queens."})
                    .say(E::BotGoodMove, {"QUEEN POWER!", "Ha! Did you see my queen?"})
                    .say(E::BotBlunder, {"Nooo, not my pieces!"})
                    .say(E::BotWins, {"I won! My queen did it!"})
                    .say(E::BotLoses, {"That's not fair... okay, good game. Rematch?"}));
    v.push_back(BotBuilder("rosa", "Rosa", 700, C::Beginner, 0xEF6C57, "Ro")
                    .from("Spain")
                    .tagline("Plays at the café every Sunday, between espressos.")
                    .bio("Rosa likes a lively game with lots of pawns marching up the board. "
                         "She knows a couple of openings and the rule about knights on the rim. "
                         "Mostly.")
                    .style(S(10, 15, 5, 0, 25, 0))
                    .white({"e4 e5 Nf3 Nc6 Bc4", "e4 c5 Nf3"})
                    .black({"e4 e5 Nf3 Nc6", "d4 d5 c4 e6"})
                    .say(E::Greeting, {"¡Hola! One more espresso and I'm ready.", "Let's have a fun one!"})
                    .say(E::BotWins, {"¡Qué bien! Good game, friend."})
                    .say(E::BotLoses, {"Ay, you got me. Well played!"}));
    v.push_back(BotBuilder("bruno", "Bruno", 850, C::Beginner, 0x8D6E63, "Br")
                    .from("Brazil")
                    .tagline("Gym teacher. Attacks first, asks questions never.")
                    .bio("Bruno treats chess like a sprint: develop fast, charge the king, and "
                         "hope for the best. He loves checks and captures, so keep your pieces "
                         "protected and punish his overextended attacks.")
                    .style(S(45, 25, 0, 10, 10, 0))
                    .white({"e4 e5 f4", "e4 e5 Nf3 Nc6 Bc4 Nf6 Ng5"})
                    .black({"e4 e5 Nf3 Nc6 Bc4 Nf6", "d4 d5"})
                    .say(E::Greeting, {"Let's GO! No warm-up needed!", "Ready for some action?"})
                    .say(E::BotGivesCheck, {"CHECK! Keep moving!", "Check! Feel the pressure!"})
                    .say(E::BotWins, {"Victory lap! Good hustle out there."})
                    .say(E::BotLoses, {"Argh! Okay, okay, you win this round. Good game!"}));

    // ---------------- Intermediate
    v.push_back(BotBuilder("priya", "Priya", 1000, C::Intermediate, 0x26A69A, "Pr")
                    .from("India")
                    .tagline("Computer science student who studies openings between exams.")
                    .bio("Priya plays solid, principled chess: control the centre, develop, castle. "
                         "She rarely hangs pieces outright but can still be out-calculated in "
                         "sharp positions.")
                    .style(S(5, 5, 20, 0, 0, 5))
                    .white({"d4 d5 c4 e6 Nc3 Nf6", "d4 Nf6 c4 e6 Nc3 Bb4", "e4 e5 Nf3 Nc6 Bb5"})
                    .black({"e4 c6 d4 d5", "d4 d5 c4 c6"})
                    .say(E::Greeting, {"Hi! I've been practising my openings, let's see if it helps.", "Good luck!"})
                    .say(E::BotWins, {"GG! I'll add this one to my notes."})
                    .say(E::BotLoses, {"Well played! I need to review this game."}));
    v.push_back(BotBuilder("gus", "Gambit Gus", 1100, C::Personality, 0xE53935, "GG")
                    .from("Australia")
                    .tagline("Pawns are for sacrificing. Every single game.")
                    .bio("Gus never met a gambit he didn't like. King's Gambit, Danish, Smith-Morra, "
                         "Evans: if it gives up material for an attack, he plays it. Accept his "
                         "gifts if you dare, but be ready to defend.")
                    .style(S(40, -10, -10, 5, 15, -15))
                    .white({"e4 e5 f4", "e4 e5 d4 exd4 c3", "e4 c5 d4 cxd4 c3", "e4 e5 Nf3 Nc6 Bc4 Bc5 b4",
                            "d4 d5 e4"})
                    .black({"e4 e5 Nf3 f5", "e4 e5 Nf3 Nc6 Bc4 Nf6 Ng5 Bc5", "d4 Nf6 c4 e5", "d4 Nf6 c4 c5 d5 b5"})
                    .say(E::Greeting, {"G'day! Hope you like free pawns.", "Gambits incoming, mate!"})
                    .say(E::BotGoodMove, {"Who needs material when you've got initiative?"})
                    .say(E::BotLosing, {"Fortune favours the bold... usually."})
                    .say(E::BotWins, {"That's how you play a gambit! Good game."})
                    .say(E::BotLoses, {"You survived the storm. Respect!"}));
    v.push_back(BotBuilder("lena", "Lena", 1200, C::Intermediate, 0x5C6BC0, "Le")
                    .from("Sweden")
                    .tagline("Club regular. Loves the Caro-Kann and quiet endgames.")
                    .bio("Lena plays for small advantages and happily trades pieces into an "
                         "endgame she understands better than you. Patience is her weapon.")
                    .style(S(0, 0, 25, 0, 5, 20))
                    .white({"d4 d5 c4 c6", "c4 e5 Nc3 Nf6", "Nf3 d5 g3"})
                    .black({"e4 c6 d4 d5 Nc3 dxe4 Nxe4 Bf5", "e4 c6 d4 d5 e5", "d4 d5 c4 c6 Nf3 Nf6"})
                    .say(E::Greeting, {"Hej! Let's have a nice long game.", "Good luck. I'll try to be patient."})
                    .say(E::BotWins, {"Thank you for the game! The endgame was fun."})
                    .say(E::BotLoses, {"Very nice, you deserved it."}));
    v.push_back(BotBuilder("pete", "Pawnstorm Pete", 1150, C::Personality, 0x7CB342, "PP")
                    .from("Canada")
                    .tagline("Why move pieces when you can push pawns?")
                    .bio("Pete believes every pawn dreams of becoming a queen and he intends to "
                         "help them all. Expect pawn storms on both wings, sometimes in front of "
                         "his own king.")
                    .style(S(20, 5, -10, 0, 45, 0))
                    .white({"b4", "f4", "e4 e5 f4", "g4"})
                    .black({"e4 g6", "d4 f5", "e4 e5 Nf3 d5"})
                    .say(E::Greeting, {"Hey there! My pawns are ready to march, eh?"})
                    .say(E::BotGoodMove, {"Forward, little pawns!"})
                    .say(E::BotWins, {"The pawns did it again! Good game, bud."})
                    .say(E::BotLoses, {"Sorry, pawns. We'll get 'em next time. GG!"}));
    v.push_back(BotBuilder("diego", "Diego", 1350, C::Intermediate, 0xFFB300, "Di")
                    .from("Mexico")
                    .tagline("Tactics puzzle addict. Sees forks in his sleep.")
                    .bio("Diego solves puzzles every morning and it shows: loose pieces, back-rank "
                         "weaknesses and pins will be found. His strategic understanding is still "
                         "catching up with his tactics.")
                    .style(S(25, 15, 0, 5, 0, 0))
                    .white({"e4 e5 Nf3 Nc6 d4", "e4 c5 Nf3 d6 d4", "e4 e6 d4 d5 e5"})
                    .black({"e4 e5 Nf3 Nc6 Bc4 Nf6", "d4 Nf6 c4 g6"})
                    .say(E::Greeting, {"¡Hola! I hope you protected all your pieces."})
                    .say(E::BotGoodMove, {"Tactic spotted!", "Fork? Pin? Something good, anyway."})
                    .say(E::BotWins, {"That combination was beautiful, no? Good game!"})
                    .say(E::BotLoses, {"You out-tricked me. Nice!"}));

    // ---------------- Advanced
    v.push_back(BotBuilder("hana", "Hana", 1500, C::Advanced, 0xAB47BC, "Ha")
                    .from("Japan")
                    .tagline("Calm positional player. Every piece has its square.")
                    .bio("Hana prefers slow manoeuvring games where she can improve her pieces "
                         "one by one. She punishes weak pawns and loose squares, and rarely "
                         "makes the same mistake twice.")
                    .style(S(0, 0, 15, 0, 5, 10))
                    .white({"d4 Nf6 c4 e6 g3", "d4 d5 c4 e6 Nc3 Nf6 Bg5", "Nf3 d5 c4"})
                    .black({"d4 Nf6 c4 e6 Nc3 Bb4", "e4 e6 d4 d5 Nc3 Nf6", "c4 e5"})
                    .say(E::Greeting, {"Konnichiwa. I look forward to a good game."})
                    .say(E::BotWins, {"Thank you. Your play was interesting."})
                    .say(E::BotLoses, {"Well played. I have much to learn from this game."}));
    v.push_back(BotBuilder("wall", "The Wall", 1300, C::Personality, 0x78909C, "TW")
                    .from("Fortress")
                    .tagline("Defends everything. Trades everything. Draws a lot.")
                    .bio("The Wall plays the same solid setup every game, castles early, and "
                         "offers trades at every opportunity. To beat it you'll need patience and "
                         "a real plan, because cheap tricks bounce right off.")
                    .style(S(-20, 0, 50, -10, -5, 30))
                    .white({"d4 d5 Bf4", "d4 Nf6 Nf3 e6 Bf4", "d4 d5 Nf3 Nf6 Bf4"})
                    .black({"e4 c6 d4 d5 exd5 cxd5", "e4 e6 d4 d5 exd5 exd5", "d4 d5 c4 e6"})
                    .say(E::Greeting, {"...", "You shall not pass."})
                    .say(E::BotGoodMove, {"Solid.", "Fortified."})
                    .say(E::BotWins, {"The wall stands."})
                    .say(E::BotLoses, {"A crack in the wall. Well done."})
                    .say(E::Draw, {"Nobody gets through. Draw."}));
    v.push_back(BotBuilder("bongo", "King Bongo", 900, C::Personality, 0xFFD54F, "KB")
                    .from("The Palace")
                    .tagline("A king should lead from the front. Literally.")
                    .bio("King Bongo refuses to hide behind his pawns. He opens with his king, "
                         "walks it into the centre and dares you to do something about it. Can "
                         "you checkmate a king who isn't afraid?")
                    .style(S(5, 10, -30, 0, 5, 0, 60))
                    .white({"e4 e5 Ke2"})
                    .black({"e4 e5 Nf3 Ke7", "d4 e6 c4 Ke7"})
                    .say(E::Greeting, {"Kneel before the king! He's coming over to say hi."})
                    .say(E::BotGoodMove, {"His Majesty approves."})
                    .say(E::BotGivesCheck, {"Even the king can give check, peasant!"})
                    .say(E::BotWins, {"Long live the king!"})
                    .say(E::BotLoses, {"The king has fallen... but he walked bravely."}));
    v.push_back(BotBuilder("queenbee", "Queen Bee", 750, C::Personality, 0xFDD835, "QB")
                    .from("The Hive")
                    .tagline("Brings the queen out on move two. Every time.")
                    .bio("Queen Bee goes straight for the sweet spots with her queen, hunting for "
                         "quick checkmates on f7 and f2. Develop your pieces with tempo and she'll "
                         "buzz off.")
                    .style(S(25, 20, -5, 70, 0, -5))
                    .white({"e4 e5 Qh5", "e4 e5 Bc4 Nc6 Qh5", "e4 e5 Qf3"})
                    .black({"e4 e5 Nf3 Qf6", "e4 Nc6 Nf3 e5", "d4 e5 dxe5 Qh4"})
                    .say(E::Greeting, {"Bzzzz! My queen is looking for honey on f7."})
                    .say(E::BotGoodMove, {"Bzzz! Sweet!"})
                    .say(E::BotWins, {"Buzz buzz, checkmate!"})
                    .say(E::BotLoses, {"You swatted me. Good game!"}));
    v.push_back(BotBuilder("viktor", "Viktor", 1650, C::Advanced, 0x37474F, "Vi")
                    .from("Ukraine")
                    .tagline("Sharp Sicilian player who calculates everything.")
                    .bio("Viktor goes for the most complicated positions he can find. Expect "
                         "opposite-side castling, pawn storms and piece sacrifices. One slip and "
                         "the game is over, for either side.")
                    .style(S(25, 5, 0, 0, 5, -10))
                    .white({"e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 a6 Be3", "e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6 O-O"})
                    .black({"e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 a6", "d4 Nf6 c4 g6 Nc3 Bg7 e4 d6"})
                    .say(E::Greeting, {"Let's make it sharp.", "I hope you calculated your openings."})
                    .say(E::BotWins, {"Complications favour the prepared. GG."})
                    .say(E::BotLoses, {"You calculated better today. Respect."}));
    v.push_back(BotBuilder("amara", "Amara", 1800, C::Advanced, 0x00897B, "Am")
                    .from("Nigeria")
                    .tagline("Endgame specialist. Trade down at your own risk.")
                    .bio("Amara simplifies whenever she's even slightly better, then grinds you "
                         "down in the endgame with precise king and rook play.")
                    .style(S(0, 0, 10, 0, 5, 25))
                    .white({"d4 d5 c4 c6 Nf3 Nf6 Nc3", "e4 e5 Nf3 Nc6 Bb5 Nf6 O-O Nxe4 d4"})
                    .black({"e4 e5 Nf3 Nc6 Bb5 Nf6", "d4 d5 c4 c6 Nf3 Nf6 Nc3 e6"})
                    .say(E::Greeting, {"Hello! Let's see who knows their endgames."})
                    .say(E::BotWinning, {"This endgame is looking good for me."})
                    .say(E::BotWins, {"The endgame never lies. Good game!"})
                    .say(E::BotLoses, {"Beautifully played. Well deserved."}));

    // ---------------- Master
    v.push_back(BotBuilder("kell", "Coach Kell", 2000, C::Master, 0x6D4C41, "CK")
                    .from("Scotland")
                    .tagline("Club coach with thirty years of experience and a red pen.")
                    .bio("Coach Kell has trained hundreds of juniors. He plays classical, healthy "
                         "chess and will happily explain afterwards exactly where you went wrong.")
                    .style(S(5, 0, 10, 0, 0, 5))
                    .white({"e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6 O-O Be7 Re1 b5 Bb3 d6 c3 O-O", "d4 d5 c4 e6 Nc3 Nf6 Bg5"})
                    .black({"e4 e5 Nf3 Nc6 Bb5 a6", "d4 Nf6 c4 e6 Nc3 Bb4"})
                    .say(E::Greeting, {"Right then. Show me what you've learned."})
                    .say(E::OpponentBlunder, {"Hmm. We'll be talking about that move later."})
                    .say(E::OpponentGoodMove, {"Good, good. That's the right idea."})
                    .say(E::BotWins, {"Good effort. Have a look at the game review, there's a lesson in there."})
                    .say(E::BotLoses, {"Excellent! That's the best I've seen you play."}));
    v.push_back(BotBuilder("sofia", "Sofia", 2200, C::Master, 0xD81B60, "So")
                    .from("Italy")
                    .tagline("International Master strength. King's Indian fanatic.")
                    .bio("Sofia combines deep preparation with a fearless attacking style. Her "
                         "kingside attacks in the King's Indian are legendary at her club.")
                    .style(S(20, 0, 0, 0, 5, -5))
                    .white({"e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 g6 Be3 Bg7 f3", "d4 Nf6 c4 e6 g3"})
                    .black({"d4 Nf6 c4 g6 Nc3 Bg7 e4 d6 Nf3 O-O Be2 e5 O-O Nc6", "e4 c5 Nf3 d6"})
                    .say(E::Greeting, {"Ciao! Let's have a real fight."})
                    .say(E::BotWins, {"Bella partita! Thanks for the game."})
                    .say(E::BotLoses, {"Bravo! That was very strong."}));
    v.push_back(BotBuilder("orion", "Orion", 2400, C::Master, 0x283593, "Or")
                    .from("Unknown")
                    .tagline("Grandmaster-level precision. Rarely makes a mistake.")
                    .bio("Nobody knows where Orion learned to play. It plays deep, accurate chess "
                         "in every phase of the game. Beating it is a real achievement.")
                    .style(S(5, 0, 5, 0, 0, 0))
                    .white({"d4 Nf6 c4 e6 g3 d5 Bg2 Be7", "e4 e5 Nf3 Nc6 Bb5 Nf6 O-O Nxe4 d4"})
                    .black({"e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 a6", "d4 Nf6 c4 e6 Nc3 Bb4"})
                    .say(E::Greeting, {"Greetings. Begin when ready."})
                    .say(E::BotWins, {"A well-fought game. Thank you."})
                    .say(E::BotLoses, {"Impressive. The stars did not foresee this."}));
    v.push_back(BotBuilder("nova", "Nova", 2600, C::Engine, 0x00ACC1, "No")
                    .from("Server rack 7")
                    .tagline("Super-GM engine with a pinch of creativity.")
                    .bio("Nova runs the full engine with a little randomness among the very best "
                         "moves, so its games are varied. Strong enough to punish almost anything.")
                    .style(S(5, 0, 0, 0, 0, 0))
                    .say(E::Greeting, {"Initialising... ready."})
                    .say(E::BotWins, {"Game complete. Result logged."})
                    .say(E::BotLoses, {"Anomaly detected: I lost. Congratulations."}));
    v.push_back(BotBuilder("titan", "Titan", 3000, C::Engine, 0x212121, "Ti")
                    .from("The Cloud")
                    .tagline("The full engine at maximum strength. No mercy.")
                    .bio("Titan always plays the move its search thinks is best and takes its "
                         "full thinking time. Use it to test yourself or to check your analysis.")
                    .say(E::Greeting, {"Maximum strength. Good luck."})
                    .say(E::BotWins, {"1-0. Or 0-1. Either way, I win."})
                    .say(E::BotLoses, {"...that should not have happened. Well played."}));

    std::stable_sort(v.begin(), v.end(), [](const BotProfile& a, const BotProfile& b) {
        if (a.category != b.category) return int(a.category) < int(b.category);
        return a.elo < b.elo;
    });
    return v;
}

// ---------------------------------------------------------------- move selection helpers

PieceType victim_of(const Position& pos, Move m) {
    if (m.flag() == EN_PASSANT) return PAWN;
    return type_of(pos.piece_on(m.to()));
}

// Taste of the bot for a move, in centipawns
int style_bonus(const BotStyle& st, const Position& pos, Move m) {
    Color us = pos.side_to_move();
    PieceType pt = type_of(pos.piece_on(m.from()));
    Square enemyKing = pos.king_square(~us);
    int bonus = 0;

    if (pos.is_capture(m)) {
        PieceType victim = victim_of(pos, m);
        bonus += st.greed + st.greed * PieceValue[victim] / 1000;
        if (std::abs(PieceValue[victim] - PieceValue[pt]) <= 50 && pt != PAWN) bonus += st.tradeLove;
    }
    if (pt == QUEEN) bonus += st.queenLove;
    if (pt == PAWN) {
        bonus += st.pawnLove;
        // Pawn storm towards the enemy king
        if (std::abs(file_of(m.from()) - file_of(enemyKing)) <= 1) bonus += st.aggression / 3;
        // Moving the pawns in front of our own king
        Square ourKing = pos.king_square(us);
        if (std::abs(file_of(m.from()) - file_of(ourKing)) <= 1 && relative_rank(us, m.from()) == 1 &&
            file_of(ourKing) != 3 && file_of(ourKing) != 4)
            bonus -= st.caution;
    }
    if (pt == KING) {
        if (m.flag() == CASTLING)
            bonus += st.caution * 2 + 5;
        else
            bonus += st.kingWalk - st.caution / 2;
    }
    if (pt != KING && pt != PAWN && bb::Distance[m.to()][enemyKing] <= 2) bonus += st.aggression / 2;

    // Checks
    Position p = pos;
    p.do_move(m);
    if (p.in_check()) bonus += st.aggression;
    return bonus;
}

// A quick, "intuitive" move the way a beginner finds moves: captures and checks
// stand out, then developing moves, with plenty of randomness.
Move intuitive_move(const Position& pos, const BotStyle& st, std::mt19937& rng) {
    MoveList list;
    generate_legal(pos, list);
    std::vector<double> w;
    w.reserve(size_t(list.size()));
    for (const auto& em : list) {
        Move m = em.move;
        double weight = 1.0;
        if (pos.is_capture(m)) weight += 2.0 + PieceValue[victim_of(pos, m)] / 150.0;
        PieceType pt = type_of(pos.piece_on(m.from()));
        if ((pt == KNIGHT || pt == BISHOP) && relative_rank(pos.side_to_move(), m.from()) == 0) weight += 1.0;
        if (pt == KING && m.flag() != CASTLING) weight *= 0.4;
        weight *= std::exp(std::max(-2.0, std::min(2.0, style_bonus(st, pos, m) / 40.0)));
        w.push_back(weight);
    }
    std::discrete_distribution<int> dist(w.begin(), w.end());
    return list[dist(rng)].move;
}

// Opening move from the bot's repertoire (lines that start with the game so far)
Move repertoire_move(const BotProfile& bot, const Position& pos, const std::vector<Move>& game, std::mt19937& rng) {
    const auto& lines = pos.side_to_move() == WHITE ? bot.repertoireWhite : bot.repertoireBlack;
    std::vector<Move> options;
    for (const std::string& line : lines) {
        Position p;
        std::istringstream ss(line);
        std::string san;
        size_t i = 0;
        bool matches = true;
        Move next = Move::none();
        while (ss >> san) {
            Move m = p.parse_san(san);
            if (!m) {
                matches = false;
                break;
            }
            if (i < game.size()) {
                if (game[i] != m) {
                    matches = false;
                    break;
                }
            } else {
                next = m;
                break;
            }
            p.do_move(m);
            ++i;
        }
        if (matches && next) options.push_back(next);
    }
    if (options.empty()) return Move::none();
    std::uniform_int_distribution<size_t> d(0, options.size() - 1);
    return options[d(rng)];
}

double clamp_score(Value v) { return std::max(-3000, std::min(3000, v)); }

}  // namespace

// ---------------------------------------------------------------- public API

const std::vector<BotProfile>& all_bots() {
    static const std::vector<BotProfile> bots = make_bots();
    return bots;
}

const BotProfile* find_bot(const std::string& id) {
    for (const auto& b : all_bots())
        if (b.id == id) return &b;
    return nullptr;
}

const char* category_name(BotCategory c) {
    switch (c) {
        case BotCategory::Beginner: return "Beginner";
        case BotCategory::Intermediate: return "Intermediate";
        case BotCategory::Advanced: return "Advanced";
        case BotCategory::Master: return "Master";
        case BotCategory::Personality: return "Personalities";
        case BotCategory::Engine: return "Engine";
    }
    return "";
}

BotSkill skill_for_elo(int elo) {
    const int n = int(sizeof(SkillTable) / sizeof(SkillTable[0]));
    const SkillRow* lo = &SkillTable[0];
    const SkillRow* hi = &SkillTable[n - 1];
    if (elo <= lo->elo) hi = lo;
    else if (elo >= hi->elo) lo = hi;
    else
        for (int i = 0; i + 1 < n; ++i)
            if (elo >= SkillTable[i].elo && elo <= SkillTable[i + 1].elo) {
                lo = &SkillTable[i];
                hi = &SkillTable[i + 1];
                break;
            }
    double t = hi->elo == lo->elo ? 0.0 : double(elo - lo->elo) / double(hi->elo - lo->elo);
    auto mix = [t](double a, double b) { return a + (b - a) * t; };

    BotSkill s;
    // Switch from fixed depth to fixed time where the table does
    if (lo->depth > 0 && hi->depth > 0) {
        s.depth = int(std::lround(mix(lo->depth, hi->depth)));
    } else if (lo->depth == 0) {
        s.depth = 0;
        s.movetimeMs = int(mix(lo->movetime, hi->movetime));
    } else {
        s.depth = t < 0.5 ? lo->depth : 0;
        s.movetimeMs = t < 0.5 ? 0 : hi->movetime;
    }
    s.multiPV = int(std::lround(mix(lo->multiPV, hi->multiPV)));
    s.temperature = mix(lo->temperature, hi->temperature);
    s.blunderChance = mix(lo->blunder, hi->blunder);
    s.missMateChance = mix(lo->missMate, hi->missMate);
    s.bookPlies = int(std::lround(mix(lo->bookPlies, hi->bookPlies)));
    // Humans take longer as they get stronger (the GUI fakes this "thinking")
    s.thinkMinMs = elo < 1000 ? 400 : elo < 2000 ? 600 : 300;
    s.thinkMaxMs = elo < 1000 ? 1500 : elo < 2000 ? 2500 : 1200;
    return s;
}

BotDecision choose_bot_move(const BotProfile& bot, Search& search, const Position& pos, std::mt19937& rng,
                            const std::vector<Move>* gameFromStart, int maxThinkMs) {
    BotDecision d;
    MoveList legal;
    generate_legal(pos, legal);
    if (legal.empty()) return d;
    if (legal.size() == 1) {
        d.move = legal[0].move;
        d.source = BotMoveSource::Forced;
        return d;
    }

    const BotSkill skill = skill_for_elo(bot.elo);
    std::uniform_real_distribution<double> uni(0.0, 1.0);

    // 1. Opening book: own repertoire first, then the general opening table
    if (gameFromStart && int(gameFromStart->size()) < skill.bookPlies) {
        Move m = repertoire_move(bot, pos, *gameFromStart, rng);
        if (!m && is_book_position(Position(), *gameFromStart)) {
            auto book = book_moves(pos);
            if (!book.empty()) {
                std::vector<double> w;
                for (const auto& b : book) w.push_back(b.weight);
                std::discrete_distribution<int> dist(w.begin(), w.end());
                m = book[size_t(dist(rng))].move;
            }
        }
        if (m && legal.contains(m)) {
            d.move = m;
            d.source = BotMoveSource::Book;
            return d;
        }
    }

    // 2. Search the candidate moves
    SearchLimits limits;
    limits.depth = skill.depth;
    limits.movetime = skill.depth ? 0 : skill.movetimeMs;
    limits.multiPV = std::min(skill.multiPV, legal.size());
    if (maxThinkMs > 0) limits.movetime = limits.movetime ? std::min<int64_t>(limits.movetime, maxThinkMs) : maxThinkMs;
    SearchResult r = search.go(pos, limits);
    d.candidates = r.lines;
    if (d.candidates.empty()) d.candidates.push_back({r.bestMove, r.score, {r.bestMove}});
    d.bestScore = d.candidates.front().score;

    // 3. Sometimes play on "intuition" without calculating (beginners)
    if (skill.blunderChance > 0 && uni(rng) < skill.blunderChance) {
        Move m = intuitive_move(pos, bot.style, rng);
        // Even beginners take a mate in one they can see
        bool mateAvailable = d.bestScore >= mate_in(1);
        if (!mateAvailable || uni(rng) < skill.missMateChance) {
            d.move = m;
            d.source = BotMoveSource::Intuition;
            d.chosenScore = d.bestScore;
            for (const auto& c : d.candidates)
                if (c.move == m) d.chosenScore = c.score;
            return d;
        }
    }

    // 4. Weighted choice among the candidates: weaker bots and personal taste
    //    make the bot pick moves that are not the engine's first choice.
    std::vector<const RootLine*> pool;
    for (const auto& c : d.candidates) pool.push_back(&c);
    if (d.bestScore >= mate_in(1) && pool.size() > 1 && uni(rng) < skill.missMateChance) {
        pool.erase(pool.begin());  // overlooks the mate in one
    }

    const double T = skill.temperature;
    if (T <= 0.0) {
        d.move = pool.front()->move;
        d.chosenScore = pool.front()->score;
        d.source = BotMoveSource::Search;
        return d;
    }

    // Style matters more for weaker bots, but always a little
    const double styleScale = std::max(0.35, std::min(1.5, T / 60.0));
    std::vector<double> adjusted;
    double best = -1e9;
    for (const RootLine* c : pool) {
        double s = clamp_score(c->score) + styleScale * style_bonus(bot.style, pos, c->move);
        adjusted.push_back(s);
        best = std::max(best, s);
    }
    std::vector<double> weights;
    for (double s : adjusted) weights.push_back(std::exp((s - best) / T));
    std::discrete_distribution<int> dist(weights.begin(), weights.end());
    const RootLine* chosen = pool[size_t(dist(rng))];
    d.move = chosen->move;
    d.chosenScore = chosen->score;
    d.source = BotMoveSource::Search;
    return d;
}

std::string bot_chat(const BotProfile& bot, ChatEvent e, std::mt19937& rng) {
    const auto& own = bot.chat[int(e)];
    const auto& lines = own.empty() ? generic_chat().lines[int(e)] : own;
    if (lines.empty()) return {};
    std::uniform_int_distribution<size_t> d(0, lines.size() - 1);
    return lines[d(rng)];
}

}  // namespace chess
