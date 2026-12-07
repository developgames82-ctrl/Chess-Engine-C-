#pragma once

#include <QString>
#include <QThread>
#include <QVector>

#include "position.h"
#include "search.h"

// Runs chess::Search on a background thread so the GUI stays responsive.
// Every search carries a request id; results of stale requests should be ignored.
class EngineThread : public QThread {
    Q_OBJECT
public:
    explicit EngineThread(QObject* parent = nullptr);
    ~EngineThread() override;

    void startSearch(const chess::Position& pos, const chess::SearchLimits& limits, int requestId);
    void stopSearch();       // asks the running search to finish (it still reports a best move)
    void abortAndWait();     // stops and blocks until the thread is idle
    void newGame();          // clears hash tables and history
    void setHashSize(int mb);

signals:
    void searchInfo(int requestId, int depth, int scoreWhite, qulonglong nodes, qulonglong nps,
                    const QString& pvSan);
    void bestMoveFound(int requestId, quint16 move);

protected:
    void run() override;

private:
    chess::Search search;
    chess::Position pos;
    chess::SearchLimits limits;
    int requestId = 0;
};
