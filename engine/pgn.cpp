#include "pgn.h"

#include <cctype>
#include <cstring>
#include <sstream>

namespace chess {

std::string PgnGame::tag(const std::string& name) const {
    for (const auto& t : tags)
        if (t.first == name) return t.second;
    return {};
}

void PgnGame::set_tag(const std::string& name, const std::string& value) {
    for (auto& t : tags)
        if (t.first == name) {
            t.second = value;
            return;
        }
    tags.emplace_back(name, value);
}

std::string result_string(GameResult r) {
    switch (r) {
        case GameResult::WhiteWins: return "1-0";
        case GameResult::BlackWins: return "0-1";
        case GameResult::Draw: return "1/2-1/2";
        default: return "*";
    }
}

std::string write_pgn(const PgnGame& game) {
    PgnGame g = game;
    // The seven tag roster first, in the standard order
    const char* roster[] = {"Event", "Site", "Date", "Round", "White", "Black", "Result"};
    const char* defaults[] = {"?", "?", "????.??.??", "?", "?", "?", "*"};
    std::ostringstream os;
    for (int i = 0; i < 7; ++i) {
        std::string v = std::string(roster[i]) == "Result" ? g.result : g.tag(roster[i]);
        if (v.empty()) v = defaults[i];
        os << "[" << roster[i] << " \"" << v << "\"]\n";
    }
    if (g.startFen != START_FEN) {
        g.set_tag("SetUp", "1");
        g.set_tag("FEN", g.startFen);
    }
    for (const auto& t : g.tags) {
        bool inRoster = false;
        for (auto r : roster)
            if (t.first == r) inRoster = true;
        if (!inRoster) os << "[" << t.first << " \"" << t.second << "\"]\n";
    }
    os << "\n";

    Position pos(g.startFen);
    std::string line;
    auto emit = [&](const std::string& tok) {
        if (line.size() + tok.size() + 1 > 79) {
            os << line << "\n";
            line.clear();
        }
        if (!line.empty()) line += ' ';
        line += tok;
    };
    bool first = true;
    for (Move m : g.moves) {
        if (pos.side_to_move() == WHITE)
            emit(std::to_string(pos.fullmove_number()) + ".");
        else if (first)
            emit(std::to_string(pos.fullmove_number()) + "...");
        emit(pos.san(m));
        pos.do_move(m);
        first = false;
    }
    emit(g.result);
    os << line << "\n";
    return os.str();
}

bool read_pgn(const std::string& text, PgnGame& game, std::string* error) {
    game = PgnGame{};
    game.tags.clear();
    size_t i = 0, n = text.size();
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };

    // Tag pairs
    while (i < n) {
        while (i < n && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
        if (i < n && text[i] == '[') {
            size_t end = text.find(']', i);
            if (end == std::string::npos) return fail("Unterminated tag");
            std::string inner = text.substr(i + 1, end - i - 1);
            size_t q1 = inner.find('"'), q2 = inner.rfind('"');
            if (q1 != std::string::npos && q2 > q1) {
                std::string name = inner.substr(0, q1);
                while (!name.empty() && std::isspace(static_cast<unsigned char>(name.back()))) name.pop_back();
                game.tags.emplace_back(name, inner.substr(q1 + 1, q2 - q1 - 1));
            }
            i = end + 1;
        } else {
            break;
        }
    }

    std::string fen = game.tag("FEN");
    if (!fen.empty()) game.startFen = fen;
    Position pos;
    if (!pos.set_fen(game.startFen)) return fail("Invalid FEN tag: " + fen);

    std::string resultTag = game.tag("Result");
    if (!resultTag.empty()) game.result = resultTag;

    // Movetext
    int variationDepth = 0;
    while (i < n) {
        char c = text[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
            continue;
        }
        if (c == '{') {
            size_t end = text.find('}', i);
            i = end == std::string::npos ? n : end + 1;
            continue;
        }
        if (c == ';') {
            size_t end = text.find('\n', i);
            i = end == std::string::npos ? n : end + 1;
            continue;
        }
        if (c == '(') {
            ++variationDepth;
            ++i;
            continue;
        }
        if (c == ')') {
            if (variationDepth > 0) --variationDepth;
            ++i;
            continue;
        }
        if (c == '[' && variationDepth == 0) break;  // next game begins
        size_t start = i;
        while (i < n && !std::isspace(static_cast<unsigned char>(text[i])) && !std::strchr("{}();", text[i])) ++i;
        std::string tok = text.substr(start, i - start);
        if (variationDepth > 0 || tok.empty()) continue;
        if (tok[0] == '$') continue;
        if (tok == "1-0" || tok == "0-1" || tok == "1/2-1/2" || tok == "*") {
            game.result = tok;
            break;
        }
        // Strip move numbers like "12." or "12..." (possibly glued to the move: "12.e4")
        size_t k = 0;
        while (k < tok.size() && std::isdigit(static_cast<unsigned char>(tok[k]))) ++k;
        if (k > 0 && k < tok.size() && tok[k] == '.') {
            while (k < tok.size() && tok[k] == '.') ++k;
            tok = tok.substr(k);
        } else if (k == tok.size()) {
            continue;  // bare number
        }
        if (tok.empty()) continue;
        Move m = pos.parse_san(tok);
        if (!m) return fail("Illegal or ambiguous move '" + tok + "' at move " + std::to_string(pos.fullmove_number()));
        game.moves.push_back(m);
        pos.do_move(m);
    }
    return true;
}

}  // namespace chess
