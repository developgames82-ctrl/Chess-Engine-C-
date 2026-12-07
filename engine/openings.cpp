#include "openings.h"

#include <map>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace chess {

namespace {

// clang-format off
const std::vector<Opening> Openings = {
    // ---- 1.e4 e5
    {"C20", "King's Pawn Opening", "e4 e5"},
    {"C20", "King's Pawn Opening: Wayward Queen Attack", "e4 e5 Qh5"},
    {"C20", "Bongcloud Attack", "e4 e5 Ke2"},
    {"C23", "Bishop's Opening", "e4 e5 Bc4"},
    {"C24", "Bishop's Opening: Berlin Defense", "e4 e5 Bc4 Nf6"},
    {"C25", "Vienna Game", "e4 e5 Nc3"},
    {"C29", "Vienna Game: Vienna Gambit", "e4 e5 Nc3 Nf6 f4"},
    {"C21", "Center Game", "e4 e5 d4 exd4 Qxd4"},
    {"C21", "Danish Gambit", "e4 e5 d4 exd4 c3"},
    {"C30", "King's Gambit", "e4 e5 f4"},
    {"C33", "King's Gambit Accepted", "e4 e5 f4 exf4"},
    {"C30", "King's Gambit Declined: Classical Variation", "e4 e5 f4 Bc5"},
    {"C31", "King's Gambit Declined: Falkbeer Countergambit", "e4 e5 f4 d5"},
    {"C40", "King's Knight Opening", "e4 e5 Nf3"},
    {"C40", "Latvian Gambit", "e4 e5 Nf3 f5"},
    {"C40", "Elephant Gambit", "e4 e5 Nf3 d5"},
    {"C41", "Philidor Defense", "e4 e5 Nf3 d6"},
    {"C42", "Petrov's Defense", "e4 e5 Nf3 Nf6"},
    {"C42", "Petrov's Defense: Classical Attack", "e4 e5 Nf3 Nf6 Nxe5 d6 Nf3 Nxe4 d4"},
    {"C43", "Petrov's Defense: Steinitz Attack", "e4 e5 Nf3 Nf6 d4"},
    {"C44", "King's Knight Opening: Normal Variation", "e4 e5 Nf3 Nc6"},
    {"C44", "Ponziani Opening", "e4 e5 Nf3 Nc6 c3"},
    {"C45", "Scotch Game", "e4 e5 Nf3 Nc6 d4"},
    {"C45", "Scotch Game: Classical Variation", "e4 e5 Nf3 Nc6 d4 exd4 Nxd4 Bc5"},
    {"C45", "Scotch Game: Schmidt Variation", "e4 e5 Nf3 Nc6 d4 exd4 Nxd4 Nf6"},
    {"C44", "Scotch Gambit", "e4 e5 Nf3 Nc6 d4 exd4 Bc4"},
    {"C46", "Three Knights Opening", "e4 e5 Nf3 Nc6 Nc3"},
    {"C47", "Four Knights Game", "e4 e5 Nf3 Nc6 Nc3 Nf6"},
    {"C48", "Four Knights Game: Spanish Variation", "e4 e5 Nf3 Nc6 Nc3 Nf6 Bb5"},
    {"C47", "Four Knights Game: Scotch Variation", "e4 e5 Nf3 Nc6 Nc3 Nf6 d4"},
    {"C50", "Italian Game", "e4 e5 Nf3 Nc6 Bc4"},
    {"C50", "Italian Game: Giuoco Piano", "e4 e5 Nf3 Nc6 Bc4 Bc5"},
    {"C53", "Italian Game: Classical Variation", "e4 e5 Nf3 Nc6 Bc4 Bc5 c3"},
    {"C54", "Italian Game: Classical Variation, Main Line", "e4 e5 Nf3 Nc6 Bc4 Bc5 c3 Nf6 d4"},
    {"C50", "Italian Game: Giuoco Pianissimo", "e4 e5 Nf3 Nc6 Bc4 Bc5 d3"},
    {"C51", "Italian Game: Evans Gambit", "e4 e5 Nf3 Nc6 Bc4 Bc5 b4"},
    {"C52", "Italian Game: Evans Gambit Accepted", "e4 e5 Nf3 Nc6 Bc4 Bc5 b4 Bxb4"},
    {"C55", "Italian Game: Two Knights Defense", "e4 e5 Nf3 Nc6 Bc4 Nf6"},
    {"C57", "Italian Game: Two Knights Defense, Fried Liver Attack",
            "e4 e5 Nf3 Nc6 Bc4 Nf6 Ng5 d5 exd5 Nxd5 Nxf7"},
    {"C57", "Italian Game: Two Knights Defense, Traxler Counterattack", "e4 e5 Nf3 Nc6 Bc4 Nf6 Ng5 Bc5"},
    {"C58", "Italian Game: Two Knights Defense, Polerio Defense", "e4 e5 Nf3 Nc6 Bc4 Nf6 Ng5 d5 exd5 Na5"},
    {"C55", "Italian Game: Two Knights Defense, Modern Bishop's Opening", "e4 e5 Nf3 Nc6 Bc4 Nf6 d3"},
    {"C50", "Italian Game: Hungarian Defense", "e4 e5 Nf3 Nc6 Bc4 Be7"},
    {"C60", "Ruy Lopez", "e4 e5 Nf3 Nc6 Bb5"},
    {"C65", "Ruy Lopez: Berlin Defense", "e4 e5 Nf3 Nc6 Bb5 Nf6"},
    {"C67", "Ruy Lopez: Berlin Defense, Rio de Janeiro Variation",
            "e4 e5 Nf3 Nc6 Bb5 Nf6 O-O Nxe4 d4 Nd6 Bxc6 dxc6 dxe5 Nf5 Qxd8+ Kxd8"},
    {"C64", "Ruy Lopez: Classical Variation", "e4 e5 Nf3 Nc6 Bb5 Bc5"},
    {"C63", "Ruy Lopez: Schliemann Defense", "e4 e5 Nf3 Nc6 Bb5 f5"},
    {"C62", "Ruy Lopez: Steinitz Defense", "e4 e5 Nf3 Nc6 Bb5 d6"},
    {"C60", "Ruy Lopez: Morphy Defense", "e4 e5 Nf3 Nc6 Bb5 a6"},
    {"C68", "Ruy Lopez: Exchange Variation", "e4 e5 Nf3 Nc6 Bb5 a6 Bxc6"},
    {"C78", "Ruy Lopez: Morphy Defense, Normal Variation", "e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6 O-O"},
    {"C80", "Ruy Lopez: Open Variation", "e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6 O-O Nxe4"},
    {"C84", "Ruy Lopez: Closed Variation", "e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6 O-O Be7"},
    {"C88", "Ruy Lopez: Closed, Main Line", "e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6 O-O Be7 Re1 b5 Bb3 d6 c3 O-O"},
    {"C89", "Ruy Lopez: Marshall Attack", "e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6 O-O Be7 Re1 b5 Bb3 O-O c3 d5"},

    // ---- 1.e4 other
    {"B00", "King's Pawn Opening", "e4"},
    {"B00", "Nimzowitsch Defense", "e4 Nc6"},
    {"B00", "Owen Defense", "e4 b6"},
    {"B01", "Scandinavian Defense", "e4 d5"},
    {"B01", "Scandinavian Defense: Main Line", "e4 d5 exd5 Qxd5 Nc3 Qa5"},
    {"B01", "Scandinavian Defense: Mieses-Kotroc Variation", "e4 d5 exd5 Qxd5"},
    {"B01", "Scandinavian Defense: Modern Variation", "e4 d5 exd5 Nf6"},
    {"B01", "Scandinavian Defense: Valencian Variation", "e4 d5 exd5 Qxd5 Nc3 Qd8"},
    {"B02", "Alekhine Defense", "e4 Nf6"},
    {"B03", "Alekhine Defense: Four Pawns Attack", "e4 Nf6 e5 Nd5 d4 d6 c4 Nb6 f4"},
    {"B04", "Alekhine Defense: Modern Variation", "e4 Nf6 e5 Nd5 d4 d6 Nf3"},
    {"B06", "Modern Defense", "e4 g6"},
    {"B07", "Pirc Defense", "e4 d6 d4 Nf6 Nc3 g6"},
    {"B09", "Pirc Defense: Austrian Attack", "e4 d6 d4 Nf6 Nc3 g6 f4"},
    {"B10", "Caro-Kann Defense", "e4 c6"},
    {"B12", "Caro-Kann Defense: Advance Variation", "e4 c6 d4 d5 e5"},
    {"B13", "Caro-Kann Defense: Exchange Variation", "e4 c6 d4 d5 exd5 cxd5"},
    {"B14", "Caro-Kann Defense: Panov Attack", "e4 c6 d4 d5 exd5 cxd5 c4"},
    {"B15", "Caro-Kann Defense: Main Line", "e4 c6 d4 d5 Nc3 dxe4 Nxe4"},
    {"B18", "Caro-Kann Defense: Classical Variation", "e4 c6 d4 d5 Nc3 dxe4 Nxe4 Bf5"},
    {"B17", "Caro-Kann Defense: Karpov Variation", "e4 c6 d4 d5 Nc3 dxe4 Nxe4 Nd7"},
    {"B11", "Caro-Kann Defense: Two Knights Attack", "e4 c6 Nc3 d5 Nf3"},
    {"C00", "French Defense", "e4 e6"},
    {"C00", "French Defense: Knight Variation", "e4 e6 Nf3"},
    {"C01", "French Defense: Exchange Variation", "e4 e6 d4 d5 exd5 exd5"},
    {"C02", "French Defense: Advance Variation", "e4 e6 d4 d5 e5"},
    {"C02", "French Defense: Advance Variation, Main Line", "e4 e6 d4 d5 e5 c5 c3 Nc6 Nf3"},
    {"C03", "French Defense: Tarrasch Variation", "e4 e6 d4 d5 Nd2"},
    {"C10", "French Defense: Paulsen Variation", "e4 e6 d4 d5 Nc3"},
    {"C10", "French Defense: Rubinstein Variation", "e4 e6 d4 d5 Nc3 dxe4"},
    {"C11", "French Defense: Classical Variation", "e4 e6 d4 d5 Nc3 Nf6"},
    {"C15", "French Defense: Winawer Variation", "e4 e6 d4 d5 Nc3 Bb4"},
    {"B20", "Sicilian Defense", "e4 c5"},
    {"B20", "Sicilian Defense: Bowdler Attack", "e4 c5 Bc4"},
    {"B21", "Sicilian Defense: Smith-Morra Gambit", "e4 c5 d4 cxd4 c3"},
    {"B22", "Sicilian Defense: Alapin Variation", "e4 c5 c3"},
    {"B23", "Sicilian Defense: Closed", "e4 c5 Nc3"},
    {"B23", "Sicilian Defense: Grand Prix Attack", "e4 c5 Nc3 Nc6 f4"},
    {"B27", "Sicilian Defense: Hyperaccelerated Dragon", "e4 c5 Nf3 g6"},
    {"B30", "Sicilian Defense: Old Sicilian", "e4 c5 Nf3 Nc6"},
    {"B31", "Sicilian Defense: Rossolimo Variation", "e4 c5 Nf3 Nc6 Bb5"},
    {"B32", "Sicilian Defense: Open", "e4 c5 Nf3 Nc6 d4 cxd4 Nxd4"},
    {"B33", "Sicilian Defense: Sveshnikov Variation", "e4 c5 Nf3 Nc6 d4 cxd4 Nxd4 Nf6 Nc3 e5"},
    {"B35", "Sicilian Defense: Accelerated Dragon", "e4 c5 Nf3 Nc6 d4 cxd4 Nxd4 g6"},
    {"B40", "Sicilian Defense: French Variation", "e4 c5 Nf3 e6"},
    {"B44", "Sicilian Defense: Taimanov Variation", "e4 c5 Nf3 e6 d4 cxd4 Nxd4 Nc6"},
    {"B41", "Sicilian Defense: Kan Variation", "e4 c5 Nf3 e6 d4 cxd4 Nxd4 a6"},
    {"B50", "Sicilian Defense: Modern Variations", "e4 c5 Nf3 d6"},
    {"B51", "Sicilian Defense: Moscow Variation", "e4 c5 Nf3 d6 Bb5+"},
    {"B54", "Sicilian Defense: Open", "e4 c5 Nf3 d6 d4 cxd4 Nxd4"},
    {"B56", "Sicilian Defense: Classical Variation", "e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 Nc6"},
    {"B70", "Sicilian Defense: Dragon Variation", "e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 g6"},
    {"B72", "Sicilian Defense: Dragon Variation, Yugoslav Attack", "e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 g6 Be3 Bg7 f3"},
    {"B80", "Sicilian Defense: Scheveningen Variation", "e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 e6"},
    {"B90", "Sicilian Defense: Najdorf Variation", "e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 a6"},
    {"B90", "Sicilian Defense: Najdorf Variation, English Attack", "e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 a6 Be3"},
    {"B96", "Sicilian Defense: Najdorf Variation, Main Line", "e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 a6 Bg5"},

    // ---- 1.d4
    {"A40", "Queen's Pawn Opening", "d4"},
    {"A40", "Englund Gambit", "d4 e5"},
    {"A80", "Dutch Defense", "d4 f5"},
    {"A87", "Dutch Defense: Leningrad Variation", "d4 f5 g3 Nf6 Bg2 g6"},
    {"A84", "Dutch Defense: Stonewall Variation", "d4 f5 c4 Nf6 g3 e6 Bg2 d5"},
    {"D00", "Queen's Pawn Game", "d4 d5"},
    {"D02", "Queen's Pawn Game: London System", "d4 d5 Nf3 Nf6 Bf4"},
    {"D00", "London System", "d4 d5 Bf4"},
    {"A46", "London System", "d4 Nf6 Nf3 e6 Bf4"},
    {"D00", "Blackmar-Diemer Gambit", "d4 d5 e4 dxe4 Nc3"},
    {"D01", "Richter-Veresov Attack", "d4 d5 Nc3 Nf6 Bg5"},
    {"D05", "Colle System", "d4 d5 Nf3 Nf6 e3 e6 Bd3"},
    {"D06", "Queen's Gambit", "d4 d5 c4"},
    {"D07", "Queen's Gambit Declined: Chigorin Defense", "d4 d5 c4 Nc6"},
    {"D08", "Queen's Gambit Declined: Albin Countergambit", "d4 d5 c4 e5"},
    {"D20", "Queen's Gambit Accepted", "d4 d5 c4 dxc4"},
    {"D10", "Slav Defense", "d4 d5 c4 c6"},
    {"D11", "Slav Defense: Modern Line", "d4 d5 c4 c6 Nf3 Nf6"},
    {"D15", "Slav Defense: Three Knights Variation", "d4 d5 c4 c6 Nf3 Nf6 Nc3"},
    {"D43", "Semi-Slav Defense", "d4 d5 c4 c6 Nf3 Nf6 Nc3 e6"},
    {"D30", "Queen's Gambit Declined", "d4 d5 c4 e6"},
    {"D35", "Queen's Gambit Declined: Exchange Variation", "d4 d5 c4 e6 Nc3 Nf6 cxd5 exd5"},
    {"D37", "Queen's Gambit Declined: Three Knights Variation", "d4 d5 c4 e6 Nc3 Nf6 Nf3"},
    {"D53", "Queen's Gambit Declined: Modern Variation", "d4 d5 c4 e6 Nc3 Nf6 Bg5"},
    {"D32", "Tarrasch Defense", "d4 d5 c4 e6 Nc3 c5"},
    {"A45", "Indian Defense", "d4 Nf6"},
    {"A45", "Trompowsky Attack", "d4 Nf6 Bg5"},
    {"A51", "Budapest Gambit", "d4 Nf6 c4 e5"},
    {"A56", "Benoni Defense", "d4 Nf6 c4 c5"},
    {"A57", "Benko Gambit", "d4 Nf6 c4 c5 d5 b5"},
    {"A60", "Benoni Defense: Modern Variation", "d4 Nf6 c4 c5 d5 e6"},
    {"E00", "Indian Defense: East Indian", "d4 Nf6 c4 e6"},
    {"E01", "Catalan Opening", "d4 Nf6 c4 e6 g3"},
    {"E04", "Catalan Opening: Open Defense", "d4 Nf6 c4 e6 g3 d5 Bg2 dxc4"},
    {"E06", "Catalan Opening: Closed", "d4 Nf6 c4 e6 g3 d5 Bg2 Be7"},
    {"E11", "Bogo-Indian Defense", "d4 Nf6 c4 e6 Nf3 Bb4+"},
    {"E12", "Queen's Indian Defense", "d4 Nf6 c4 e6 Nf3 b6"},
    {"E20", "Nimzo-Indian Defense", "d4 Nf6 c4 e6 Nc3 Bb4"},
    {"E32", "Nimzo-Indian Defense: Classical Variation", "d4 Nf6 c4 e6 Nc3 Bb4 Qc2"},
    {"E40", "Nimzo-Indian Defense: Rubinstein Variation", "d4 Nf6 c4 e6 Nc3 Bb4 e3"},
    {"E60", "King's Indian Defense", "d4 Nf6 c4 g6"},
    {"E61", "King's Indian Defense: Normal Variation", "d4 Nf6 c4 g6 Nc3 Bg7"},
    {"E70", "King's Indian Defense: Main Line", "d4 Nf6 c4 g6 Nc3 Bg7 e4 d6"},
    {"E80", "King's Indian Defense: Sämisch Variation", "d4 Nf6 c4 g6 Nc3 Bg7 e4 d6 f3"},
    {"E76", "King's Indian Defense: Four Pawns Attack", "d4 Nf6 c4 g6 Nc3 Bg7 e4 d6 f4"},
    {"E90", "King's Indian Defense: Classical Variation", "d4 Nf6 c4 g6 Nc3 Bg7 e4 d6 Nf3 O-O Be2"},
    {"E97", "King's Indian Defense: Orthodox Variation", "d4 Nf6 c4 g6 Nc3 Bg7 e4 d6 Nf3 O-O Be2 e5 O-O Nc6"},
    {"D80", "Grünfeld Defense", "d4 Nf6 c4 g6 Nc3 d5"},
    {"D85", "Grünfeld Defense: Exchange Variation", "d4 Nf6 c4 g6 Nc3 d5 cxd5 Nxd5 e4 Nxc3 bxc3"},

    // ---- Flank openings
    {"A10", "English Opening", "c4"},
    {"A20", "English Opening: King's English Variation", "c4 e5"},
    {"A22", "English Opening: King's English, Two Knights", "c4 e5 Nc3 Nf6"},
    {"A30", "English Opening: Symmetrical Variation", "c4 c5"},
    {"A15", "English Opening: Anglo-Indian Defense", "c4 Nf6"},
    {"A13", "English Opening: Agincourt Defense", "c4 e6"},
    {"A04", "Zukertort Opening", "Nf3"},
    {"A06", "Zukertort Opening: Queen's Gambit Invitation", "Nf3 d5"},
    {"A05", "King's Indian Attack", "Nf3 Nf6 g3"},
    {"A07", "King's Indian Attack", "Nf3 d5 g3"},
    {"A09", "Réti Opening", "Nf3 d5 c4"},
    {"A02", "Bird Opening", "f4"},
    {"A02", "Bird Opening: From's Gambit", "f4 e5"},
    {"A03", "Bird Opening: Dutch Variation", "f4 d5"},
    {"A01", "Nimzo-Larsen Attack", "b3"},
    {"A00", "Polish Opening", "b4"},
    {"A00", "Hungarian Opening", "g3"},
    {"A00", "Van 't Kruijs Opening", "e3"},
    {"A00", "Mieses Opening", "d3"},
    {"A00", "Van Geet Opening", "Nc3"},
    {"A00", "Grob Opening", "g4"},
    {"A00", "Saragossa Opening", "c3"},
    {"A00", "Anderssen Opening", "a3"},
    {"A00", "Barnes Opening", "f3"},
    {"A00", "Amar Opening", "Nh3"},
};
// clang-format on

struct BookIndex {
    // position key -> moves leaving it (raw move -> number of lines)
    std::unordered_map<Key, std::map<uint16_t, int>> next;
    // position key -> index of the most specific opening ending exactly there
    std::unordered_map<Key, int> named;
};

const BookIndex& book_index() {
    static BookIndex idx;
    static std::once_flag once;
    std::call_once(once, []() {
        Position::init();
        for (size_t i = 0; i < Openings.size(); ++i) {
            Position pos;
            std::istringstream ss(Openings[i].moves);
            std::string san;
            bool ok = true;
            while (ss >> san) {
                Move m = pos.parse_san(san);
                if (!m) {
                    ok = false;  // reported by the test suite
                    break;
                }
                idx.next[pos.key()][m.raw()]++;
                pos.do_move(m);
            }
            if (!ok) continue;
            // Later (more specific) entries for the same position win
            idx.named[pos.key()] = int(i);
        }
    });
    return idx;
}

bool is_standard_start(const Position& start) {
    static const Key startKey = Position().key();
    return start.key() == startKey && start.game_ply() == 0;
}

}  // namespace

