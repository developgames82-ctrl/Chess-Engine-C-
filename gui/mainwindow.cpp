#include "mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

#include "boardwidget.h"
#include "enginethread.h"
#include "movegen.h"
#include "pgn.h"
#include "search.h"

using namespace chess;

namespace {

const MainWindow::Level Levels[] = {
    {"1 - Beginner", 1, 0, 35},       {"2 - Novice", 2, 0, 15},          {"3 - Casual", 3, 0, 5},
    {"4 - Club player", 5, 0, 0},     {"5 - Intermediate", 0, 300, 0},  {"6 - Advanced", 0, 1000, 0},
    {"7 - Expert", 0, 3000, 0},       {"8 - Master", 0, 10000, 0},
};
constexpr int LevelCount = int(sizeof(Levels) / sizeof(Levels[0]));

const MainWindow::TimeControl TimeControls[] = {
    {"No clock", 0, 0},     {"1 min", 60, 0},        {"3 min + 2 s", 180, 2},  {"5 min", 300, 0},
    {"10 min + 5 s", 600, 5}, {"15 min + 10 s", 900, 10}, {"30 min", 1800, 0},
};
constexpr int TimeControlCount = int(sizeof(TimeControls) / sizeof(TimeControls[0]));

const char* ModeNames[] = {"Play as White vs engine", "Play as Black vs engine", "Human vs Human",
                           "Engine vs Engine"};

QString formatClock(qint64 ms) {
    if (ms < 0) ms = 0;
    qint64 totalSec = ms / 1000;
    qint64 m = totalSec / 60, s = totalSec % 60;
    if (ms < 10000)  // show tenths in the last 10 seconds
        return QString("%1:%2.%3").arg(m).arg(s, 2, 10, QChar('0')).arg((ms % 1000) / 100);
    return QString("%1:%2").arg(m).arg(s, 2, 10, QChar('0'));
}

QString formatCount(qulonglong n) {
    if (n >= 1000000) return QString::number(n / 1e6, 'f', 1) + "M";
    if (n >= 1000) return QString::number(n / 1e3, 'f', 1) + "k";
    return QString::number(n);
}

// Can this side still deliver mate in principle? (used when the opponent's flag falls)
bool hasMatingMaterial(const Position& pos, Color c) {
    if (pos.pieces(c, PAWN) || pos.pieces(c, ROOK) || pos.pieces(c, QUEEN)) return true;
    int minors = pos.count(c, KNIGHT) + pos.count(c, BISHOP);
    return minors >= 2;
}

}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    Position::init();
    engine = new EngineThread(this);
    connect(engine, &EngineThread::bestMoveFound, this, &MainWindow::onBestMove, Qt::QueuedConnection);
    connect(engine, &EngineThread::searchInfo, this, &MainWindow::onSearchInfo, Qt::QueuedConnection);

    buildUi();
    buildMenus();
    loadSettings();

    clockTimer = new QTimer(this);
    clockTimer->setInterval(100);
    connect(clockTimer, &QTimer::timeout, this, &MainWindow::onClockTick);
    clockTimer->start();

    startNewGame(Position(), mode, level, timeControl);
}

MainWindow::~MainWindow() { engine->abortAndWait(); }

void MainWindow::closeEvent(QCloseEvent* e) {
    saveSettings();
    engine->abortAndWait();
    e->accept();
}

// ---------------------------------------------------------------- UI construction

