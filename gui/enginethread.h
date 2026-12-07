#pragma once

#include <QString>
#include <QThread>
#include <QVector>
#include <atomic>
#include <random>
#include <vector>

#include "bot.h"
#include "position.h"
#include "review.h"
#include "search.h"

// Runs chess::Search on a background thread so the GUI stays responsive.
// Every search carries a request id; results of stale requests should be ignored.
class EngineThread : public QThread {
    Q_OBJECT
public:
    explicit EngineThread(QObject* parent = nullptr);
    ~EngineThread() override;

    void startSearch(const chess::Position& pos, const chess::SearchLimits& limits, int requestId);
    // Lets a bot choose a move (book, search and human-like mistakes).
    // `gameFromStart` enables the opening book; leave empty for non-standard starts.
    void startBotMove(const chess::Position& pos, const chess::BotProfile& bot, bool useBook,
                      const std::vector<chess::Move>& gameFromStart, int maxThinkMs, int requestId);
    void stopSearch();       // asks the running search to finish (it still reports a best move)
    void abortAndWait();     // stops and blocks until the thread is idle
    void newGame();          // clears hash tables and history
    void setHashSize(int mb);

signals:
    void searchInfo(int requestId, int depth, int scoreWhite, qulonglong nodes, qulonglong nps,
                    const QString& pvSan);
    void bestMoveFound(int requestId, quint16 move);
    // source: chess::BotMoveSource; scores from the bot's point of view
    void botMoveFound(int requestId, quint16 move, int source, int bestScore, int chosenScore);

protected:
    void run() override;

private:
    chess::Search search;
    chess::Position pos;
    chess::SearchLimits limits;
    int requestId = 0;

    bool botMode = false;
    chess::BotProfile bot;
    bool useBook = false;
    std::vector<chess::Move> game;
    int maxThinkMs = 0;
    std::mt19937 rng;
};

// Reviews a finished game in the background.
class ReviewThread : public QThread {
    Q_OBJECT
public:
    explicit ReviewThread(QObject* parent = nullptr);
    ~ReviewThread() override;

    void startReview(const chess::Position& start, const std::vector<chess::Move>& moves,
                     const chess::ReviewOptions& opt);
    void cancel();
    const chess::GameReview& result() const { return review; }

signals:
    void progress(int done, int total);
    void reviewDone(bool complete);

protected:
    void run() override;

private:
    chess::Search search;
    chess::Position startPos;
    std::vector<chess::Move> moves;
    chess::ReviewOptions options;
    chess::GameReview review;
    std::atomic<bool> cancelFlag{false};
};
