#pragma once

#include <QElapsedTimer>
#include <QMainWindow>
#include <random>
#include <string>
#include <vector>

#include "bot.h"
#include "position.h"
#include "review.h"

class BoardWidget;
class EngineThread;
class ReviewThread;
class PlayerPanel;
class EvalBar;
class EvalGraph;
class QLabel;
class QTableWidget;
class QPlainTextEdit;
class QPushButton;
class QAction;
class QTimer;
class QTabWidget;
class QProgressBar;
class QComboBox;
class QGroupBox;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    // Which sides are played by bots
    enum class Mode { HumanWhite = 0, HumanBlack = 1, HumanHuman = 2, BotBot = 3 };

    struct TimeControl {
        const char* name;
        int baseSec;  // 0 = no clock
        int incSec;
    };

    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // Used by the command line / tests: plays the given UCI moves from the start position
    bool playUciMoves(const QStringList& moves);
    void startReview();
    void showBotDialogAtStartup();
    BoardWidget* boardWidget() const { return board; }

protected:
    void closeEvent(QCloseEvent* e) override;

private slots:
    void onMoveRequested(quint16 move);
    void onBestMove(int requestId, quint16 move);
    void onBotMove(int requestId, quint16 move, int source, int bestScore, int chosenScore);
    void onSearchInfo(int requestId, int depth, int scoreWhite, qulonglong nodes, qulonglong nps,
                      const QString& pvSan);
    void onClockTick();
    void onMoveTableClicked(int row, int column);
    void onReviewProgress(int done, int total);
    void onReviewDone(bool complete);

    void playBotsDialog();
    void newGameDialog();
    void undoMove();
    void redoMove();
    void gotoStart();
    void gotoEnd();
    void flipBoard();
    void moveNow();
    void showHint();
    void resign();
    void offerDraw();
    void toggleAnalysis(bool on);
    void loadFen();
    void copyFen();
    void pasteFen();
    void openPgn();
    void savePgn();
    void copyPgn();
    void showAbout();
    void jumpKeyMove(int direction);

private:
    void buildUi();
    QWidget* buildReviewTab();
    void buildMenus();
    void loadSettings();
    void saveSettings();

    void startNewGame(const chess::Position& start, Mode mode, int timeControl);
    void startBotGame(const std::string& botId, int colorChoice, int timeControl, bool assisted);
    void makeMove(chess::Move m);
    void gotoPly(int ply);
    void positionChanged(bool allowEngine);
    void rebuildCurrent();
    void updateMoveTable();
    void updateStatus();
    void updatePlayers();
    void updateClocks();
    void updateInteractivity();
    void updateEvalBarVisibility();
    void updateReviewView();
    void updateOpening();
    void checkGameOver();
    void announceGameOver();
    void endGameManually(const QString& result, const QString& text);
    void applyRating();  // updates the player's rating once a rated bot game has ended
    void resetRating();

    bool isBotSide(chess::Color c) const;
    bool isEngineTurn() const;
    bool atLiveEnd() const { return ply == int(line.size()); }
    bool vsBot() const { return mode == Mode::HumanWhite || mode == Mode::HumanBlack; }
    chess::Color humanColor() const { return mode == Mode::HumanBlack ? chess::BLACK : chess::WHITE; }
    const chess::BotProfile& botFor(chess::Color c) const;
    bool helpAllowed() const;  // hints / takebacks / eval bar
    void requestEngineMove();
    void cancelEngine();
    void startAnalysis();
    void botSay(chess::ChatEvent e, double probability = 1.0);
    QString playerName(chess::Color c) const;
    QString pgnText() const;
    bool reviewMatchesGame() const;

    // Widgets
    BoardWidget* board = nullptr;
    EvalBar* evalBar = nullptr;
    EngineThread* engine = nullptr;
    ReviewThread* reviewer = nullptr;
    PlayerPanel* topPanel = nullptr;
    PlayerPanel* bottomPanel = nullptr;
    QLabel* statusLabel = nullptr;
    QLabel* openingLabel = nullptr;
    QLabel* engineLabel = nullptr;
    QLabel* evalLabel = nullptr;
    QPlainTextEdit* pvText = nullptr;
    QGroupBox* engineBox = nullptr;
    QTableWidget* moveTable = nullptr;
    QTabWidget* tabs = nullptr;
    QPushButton* hintButton = nullptr;
    QPushButton* resignButton = nullptr;
    QPushButton* drawButton = nullptr;
    QAction* analyzeAction = nullptr;
    QAction* showLegalAction = nullptr;
    QAction* showCoordsAction = nullptr;
    QAction* evalBarAction = nullptr;
    QAction* chatAction = nullptr;
    QTimer* clockTimer = nullptr;

    // Review tab
    QWidget* reviewTab = nullptr;
    QLabel* reviewAvatar[2] = {nullptr, nullptr};
    QLabel* reviewName[2] = {nullptr, nullptr};
    QLabel* reviewAccuracy[2] = {nullptr, nullptr};
    QLabel* reviewRating[2] = {nullptr, nullptr};
    EvalGraph* evalGraph = nullptr;
    QTableWidget* reviewTable = nullptr;
    QLabel* reviewComment = nullptr;
    QLabel* reviewOpening = nullptr;
    QPushButton* reviewButton = nullptr;
    QComboBox* reviewDepthBox = nullptr;
    QProgressBar* reviewProgress = nullptr;

    // Game state
    chess::Position startPos;
    std::vector<chess::Move> line;  // all moves of the game (may extend beyond `ply` after undo)
    int ply = 0;                    // number of moves from `line` currently on the board
    chess::Position current;

    Mode mode = Mode::HumanWhite;
    std::string botId[2] = {"lena", "lena"};  // bot playing each colour (when that side is a bot)
    int colorChoice = 0;                      // last choice in the bot dialog (white / random / black)
    int timeControl = 0;
    bool assisted = true;

    bool gameOver = false;
    QString resultTag = "*";
    QString gameOverText;
    bool gameOverAnnounced = false;
    QString manualResult;  // resignation / agreed draw
    QString manualText;
    int manualPly = -1;

    // Clocks (milliseconds)
    qint64 clockMs[2] = {0, 0};
    bool clockEnabled = false;
    bool clockRunning = false;
    QElapsedTimer turnTimer;
    bool flagged = false;

    // Engine requests
    int nextRequestId = 1;
    int moveRequest = 0;
    int hintRequest = 0;
    int analysisRequest = 0;
    bool analyzing = false;
    QElapsedTimer thinkTimer;
    std::mt19937 rng;

    // Bot conversation state
    bool haveBotEval = false;
    int lastBotEval = 0;  // bot's view of the position after its last move
    bool saidWinning = false;
    bool saidLosing = false;

    // Player rating against bots (only non-assisted games are rated)
    int playerRating = 800;
    int ratedGames = 0;
    bool ratingDone = false;     // this game has already been rated (or can't be)
    int lastRatingChange = 0;
    bool lastGameRated = false;

    // Review
    chess::GameReview review;
    chess::Position reviewStart;
    std::vector<chess::Move> reviewLine;
    bool reviewValid = false;
};