void MainWindow::buildUi() {
    setWindowTitle(tr("Qt Chess"));
    auto* central = new QWidget(this);
    auto* mainLayout = new QHBoxLayout(central);
    mainLayout->setContentsMargins(6, 6, 6, 6);

    board = new BoardWidget(central);
    connect(board, &BoardWidget::moveRequested, this, &MainWindow::onMoveRequested);
    mainLayout->addWidget(board, 3);

    auto* side = new QWidget(central);
    side->setMinimumWidth(300);
    side->setMaximumWidth(420);
    auto* sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);

    auto makeClockRow = [&](Color c) {
        auto* row = new QWidget(side);
        auto* l = new QHBoxLayout(row);
        l->setContentsMargins(0, 0, 0, 0);
        nameLabel[c] = new QLabel(row);
        QFont nf = nameLabel[c]->font();
        nf.setBold(true);
        nf.setPointSizeF(nf.pointSizeF() * 1.15);
        nameLabel[c]->setFont(nf);
        clockLabel[c] = new QLabel("--:--", row);
        QFont cf("Monospace");
        cf.setStyleHint(QFont::TypeWriter);
        cf.setPointSizeF(nf.pointSizeF() * 1.5);
        cf.setBold(true);
        clockLabel[c]->setFont(cf);
        clockLabel[c]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        clockLabel[c]->setMinimumWidth(110);
        clockLabel[c]->setStyleSheet("QLabel { background: #2b2b2b; color: #e0e0e0; padding: 3px 8px; border-radius: 4px; }");
        l->addWidget(nameLabel[c], 1);
        l->addWidget(clockLabel[c]);
        return row;
    };
    QWidget* blackRow = makeClockRow(BLACK);
    QWidget* whiteRow = makeClockRow(WHITE);

    statusLabel = new QLabel(side);
    statusLabel->setWordWrap(true);
    statusLabel->setAlignment(Qt::AlignCenter);
    statusLabel->setMinimumHeight(36);
    QFont sf = statusLabel->font();
    sf.setBold(true);
    statusLabel->setFont(sf);

    moveTable = new QTableWidget(0, 2, side);
    moveTable->setHorizontalHeaderLabels({tr("White"), tr("Black")});
    moveTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    moveTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    moveTable->setSelectionMode(QAbstractItemView::SingleSelection);
    moveTable->setSelectionBehavior(QAbstractItemView::SelectItems);
    moveTable->verticalHeader()->setDefaultSectionSize(22);
    connect(moveTable, &QTableWidget::cellClicked, this, &MainWindow::onMoveTableClicked);

    auto* navRow = new QWidget(side);
    auto* navLayout = new QHBoxLayout(navRow);
    navLayout->setContentsMargins(0, 0, 0, 0);
    auto addNav = [&](const QString& text, const QString& tip, void (MainWindow::*slot)()) {
        auto* b = new QPushButton(text, navRow);
        b->setToolTip(tip);
        connect(b, &QPushButton::clicked, this, slot);
        navLayout->addWidget(b);
    };
    addNav("|<", tr("Go to start"), &MainWindow::gotoStart);
    addNav("<", tr("Take back"), &MainWindow::undoMove);
    addNav(">", tr("Forward"), &MainWindow::redoMove);
    addNav(">|", tr("Go to end"), &MainWindow::gotoEnd);

    auto* engineBox = new QGroupBox(tr("Engine"), side);
    auto* engineLayout = new QVBoxLayout(engineBox);
    evalLabel = new QLabel("0.00", engineBox);
    QFont ef = evalLabel->font();
    ef.setPointSizeF(ef.pointSizeF() * 1.6);
    ef.setBold(true);
    evalLabel->setFont(ef);
    engineLabel = new QLabel(tr("Idle"), engineBox);
    pvText = new QPlainTextEdit(engineBox);
    pvText->setReadOnly(true);
    pvText->setMaximumHeight(70);
    engineLayout->addWidget(evalLabel);
    engineLayout->addWidget(engineLabel);
    engineLayout->addWidget(pvText);

    auto* btnRow = new QWidget(side);
    auto* btnLayout = new QHBoxLayout(btnRow);
    btnLayout->setContentsMargins(0, 0, 0, 0);
    auto* newBtn = new QPushButton(tr("New Game"), btnRow);
    auto* hintBtn = new QPushButton(tr("Hint"), btnRow);
    auto* nowBtn = new QPushButton(tr("Move Now"), btnRow);
    auto* flipBtn = new QPushButton(tr("Flip"), btnRow);
    connect(newBtn, &QPushButton::clicked, this, &MainWindow::newGameDialog);
    connect(hintBtn, &QPushButton::clicked, this, &MainWindow::showHint);
    connect(nowBtn, &QPushButton::clicked, this, &MainWindow::moveNow);
    connect(flipBtn, &QPushButton::clicked, this, &MainWindow::flipBoard);
    btnLayout->addWidget(newBtn);
    btnLayout->addWidget(hintBtn);
    btnLayout->addWidget(nowBtn);
    btnLayout->addWidget(flipBtn);

    sideLayout->addWidget(blackRow);
    sideLayout->addWidget(statusLabel);
    sideLayout->addWidget(moveTable, 1);
    sideLayout->addWidget(navRow);
    sideLayout->addWidget(engineBox);
    sideLayout->addWidget(btnRow);
    sideLayout->addWidget(whiteRow);
    side->setProperty("blackRow", QVariant::fromValue<QObject*>(blackRow));
    side->setProperty("whiteRow", QVariant::fromValue<QObject*>(whiteRow));
    side->setObjectName("sidePanel");

    mainLayout->addWidget(side, 1);
    setCentralWidget(central);
    statusBar()->showMessage(tr("Welcome to Qt Chess"));
    resize(1080, 760);
}

