#include "enginethread.h"

using namespace chess;

EngineThread::EngineThread(QObject* parent) : QThread(parent) {}

EngineThread::~EngineThread() { abortAndWait(); }

void EngineThread::startSearch(const Position& p, const SearchLimits& l, int id) {
    abortAndWait();
    pos = p;
    limits = l;
    requestId = id;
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
    SearchResult r = search.go(root, limits, [this, id, &root](const SearchInfo& info) {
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
