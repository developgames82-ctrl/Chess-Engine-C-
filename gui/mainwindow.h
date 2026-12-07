#pragma once

#include <QElapsedTimer>
#include <QMainWindow>
#include <vector>

#include "position.h"

class BoardWidget;
class EngineThread;
class QLabel;
class QTableWidget;
class QPlainTextEdit;
class QPushButton;
class QAction;
class QTimer;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    enum class Mode { HumanWhite = 0, HumanBlack = 1, HumanHuman = 2, EngineEngine = 3 };

    struct Level {
        const char* name;
        int depth;       // 0 = unlimited
        int movetimeMs;  // 0 = not time limited
        int blunderPct;  // chance of playing a random move (weak levels)
    };
    struct TimeControl {
        const char* name;
        int baseSec;  // 0 = no clock
        int incSec;
    };

    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // Used by the command line / tests: plays the given UCI moves from the start position
    bool playUciMoves(const QStringList& moves);
    BoardWidget* boardWidget() const { return board; }

protected:
    void closeEvent(QCloseEvent* e) override;

private slots:
    void onMoveRequested(quint16 move);
    void onBestMove(int requestId, quint16 move);
    void onSearchInfo(int requestId, int depth, int scoreWhite, qulonglong nodes, qulonglong nps,
                      const QString& pvSan);
    void onClockTick();
    void onMoveTableClicked(int row, int column);

    void newGameDialog();
    void undoMove();
    void redoMove();
    void gotoStart();
    void gotoEnd();
    void flipBoard();
    void moveNow();
    void showHint();
    void toggleAnalysis(bool on);
    void loadFen();
    void copyFen();
    void pasteFen();
    void openPgn();
    void savePgn();
    void copyPgn();
    void showAbout();

private:
    void buildUi();
    void buildMenus();
    void loadSettings();
    void saveSettings();

    void startNewGame(const chess::Position& start, Mode mode, int level, int timeControl);
    void makeMove(chess::Move m);
    void gotoPly(int ply);
    void positionChanged(bool allowEngine);
    void rebuildCurrent();
    void updateMoveTable();
    void updateStatus();
    void updateClocks();
    void updateInteractivity();
    void checkGameOver();

    bool isEngineTurn() const;
    bool atLiveEnd() const { return ply == int(line.size()); }
    void requestEngineMove();
    void cancelEngine();
    void startAnalysis();
    QString playerName(chess::Color c) const;
    QString pgnText() const;

    // Widgets
    BoardWidget* board = nullptr;
    EngineThread* engine = nullptr;
    QLabel* statusLabel = nullptr;
    QLabel* clockLabel[2] = {nullptr, nullptr};
    QLabel* nameLabel[2] = {nullptr, nullptr};
    QLabel* engineLabel = nullptr;
    QLabel* evalLabel = nullptr;
    QPlainTextEdit* pvText = nullptr;
    QTableWidget* moveTable = nullptr;
    QAction* analyzeAction = nullptr;
    QAction* showLegalAction = nullptr;
    QAction* showCoordsAction = nullptr;
    QTimer* clockTimer = nullptr;

    // Game state
    chess::Position startPos;
    std::vector<chess::Move> line;  // all moves of the game (may extend beyond `ply` after undo)
    int ply = 0;                    // number of moves from `line` currently on the board
    chess::Position current;

    Mode mode = Mode::HumanWhite;
    int level = 4;
    int timeControl = 0;

    bool gameOver = false;
    QString resultTag = "*";
    QString gameOverText;
    bool gameOverAnnounced = false;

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
};