void MainWindow::buildMenus() {
    QMenu* game = menuBar()->addMenu(tr("&Game"));
    game->addAction(tr("&New Game..."), QKeySequence::New, this, &MainWindow::newGameDialog);
    game->addSeparator();
    game->addAction(tr("&Open PGN..."), QKeySequence::Open, this, &MainWindow::openPgn);
    game->addAction(tr("&Save PGN..."), QKeySequence::Save, this, &MainWindow::savePgn);
    game->addAction(tr("Copy PGN"), this, &MainWindow::copyPgn);
    game->addSeparator();
    game->addAction(tr("Load &FEN..."), this, &MainWindow::loadFen);
    game->addAction(tr("&Copy FEN"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C), this, &MainWindow::copyFen);
    game->addAction(tr("&Paste FEN"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V), this, &MainWindow::pasteFen);
    game->addSeparator();
    game->addAction(tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    QMenu* moves = menuBar()->addMenu(tr("&Moves"));
    moves->addAction(tr("&Take Back"), QKeySequence::Undo, this, &MainWindow::undoMove);
    moves->addAction(tr("&Forward"), QKeySequence::Redo, this, &MainWindow::redoMove);
    moves->addAction(tr("Go to &Start"), QKeySequence(Qt::Key_Home), this, &MainWindow::gotoStart);
    moves->addAction(tr("Go to &End"), QKeySequence(Qt::Key_End), this, &MainWindow::gotoEnd);
    moves->addSeparator();
    moves->addAction(tr("Engine &Move Now"), QKeySequence(Qt::CTRL | Qt::Key_M), this, &MainWindow::moveNow);
    moves->addAction(tr("&Hint"), QKeySequence(Qt::CTRL | Qt::Key_H), this, &MainWindow::showHint);
    analyzeAction = moves->addAction(tr("&Analyze Position"));
    analyzeAction->setCheckable(true);
    analyzeAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_A));
    connect(analyzeAction, &QAction::toggled, this, &MainWindow::toggleAnalysis);

    QMenu* view = menuBar()->addMenu(tr("&View"));
    view->addAction(tr("&Flip Board"), QKeySequence(Qt::CTRL | Qt::Key_F), this, &MainWindow::flipBoard);
    showLegalAction = view->addAction(tr("Show &Legal Moves"));
    showLegalAction->setCheckable(true);
    showLegalAction->setChecked(true);
    connect(showLegalAction, &QAction::toggled, board, &BoardWidget::setShowLegalMoves);
    showCoordsAction = view->addAction(tr("Show &Coordinates"));
    showCoordsAction->setCheckable(true);
    showCoordsAction->setChecked(true);
    connect(showCoordsAction, &QAction::toggled, board, &BoardWidget::setShowCoordinates);

    QMenu* help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("&About"), this, &MainWindow::showAbout);
    help->addAction(tr("About &Qt"), qApp, &QApplication::aboutQt);
}

void MainWindow::loadSettings() {
    QSettings s("QtChess", "QtChess");
    mode = Mode(qBound(0, s.value("mode", 0).toInt(), 3));
    level = qBound(0, s.value("level", 3).toInt(), LevelCount - 1);
    timeControl = qBound(0, s.value("timeControl", 0).toInt(), TimeControlCount - 1);
    showLegalAction->setChecked(s.value("showLegal", true).toBool());
    showCoordsAction->setChecked(s.value("showCoords", true).toBool());
    QByteArray geom = s.value("geometry").toByteArray();
    if (!geom.isEmpty()) restoreGeometry(geom);
}

void MainWindow::saveSettings() {
    QSettings s("QtChess", "QtChess");
    s.setValue("mode", int(mode));
    s.setValue("level", level);
    s.setValue("timeControl", timeControl);
    s.setValue("showLegal", showLegalAction->isChecked());
    s.setValue("showCoords", showCoordsAction->isChecked());
    s.setValue("geometry", saveGeometry());
}

// ---------------------------------------------------------------- game flow

void MainWindow::startNewGame(const Position& start, Mode m, int lvl, int tc) {
    cancelEngine();
    if (analyzing) {
        analyzing = false;
        analyzeAction->blockSignals(true);
        analyzeAction->setChecked(false);
        analyzeAction->blockSignals(false);
    }
    engine->newGame();
    startPos = start;
    line.clear();
    ply = 0;
    mode = m;
    level = lvl;
    timeControl = tc;
    gameOver = false;
    gameOverAnnounced = false;
    resultTag = "*";
    gameOverText.clear();
    flagged = false;

    clockEnabled = TimeControls[tc].baseSec > 0;
    clockRunning = false;
    clockMs[WHITE] = clockMs[BLACK] = qint64(TimeControls[tc].baseSec) * 1000;

    board->setFlipped(mode == Mode::HumanBlack);
    evalLabel->setText("0.00");
    engineLabel->setText(tr("Idle"));
    pvText->clear();
    rebuildCurrent();
    updateMoveTable();
    positionChanged(true);
    statusBar()->showMessage(tr("New game: %1, level %2, %3")
                                 .arg(tr(ModeNames[int(mode)]), tr(Levels[level].name), tr(TimeControls[tc].name)),
                             5000);
}

