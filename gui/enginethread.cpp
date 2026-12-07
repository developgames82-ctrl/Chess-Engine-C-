#include "enginethread.h"

using namespace chess;

EngineThread::EngineThread(QObject* parent) : QThread(parent), rng(std::random_device{}()) {}

EngineThread::~EngineThread() { abortAndWait(); }

void EngineThread::startSearch(const Position& p, const SearchLimits& l, int id) {
    abortAndWait();
    pos = p;
    limits = l;
    requestId = id;
    botMode = false;
    start();
}

void EngineThread::startBotMove(const Position& p, const BotProfile& b, bool book, const std::vector<Move>& g,
                                int maxMs, int id) {
    abortAndWait();
    pos = p;
    bot = b;
    useBook = book;
    game = g;
    maxThinkMs = maxMs;
    requestId = id;
    botMode = true;
    start();
}

void EngineThread::stopSearch() {
    if (isRunning()) search.stop();
}

void EngineThread::abortAndWait() {
    if (isRunning()) {
        search.stop();
        wait();
    }
}

void EngineThread::newGame() {
    abortAndWait();
    search.new_game();
}

void EngineThread::setHashSize(int mb) {
    abortAndWait();
    search.set_hash_size(size_t(mb));
}

void EngineThread::run() {
    const int id = requestId;
    const Position root = pos;
    if (botMode) {
        BotDecision d = choose_bot_move(bot, search, root, rng, useBook ? &game : nullptr, maxThinkMs);
        emit botMoveFound(id, d.move.raw(), int(d.source), d.bestScore, d.chosenScore);
        return;
    }
    SearchResult r = search.go(root, limits, [this, id, &root](const SearchInfo& info) {
        if (info.multipv != 1) return;
        // Convert the principal variation into SAN for display
        Position p = root;
        QString pv;
        int moveNo = p.fullmove_number();
        bool first = true;
        for (Move m : info.pv) {
            if (!p.is_pseudo_legal(m) || !p.is_legal(m)) break;
            if (p.side_to_move() == WHITE)
                pv += QString::number(p.fullmove_number()) + ". ";
            else if (first)
                pv += QString::number(moveNo) + "... ";
            pv += QString::fromStdString(p.san(m)) + " ";
            p.do_move(m);
            first = false;
        }
        int scoreWhite = root.side_to_move() == WHITE ? info.score : -info.score;
        emit searchInfo(id, info.depth, scoreWhite, qulonglong(info.nodes), qulonglong(info.nps), pv.trimmed());
    });
    emit bestMoveFound(id, r.bestMove.raw());
}

// ---------------------------------------------------------------- review

ReviewThread::ReviewThread(QObject* parent) : QThread(parent) {}

ReviewThread::~ReviewThread() {
    cancel();
    wait();
}

void ReviewThread::startReview(const Position& s, const std::vector<Move>& m, const ReviewOptions& opt) {
    cancel();
    wait();
    cancelFlag.store(false);
    startPos = s;
    moves = m;
    options = opt;
    review = GameReview();
    start();
}

void ReviewThread::cancel() {
    cancelFlag.store(true);
    search.stop();
}

void ReviewThread::run() {
    GameReview r = review_game(startPos, moves, search, options, [this](int done, int total) { emit progress(done, total); },
                               &cancelFlag);
    review = r;
    emit reviewDone(r.complete);
}
