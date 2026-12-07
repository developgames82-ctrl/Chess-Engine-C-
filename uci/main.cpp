// UCI (Universal Chess Interface) front-end for the engine.
// Works with any UCI GUI (Arena, CuteChess, BanksiaGUI, ...).

#include <algorithm>
#include <chrono>
#include <iostream>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>

#include "bot.h"
#include "evaluate.h"
#include "movegen.h"
#include "perft.h"
#include "position.h"
#include "search.h"

using namespace chess;

namespace {

std::mutex outMutex;

void send(const std::string& s) {
    std::lock_guard<std::mutex> lock(outMutex);
    std::cout << s << std::endl;
}

const char* EngineName = "QtChess 1.0";

class UciEngine {
public:
    ~UciEngine() { stop_search(); }

    void loop(int argc, char** argv) {
        // Commands passed on the command line are executed and the program exits
        if (argc > 1) {
            std::string cmd;
            for (int i = 1; i < argc; ++i) cmd += std::string(argv[i]) + " ";
            execute(cmd);
            stop_search(/*wait=*/true);
            return;
        }
        std::string line;
        bool quit = false;
        while (!quit && std::getline(std::cin, line)) quit = !execute(line);
        // On "quit" abort the search; on end of input let it finish
        stop_search(/*wait=*/!quit);
    }

private:
    bool execute(const std::string& line) {
        std::istringstream is(line);
        std::string token;
        is >> token;

        if (token == "uci") {
            send(std::string("id name ") + EngineName);
            send("id author QtChess developers");
            send("option name Hash type spin default 64 min 1 max 4096");
            send("option name Clear Hash type button");
            send("option name MultiPV type spin default 1 min 1 max 64");
            send("option name UCI_LimitStrength type check default false");
            send("option name UCI_Elo type spin default 1500 min 250 max 3000");
            send("uciok");
        } else if (token == "isready") {
            send("readyok");
        } else if (token == "ucinewgame") {
            stop_search();
            search.new_game();
            pos.set_fen(START_FEN);
        } else if (token == "setoption") {
            setoption(is);
        } else if (token == "position") {
            stop_search();
            position(is);
        } else if (token == "go") {
            go(is);
        } else if (token == "stop") {
            stop_search();
        } else if (token == "ponderhit") {
            // Pondering is not supported; nothing to do
        } else if (token == "quit") {
            return false;
        } else if (token == "d") {
            send(pos.pretty());
        } else if (token == "eval") {
            send("Static eval (side to move): " + std::to_string(evaluate(pos)) + " cp");
        } else if (token == "perft") {
            int depth = 1;
            is >> depth;
            std::ostringstream os;
            auto t0 = std::chrono::steady_clock::now();
            uint64_t n = perft_divide(pos, depth, os);
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0)
                          .count();
            os << "Time: " << ms << " ms, " << (ms ? n * 1000 / uint64_t(ms) : n) << " nps";
            send(os.str());
        } else if (token == "bench") {
            bench(is);
        } else if (token == "moves") {
            MoveList list;
            generate_legal(pos, list);
            std::string s;
            for (const auto& em : list) s += pos.san(em.move) + " ";
            send(s);
        } else if (!token.empty()) {
            send("Unknown command: " + token);
        }
        return true;
    }

    void setoption(std::istringstream& is) {
        std::string token, name, value;
        is >> token;  // "name"
        while (is >> token && token != "value") name += (name.empty() ? "" : " ") + token;
        while (is >> token) value += (value.empty() ? "" : " ") + token;
        if (name == "Hash") {
            stop_search();
            try {
                search.set_hash_size(size_t(std::stoul(value)));
            } catch (...) {
            }
        } else if (name == "Clear Hash") {
            stop_search();
            search.new_game();
        } else if (name == "UCI_LimitStrength") {
            limitStrength = value == "true";
        } else if (name == "UCI_Elo") {
            try {
                elo = std::max(250, std::min(3000, std::stoi(value)));
            } catch (...) {
            }
        } else if (name == "MultiPV") {
            try {
                multiPV = std::max(1, std::min(64, std::stoi(value)));
            } catch (...) {
            }
        }
    }