void MainWindow::rebuildCurrent() {
    current = startPos;
    for (int i = 0; i < ply; ++i) current.do_move(line[i]);
}

bool MainWindow::isEngineTurn() const {
    switch (mode) {
        case Mode::HumanWhite: return current.side_to_move() == BLACK;
        case Mode::HumanBlack: return current.side_to_move() == WHITE;
        case Mode::HumanHuman: return false;
        case Mode::EngineEngine: return true;
    }
    return false;
}

QString MainWindow::playerName(Color c) const {
    bool engineSide = mode == Mode::EngineEngine || (mode == Mode::HumanWhite && c == BLACK) ||
                      (mode == Mode::HumanBlack && c == WHITE);
    if (engineSide) return tr("Engine (level %1)").arg(level + 1);
    return mode == Mode::HumanHuman ? (c == WHITE ? tr("White") : tr("Black")) : tr("You");
}

void MainWindow::makeMove(Move m) {
    // Playing a move while browsing earlier positions discards the later moves
    if (ply < int(line.size())) line.resize(size_t(ply));

    Color mover = current.side_to_move();
    if (clockEnabled && !flagged) {
        if (clockRunning) clockMs[mover] -= turnTimer.elapsed();
        clockMs[mover] += qint64(TimeControls[timeControl].incSec) * 1000;
        clockRunning = true;  // clocks start after White's first move
        turnTimer.restart();
    }

    line.push_back(m);
    ++ply;
    current.do_move(m);
    board->setHintMove(Move::none());
    updateMoveTable();
    positionChanged(true);
}

void MainWindow::gotoPly(int target) {
    target = qBound(0, target, int(line.size()));
    if (target == ply) return;
    cancelEngine();
    if (clockEnabled && target < int(line.size())) {
        // Taking moves back invalidates the clocks
        clockEnabled = false;
        clockRunning = false;
        statusBar()->showMessage(tr("Clocks stopped because moves were taken back"), 5000);
    }
    ply = target;
    rebuildCurrent();
    updateMoveTable();
    positionChanged(false);
}

void MainWindow::positionChanged(bool allowEngine) {
    Move last = ply > 0 ? line[size_t(ply - 1)] : Move::none();
    board->setPosition(current, last);
    checkGameOver();
    updateStatus();
    updateClocks();
    updateInteractivity();

    if (gameOver) {
        if (clockRunning) {
            clockMs[current.side_to_move()] -= turnTimer.elapsed();
            clockRunning = false;
        }
        if (!gameOverAnnounced && atLiveEnd()) {
            gameOverAnnounced = true;
            QTimer::singleShot(50, this, [this]() {
                QMessageBox::information(this, tr("Game over"), gameOverText);
            });
        }
        if (analyzing) startAnalysis();
        return;
    }
    if (analyzing) {
        startAnalysis();
        return;
    }
    if (allowEngine && isEngineTurn()) {
        // Small delay so the GUI can repaint (and engine-vs-engine games are watchable)
        int delay = mode == Mode::EngineEngine ? 250 : 30;
        int expectedPly = ply;
        QTimer::singleShot(delay, this, [this, expectedPly]() {
            if (ply == expectedPly && !gameOver && isEngineTurn() && !analyzing && !moveRequest)
                requestEngineMove();
        });
    }
}

void MainWindow::checkGameOver() {
    gameOver = false;
    gameOverText.clear();
    if (flagged && atLiveEnd()) {
        gameOver = true;
        Color loser = current.side_to_move();
        if (!hasMatingMaterial(current, ~loser)) {
            resultTag = "1/2-1/2";
            gameOverText = tr("%1 ran out of time, but the opponent cannot mate: draw.")
                               .arg(loser == WHITE ? tr("White") : tr("Black"));
        } else {
            resultTag = loser == WHITE ? "0-1" : "1-0";
            gameOverText = tr("%1 lost on time.").arg(loser == WHITE ? tr("White") : tr("Black"));
        }
        return;
    }
    GameStatus st = current.status();
    switch (st) {
        case GameStatus::Ongoing: resultTag = "*"; return;
        case GameStatus::Checkmate:
            gameOverText = current.side_to_move() == WHITE ? tr("Checkmate! Black wins.") : tr("Checkmate! White wins.");
            resultTag = current.side_to_move() == WHITE ? "0-1" : "1-0";
            break;
        case GameStatus::Stalemate: gameOverText = tr("Stalemate: draw."); break;
        case GameStatus::FiftyMoveRule: gameOverText = tr("Draw by the fifty-move rule."); break;
        case GameStatus::ThreefoldRepetition: gameOverText = tr("Draw by threefold repetition."); break;
        case GameStatus::InsufficientMaterial: gameOverText = tr("Draw: insufficient material."); break;
    }
    if (st != GameStatus::Checkmate) resultTag = "1/2-1/2";
    gameOver = true;
}