const std::vector<Opening>& opening_table() { return Openings; }

const Opening* identify_opening(const Position& start, const std::vector<Move>& moves) {
    if (!is_standard_start(start)) return nullptr;
    const BookIndex& idx = book_index();
    const Opening* found = nullptr;
    Position pos = start;
    for (Move m : moves) {
        pos.do_move(m);
        auto it = idx.named.find(pos.key());
        if (it != idx.named.end()) found = &Openings[size_t(it->second)];
    }
    return found;
}

bool is_book_position(const Position& start, const std::vector<Move>& moves) {
    if (!is_standard_start(start)) return false;
    const BookIndex& idx = book_index();
    Position pos = start;
    for (Move m : moves) {
        auto it = idx.next.find(pos.key());
        if (it == idx.next.end() || !it->second.count(m.raw())) return false;
        pos.do_move(m);
    }
    return true;
}

std::vector<BookMove> book_moves(const Position& current) {
    std::vector<BookMove> out;
    const BookIndex& idx = book_index();
    auto it = idx.next.find(current.key());
    if (it == idx.next.end()) return out;
    for (const auto& [raw, w] : it->second) {
        Move m(raw);
        if (current.parse_uci(m.uci()) == m) out.push_back({m, w});
    }
    return out;
}

}  // namespace chess