    void position(std::istringstream& is) {
        std::string token, fen;
        is >> token;
        if (token == "startpos") {
            fen = START_FEN;
            is >> token;  // "moves" (if present)
        } else if (token == "fen") {
            while (is >> token && token != "moves") fen += token + " ";
        } else {
            return;
        }
        if (!pos.set_fen(fen)) {
            send("info string invalid FEN");
            return;
        }
        while (is >> token) {
            Move m = pos.parse_uci(token);
            if (!m) {
                send("info string illegal move " + token);
                break;
            }
            pos.do_move(m);
        }
    }

    void go(std::istringstream& is) {
        stop_search();
        SearchLimits limits;
        limits.multiPV = multiPV;
        std::string token;
        while (is >> token) {
            if (token == "wtime") is >> limits.time[WHITE];
            else if (token == "btime") is >> limits.time[BLACK];
            else if (token == "winc") is >> limits.inc[WHITE];
            else if (token == "binc") is >> limits.inc[BLACK];
            else if (token == "movestogo") is >> limits.movestogo;
            else if (token == "depth") is >> limits.depth;
            else if (token == "nodes") is >> limits.nodes;
            else if (token == "movetime") is >> limits.movetime;
            else if (token == "infinite") limits.infinite = true;
        }
        Position rootPos = pos;
        if (limitStrength) {
            // Human-like play at the requested rating (same model as the GUI bots)
            int maxMs = 0;
            Color us = rootPos.side_to_move();
            if (limits.movetime > 0) maxMs = int(limits.movetime);
            else if (limits.time[us] > 0)
                maxMs = int(std::max<int64_t>(10, limits.time[us] / 30 + limits.inc[us] * 3 / 4));
            worker = std::thread([this, rootPos, maxMs]() {
                BotProfile bot;
                bot.name = "UCI";
                bot.elo = elo;
                BotDecision d = choose_bot_move(bot, search, rootPos, rng, nullptr, maxMs);
                send("info string limited strength " + std::to_string(elo) + " score " +
                     score_to_uci(d.chosenScore) + " (best " + score_to_uci(d.bestScore) + ")");
                send("bestmove " + d.move.uci());
            });
            return;
        }
        worker = std::thread([this, rootPos, limits]() {
            SearchResult r = search.go(rootPos, limits, [](const SearchInfo& info) {
                std::ostringstream os;
                os << "info depth " << info.depth << " seldepth " << info.seldepth << " multipv " << info.multipv
                   << " score "
                   << score_to_uci(info.score) << " nodes " << info.nodes << " nps " << info.nps << " hashfull "
                   << info.hashfull << " time " << info.timeMs << " pv";
                for (Move m : info.pv) os << " " << m.uci();
                send(os.str());
            });
            std::string s = "bestmove " + r.bestMove.uci();
            if (r.ponderMove) s += " ponder " + r.ponderMove.uci();
            send(s);
        });
    }

    void stop_search(bool wait = false) {
        if (worker.joinable()) {
            if (!wait) search.stop();
            worker.join();
        }
    }

    void bench(std::istringstream& is) {
        int depth = 10;
        is >> depth;
        const char* fens[] = {
            "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
            "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
            "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
            "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
            "r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N1PN2/PP1B1PPP/R2QKB1R w KQ - 0 8",
            "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1",
        };
        uint64_t total = 0;
        auto t0 = std::chrono::steady_clock::now();
        for (const char* f : fens) {
            Position p(f);
            SearchLimits limits;
            limits.depth = depth;
            search.new_game();
            SearchResult r = search.go(p, limits);
            total += r.nodes;
            send(std::string(f) + " -> " + r.bestMove.uci() + " (" + score_to_uci(r.score) + ")");
        }
        auto ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        send("Nodes: " + std::to_string(total) + "  Time: " + std::to_string(ms) + " ms  NPS: " +
             std::to_string(ms ? total * 1000 / uint64_t(ms) : total));
    }

    Position pos;
    Search search;
    int multiPV = 1;
    bool limitStrength = false;
    int elo = 1500;
    std::mt19937 rng{std::random_device{}()};
    std::thread worker;
};

}  // namespace

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    Position::init();
    UciEngine engine;
    engine.loop(argc, argv);
    return 0;
}