void MainWindow::updateStatus() {
    QString text;
    if (gameOver) {
        text = gameOverText;
        statusLabel->setStyleSheet("QLabel { color: white; background: #8b1a1a; border-radius: 4px; padding: 4px; }");
    } else {
        QString side = current.side_to_move() == WHITE ? tr("White") : tr("Black");
        text = tr("%1 to move").arg(side);
        if (current.in_check()) text += tr(" — check!");
        if (moveRequest) text += tr(" (engine thinking...)");
        if (!atLiveEnd()) text += tr("  [viewing move %1 of %2]").arg(ply).arg(line.size());
        statusLabel->setStyleSheet(current.in_check()
                                       ? "QLabel { color: white; background: #b35900; border-radius: 4px; padding: 4px; }"
                                       : "QLabel { background: palette(midlight); border-radius: 4px; padding: 4px; }");
    }
    statusLabel->setText(text);
    nameLabel[WHITE]->setText(QString::fromUtf8("○ ") + playerName(WHITE));
    nameLabel[BLACK]->setText(QString::fromUtf8("● ") + playerName(BLACK));

    // Keep the clock of the side at the bottom of the board at the bottom of the panel
    if (auto* side = centralWidget()->findChild<QWidget*>("sidePanel")) {
        auto* layout = qobject_cast<QVBoxLayout*>(side->layout());
        QWidget* top = qobject_cast<QWidget*>(side->property(board->isFlipped() ? "whiteRow" : "blackRow").value<QObject*>());
        QWidget* bottom = qobject_cast<QWidget*>(side->property(board->isFlipped() ? "blackRow" : "whiteRow").value<QObject*>());
        if (layout && top && bottom && layout->indexOf(top) != 0) {
            layout->removeWidget(top);
            layout->removeWidget(bottom);
            layout->insertWidget(0, top);
            layout->addWidget(bottom);
        }
    }
    setWindowTitle(tr("Qt Chess — %1 vs %2").arg(playerName(WHITE), playerName(BLACK)));
}

void MainWindow::updateClocks() {
    for (Color c : {WHITE, BLACK}) {
        if (!clockEnabled && !flagged) {
            clockLabel[c]->setText("--:--");
            clockLabel[c]->setStyleSheet("QLabel { background: #2b2b2b; color: #9a9a9a; padding: 3px 8px; border-radius: 4px; }");
            continue;
        }
        qint64 ms = clockMs[c];
        bool active = clockRunning && current.side_to_move() == c && !gameOver;
        if (active) ms -= turnTimer.elapsed();
        clockLabel[c]->setText(formatClock(ms));
        QString bg = active ? (ms < 20000 ? "#a31515" : "#2e7d32") : "#2b2b2b";
        clockLabel[c]->setStyleSheet(
            QString("QLabel { background: %1; color: white; padding: 3px 8px; border-radius: 4px; }").arg(bg));
    }
}

void MainWindow::updateInteractivity() {
    bool humanTurn = !isEngineTurn() || !atLiveEnd();
    board->setInteractive(!gameOver && humanTurn && !moveRequest);
}

void MainWindow::onClockTick() {
    if (!clockEnabled || !clockRunning || gameOver) return;
    Color stm = current.side_to_move();
    if (clockMs[stm] - turnTimer.elapsed() <= 0) {
        clockMs[stm] = 0;
        clockRunning = false;
        flagged = true;
        cancelEngine();
        positionChanged(false);
        return;
    }
    updateClocks();
}

void MainWindow::updateMoveTable() {
    moveTable->blockSignals(true);
    moveTable->clearContents();
    bool blackFirst = startPos.side_to_move() == BLACK;
    int total = int(line.size()) + (blackFirst ? 1 : 0);
    int rows = (total + 1) / 2;
    moveTable->setRowCount(rows);
    QStringList labels;
    for (int r = 0; r < rows; ++r) labels << QString::number(startPos.fullmove_number() + r);
    moveTable->setVerticalHeaderLabels(labels);

    Position p = startPos;
    for (size_t i = 0; i < line.size(); ++i) {
        int idx = int(i) + (blackFirst ? 1 : 0);
        auto* item = new QTableWidgetItem(QString::fromStdString(p.san(line[i])));
        item->setData(Qt::UserRole, int(i) + 1);  // ply after this move
        if (int(i) >= ply) item->setForeground(QColor(150, 150, 150));
        moveTable->setItem(idx / 2, idx % 2, item);
        p.do_move(line[i]);
    }
    if (blackFirst && rows > 0) moveTable->setItem(0, 0, new QTableWidgetItem("..."));

    moveTable->clearSelection();
    if (ply > 0) {
        int idx = ply - 1 + (blackFirst ? 1 : 0);
        if (auto* it = moveTable->item(idx / 2, idx % 2)) {
            moveTable->setCurrentItem(it);
            moveTable->scrollToItem(it);
        }
    }
    moveTable->blockSignals(false);
}

void MainWindow::onMoveTableClicked(int row, int column) {
    QTableWidgetItem* it = moveTable->item(row, column);
    if (!it) return;
    bool ok = false;
    int target = it->data(Qt::UserRole).toInt(&ok);
    if (ok) gotoPly(target);
}

// ---------------------------------------------------------------- engine interaction

void MainWindow::cancelEngine() {
    moveRequest = 0;
    hintRequest = 0;
    analysisRequest = 0;
    engine->abortAndWait();
}

void MainWindow::requestEngineMove() {
    if (gameOver) return;
    const Level& lv = Levels[level];

    // Weak levels occasionally play a random move
    if (lv.blunderPct > 0 && int(QRandomGenerator::global()->bounded(100)) < lv.blunderPct) {
        MoveList list;
        generate_legal(current, list);
        if (!list.empty()) {
            Move m = list[int(QRandomGenerator::global()->bounded(list.size()))].move;
            int id = nextRequestId++;
            moveRequest = id;
            updateStatus();
            updateInteractivity();
            QTimer::singleShot(400, this, [this, id, m]() { onBestMove(id, m.raw()); });
            return;
        }
    }

    SearchLimits limits;
    limits.depth = lv.depth;
    if (lv.movetimeMs) limits.movetime = lv.movetimeMs;
    if (clockEnabled) {
        // Never use more than a reasonable share of the remaining time
        Color us = current.side_to_move();
        qint64 remaining = clockMs[us] - (clockRunning ? turnTimer.elapsed() : 0);
        qint64 inc = qint64(TimeControls[timeControl].incSec) * 1000;
        qint64 budget = qMax<qint64>(30, remaining / 30 + inc * 3 / 4);
        budget = qMin(budget, qMax<qint64>(10, remaining / 3));
        limits.movetime = lv.movetimeMs ? qMin<qint64>(lv.movetimeMs, budget) : budget;
    }
    if (!limits.depth && !limits.movetime) limits.movetime = 1000;

    moveRequest = nextRequestId++;
    engine->startSearch(current, limits, moveRequest);
    engineLabel->setText(tr("Thinking..."));
    updateStatus();
    updateInteractivity();
}

void MainWindow::onBestMove(int requestId, quint16 raw) {
    Move m(raw);
    if (requestId == hintRequest && hintRequest) {
        hintRequest = 0;
        if (m && current.parse_uci(m.uci()) == m) {
            board->setHintMove(m);
            statusBar()->showMessage(tr("Hint: %1").arg(QString::fromStdString(current.san(m))), 8000);
        }
        engineLabel->setText(tr("Idle"));
        return;
    }
    if (requestId != moveRequest || !moveRequest) return;  // stale result
    moveRequest = 0;
    engineLabel->setText(tr("Idle"));
    if (!m || current.parse_uci(m.uci()) != m) {
        updateStatus();
        updateInteractivity();
        return;
    }
    makeMove(m);
}

void MainWindow::onSearchInfo(int requestId, int depth, int scoreWhite, qulonglong nodes, qulonglong nps,
                              const QString& pvSan) {
    if (!requestId || (requestId != moveRequest && requestId != hintRequest && requestId != analysisRequest)) return;
    evalLabel->setText(QString::fromStdString(score_to_string(scoreWhite)));
    engineLabel->setText(tr("Depth %1   Nodes %2   %3 nps").arg(depth).arg(formatCount(nodes), formatCount(nps)));
    pvText->setPlainText(pvSan);
}

void MainWindow::startAnalysis() {
    cancelEngine();
    if (gameOver) {
        engineLabel->setText(tr("Game over"));
        return;
    }
    SearchLimits limits;
    limits.infinite = true;
    analysisRequest = nextRequestId++;
    engine->startSearch(current, limits, analysisRequest);
    engineLabel->setText(tr("Analyzing..."));
}

void MainWindow::toggleAnalysis(bool on) {
    analyzing = on;
    if (on) {
        if (mode != Mode::HumanHuman) {
            mode = Mode::HumanHuman;
            statusBar()->showMessage(tr("Analysis mode: both sides are played by you"), 5000);
        }
        startAnalysis();
    } else {
        cancelEngine();
        engineLabel->setText(tr("Idle"));
    }
    updateStatus();
    updateInteractivity();
}

// ---------------------------------------------------------------- actions

void MainWindow::onMoveRequested(quint16 raw) {
    Move m(raw);
    if (gameOver || current.parse_uci(m.uci()) != m) return;
    if (moveRequest) return;  // engine is thinking
    if (hintRequest) cancelEngine();
    makeMove(m);
}

void MainWindow::newGameDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("New Game"));
    auto* form = new QFormLayout(&dlg);
    auto* modeBox = new QComboBox(&dlg);
    for (auto n : ModeNames) modeBox->addItem(tr(n));
    modeBox->setCurrentIndex(int(mode));
    auto* levelBox = new QComboBox(&dlg);
    for (const auto& l : Levels) levelBox->addItem(tr(l.name));
    levelBox->setCurrentIndex(level);
    auto* tcBox = new QComboBox(&dlg);
    for (const auto& t : TimeControls) tcBox->addItem(tr(t.name));
    tcBox->setCurrentIndex(timeControl);
    auto* fromCurrent = new QComboBox(&dlg);
    fromCurrent->addItem(tr("Standard starting position"));
    fromCurrent->addItem(tr("Current board position"));
    form->addRow(tr("Game type:"), modeBox);
    form->addRow(tr("Engine level:"), levelBox);
    form->addRow(tr("Time control:"), tcBox);
    form->addRow(tr("Start from:"), fromCurrent);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) return;

    Position start = fromCurrent->currentIndex() == 1 ? Position(current.fen()) : Position();
    startNewGame(start, Mode(modeBox->currentIndex()), levelBox->currentIndex(), tcBox->currentIndex());
    saveSettings();
}

void MainWindow::undoMove() {
    if (ply == 0) return;
    int target = ply - 1;
    // Against the engine, take back to the human's turn
    if (mode == Mode::HumanWhite || mode == Mode::HumanBlack) {
        Color human = mode == Mode::HumanWhite ? WHITE : BLACK;
        Position p = startPos;
        std::vector<Color> stmAt(line.size() + 1);
        for (size_t i = 0; i <= line.size(); ++i) {
            stmAt[i] = p.side_to_move();
            if (i < line.size()) p.do_move(line[i]);
        }
        while (target > 0 && stmAt[size_t(target)] != human) --target;
        if (stmAt[size_t(target)] != human && target == 0 && ply > 0 && stmAt[0] != human) target = 0;
    }
    gotoPly(target);
}

void MainWindow::redoMove() {
    if (ply >= int(line.size())) return;
    int target = ply + 1;
    if ((mode == Mode::HumanWhite || mode == Mode::HumanBlack) && target < int(line.size())) {
        Color human = mode == Mode::HumanWhite ? WHITE : BLACK;
        Position p = current;
        p.do_move(line[size_t(ply)]);
        if (p.side_to_move() != human) ++target;  // also replay the engine's answer
    }
    gotoPly(target);
}

void MainWindow::gotoStart() { gotoPly(0); }
void MainWindow::gotoEnd() { gotoPly(int(line.size())); }

void MainWindow::flipBoard() {
    board->setFlipped(!board->isFlipped());
    updateStatus();
}

void MainWindow::moveNow() {
    if (gameOver) return;
    if (moveRequest) {
        engine->stopSearch();  // the engine answers with the best move found so far
        return;
    }
    if (analyzing) {
        analyzeAction->setChecked(false);
    }
    // Let the engine play for the side to move (switching sides against a human)
    if (mode == Mode::HumanWhite && current.side_to_move() == WHITE) mode = Mode::HumanBlack;
    else if (mode == Mode::HumanBlack && current.side_to_move() == BLACK) mode = Mode::HumanWhite;
    if (mode == Mode::HumanWhite || mode == Mode::HumanBlack) board->setFlipped(mode == Mode::HumanBlack);
    cancelEngine();
    requestEngineMove();
}

void MainWindow::showHint() {
    if (gameOver || moveRequest) return;
    if (analyzing) {
        statusBar()->showMessage(tr("The analysis panel already shows the best line"), 4000);
        return;
    }
    cancelEngine();
    SearchLimits limits;
    limits.movetime = 1000;
    hintRequest = nextRequestId++;
    engine->startSearch(current, limits, hintRequest);
    engineLabel->setText(tr("Looking for a hint..."));
}

void MainWindow::loadFen() {
    bool ok = false;
    QString fen = QInputDialog::getText(this, tr("Load FEN"), tr("FEN:"), QLineEdit::Normal,
                                        QString::fromStdString(current.fen()), &ok);
    if (!ok || fen.trimmed().isEmpty()) return;
    Position p;
    if (!p.set_fen(fen.trimmed().toStdString())) {
        QMessageBox::warning(this, tr("Load FEN"), tr("Invalid FEN string."));
        return;
    }
    startNewGame(p, mode, level, timeControl);
}

void MainWindow::copyFen() {
    QApplication::clipboard()->setText(QString::fromStdString(current.fen()));
    statusBar()->showMessage(tr("FEN copied to clipboard"), 3000);
}

void MainWindow::pasteFen() {
    QString fen = QApplication::clipboard()->text().trimmed();
    Position p;
    if (fen.isEmpty() || !p.set_fen(fen.toStdString())) {
        QMessageBox::warning(this, tr("Paste FEN"), tr("The clipboard does not contain a valid FEN."));
        return;
    }
    startNewGame(p, mode, level, timeControl);
}

QString MainWindow::pgnText() const {
    PgnGame g;
    g.startFen = startPos.fen();
    g.moves = line;
    g.set_tag("Event", "Qt Chess game");
    g.set_tag("Site", "Qt Chess");
    g.set_tag("Date", QDate::currentDate().toString("yyyy.MM.dd").toStdString());
    g.set_tag("Round", "-");
    g.set_tag("White", playerName(WHITE).toStdString());
    g.set_tag("Black", playerName(BLACK).toStdString());
    // The result is only known if the final position of the line ends the game
    Position end = startPos;
    for (Move m : line) end.do_move(m);
    std::string res = result_string(end.result());
    if (res == "*" && flagged) res = resultTag.toStdString();
    g.result = res;
    if (clockEnabled || flagged)
        g.set_tag("TimeControl", QString("%1+%2")
                                     .arg(TimeControls[timeControl].baseSec)
                                     .arg(TimeControls[timeControl].incSec)
                                     .toStdString());
    return QString::fromStdString(write_pgn(g));
}

void MainWindow::savePgn() {
    QString file = QFileDialog::getSaveFileName(this, tr("Save PGN"), "game.pgn", tr("PGN files (*.pgn);;All files (*)"));
    if (file.isEmpty()) return;
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Save PGN"), tr("Cannot write %1").arg(file));
        return;
    }
    QTextStream out(&f);
    out << pgnText();
    statusBar()->showMessage(tr("Game saved to %1").arg(file), 4000);
}

void MainWindow::copyPgn() {
    QApplication::clipboard()->setText(pgnText());
    statusBar()->showMessage(tr("PGN copied to clipboard"), 3000);
}

void MainWindow::openPgn() {
    QString file = QFileDialog::getOpenFileName(this, tr("Open PGN"), QString(), tr("PGN files (*.pgn);;All files (*)"));
    if (file.isEmpty()) return;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Open PGN"), tr("Cannot read %1").arg(file));
        return;
    }
    PgnGame g;
    std::string err;
    if (!read_pgn(QString::fromUtf8(f.readAll()).toStdString(), g, &err)) {
        QMessageBox::warning(this, tr("Open PGN"), tr("Could not parse the game:\n%1").arg(QString::fromStdString(err)));
        return;
    }
    Position start;
    start.set_fen(g.startFen);
    startNewGame(start, Mode::HumanHuman, level, 0);
    line = g.moves;
    gotoPly(int(line.size()));
    updateMoveTable();
    statusBar()->showMessage(tr("Loaded %1 moves from %2").arg(line.size()).arg(file), 5000);
}

bool MainWindow::playUciMoves(const QStringList& moves) {
    for (const QString& s : moves) {
        Move m = current.parse_uci(s.toStdString());
        if (!m) return false;
        cancelEngine();
        makeMove(m);
    }
    return true;
}

void MainWindow::showAbout() {
    QMessageBox::about(this, tr("About Qt Chess"),
                       tr("<h3>Qt Chess 1.0</h3>"
                          "<p>A complete chess program with its own engine.</p>"
                          "<p><b>Engine:</b> bitboards with magic move generation, alpha-beta (PVS) search with "
                          "iterative deepening, transposition table, quiescence search, null-move pruning, "
                          "late move reductions, killer/history heuristics and a tapered PeSTO evaluation.</p>"
                          "<p><b>Rules:</b> castling, en passant, promotion, check, checkmate, stalemate, "
                          "fifty-move rule, threefold repetition and insufficient material.</p>"
                          "<p>The engine also speaks UCI: run <tt>chess-uci</tt> inside any UCI GUI.</p>"));
}
