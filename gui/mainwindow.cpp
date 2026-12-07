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
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <iterator>

#include "boardwidget.h"
#include "botselectdialog.h"
#include "enginethread.h"
#include "movegen.h"
#include "openings.h"
#include "pgn.h"
#include "rating.h"
#include "search.h"
#include "widgets.h"

using namespace chess;

namespace {

const MainWindow::TimeControl TimeControls[] = {
    {"No clock", 0, 0},        {"1 min (Bullet)", 60, 0},     {"3 min + 2 s (Blitz)", 180, 2},
    {"5 min (Blitz)", 300, 0}, {"10 min (Rapid)", 600, 0},    {"15 min + 10 s (Rapid)", 900, 10},
    {"30 min (Classical)", 1800, 0},
};
constexpr int TimeControlCount = int(sizeof(TimeControls) / sizeof(TimeControls[0]));

const char* ModeNames[] = {"Play as White vs a bot", "Play as Black vs a bot", "Human vs Human (two players)",
                           "Bot vs Bot"};

const MoveClass ReviewRows[] = {MoveClass::Brilliant, MoveClass::Great,      MoveClass::Best,
                                MoveClass::Excellent, MoveClass::Good,       MoveClass::Book,
                                MoveClass::Inaccuracy, MoveClass::Mistake,   MoveClass::Miss,
                                MoveClass::Blunder};

const int Material[PIECE_TYPE_NB] = {0, 1, 3, 3, 5, 9, 0};

QStringList timeControlNames() {
    QStringList l;
    for (const auto& t : TimeControls) l << QObject::tr(t.name);
    return l;
}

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

QString article(MoveClass c) {
    switch (c) {
        case MoveClass::Best: return QObject::tr("is the best move");
        case MoveClass::Brilliant: return QObject::tr("is brilliant");
        case MoveClass::Great: return QObject::tr("is a great move");
        case MoveClass::Excellent: return QObject::tr("is excellent");
        case MoveClass::Good: return QObject::tr("is good");
        case MoveClass::Book: return QObject::tr("is a book move");
        case MoveClass::Inaccuracy: return QObject::tr("is an inaccuracy");
        case MoveClass::Mistake: return QObject::tr("is a mistake");
        case MoveClass::Miss: return QObject::tr("is a miss");
        case MoveClass::Blunder: return QObject::tr("is a blunder");
        case MoveClass::Forced: return QObject::tr("is forced");
        default: return {};
    }
}

}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), rng(std::random_device{}()) {
    Position::init();
    engine = new EngineThread(this);
    connect(engine, &EngineThread::bestMoveFound, this, &MainWindow::onBestMove, Qt::QueuedConnection);
    connect(engine, &EngineThread::botMoveFound, this, &MainWindow::onBotMove, Qt::QueuedConnection);
    connect(engine, &EngineThread::searchInfo, this, &MainWindow::onSearchInfo, Qt::QueuedConnection);
    reviewer = new ReviewThread(this);
    connect(reviewer, &ReviewThread::progress, this, &MainWindow::onReviewProgress, Qt::QueuedConnection);
    connect(reviewer, &ReviewThread::reviewDone, this, &MainWindow::onReviewDone, Qt::QueuedConnection);

    buildUi();
    buildMenus();
    loadSettings();

    clockTimer = new QTimer(this);
    clockTimer->setInterval(100);
    connect(clockTimer, &QTimer::timeout, this, &MainWindow::onClockTick);
    clockTimer->start();

    startNewGame(Position(), mode, timeControl);
}

MainWindow::~MainWindow() {
    reviewer->cancel();
    reviewer->wait();
    engine->abortAndWait();
}

void MainWindow::closeEvent(QCloseEvent* e) {
    saveSettings();
    reviewer->cancel();
    reviewer->wait();
    engine->abortAndWait();
    e->accept();
}

// ---------------------------------------------------------------- UI construction

void MainWindow::buildUi() {
    setWindowTitle(tr("Qt Chess"));
    auto* central = new QWidget(this);
    auto* mainLayout = new QHBoxLayout(central);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(6);

    evalBar = new EvalBar(central);
    mainLayout->addWidget(evalBar);

    board = new BoardWidget(central);
    connect(board, &BoardWidget::moveRequested, this, &MainWindow::onMoveRequested);
    mainLayout->addWidget(board, 3);

    auto* side = new QWidget(central);
    side->setMinimumWidth(340);
    side->setMaximumWidth(460);
    auto* sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);

    topPanel = new PlayerPanel(side);
    bottomPanel = new PlayerPanel(side);

    openingLabel = new QLabel(side);
    openingLabel->setWordWrap(true);
    openingLabel->setStyleSheet("QLabel { color: #a88865; font-weight: bold; }");

    statusLabel = new QLabel(side);
    statusLabel->setWordWrap(true);
    statusLabel->setAlignment(Qt::AlignCenter);
    statusLabel->setMinimumHeight(30);
    QFont sf = statusLabel->font();
    sf.setBold(true);
    statusLabel->setFont(sf);

    // ---- Moves tab
    auto* movesTab = new QWidget(side);
    auto* movesLayout = new QVBoxLayout(movesTab);
    movesLayout->setContentsMargins(4, 4, 4, 4);
    moveTable = new QTableWidget(0, 2, movesTab);
    moveTable->setHorizontalHeaderLabels({tr("White"), tr("Black")});
    moveTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    moveTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    moveTable->setSelectionMode(QAbstractItemView::SingleSelection);
    moveTable->setSelectionBehavior(QAbstractItemView::SelectItems);
    moveTable->verticalHeader()->setDefaultSectionSize(24);
    moveTable->setIconSize(QSize(16, 16));
    connect(moveTable, &QTableWidget::cellClicked, this, &MainWindow::onMoveTableClicked);

    auto* navRow = new QWidget(movesTab);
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

    engineBox = new QGroupBox(tr("Engine"), movesTab);
    auto* engineLayout = new QVBoxLayout(engineBox);
    evalLabel = new QLabel("0.00", engineBox);
    QFont ef = evalLabel->font();
    ef.setPointSizeF(ef.pointSizeF() * 1.4);
    ef.setBold(true);
    evalLabel->setFont(ef);
    engineLabel = new QLabel(tr("Idle"), engineBox);
    pvText = new QPlainTextEdit(engineBox);
    pvText->setReadOnly(true);
    pvText->setMaximumHeight(56);
    engineLayout->addWidget(evalLabel);
    engineLayout->addWidget(engineLabel);
    engineLayout->addWidget(pvText);

    movesLayout->addWidget(statusLabel);
    movesLayout->addWidget(moveTable, 1);
    movesLayout->addWidget(navRow);
    movesLayout->addWidget(engineBox);

    tabs = new QTabWidget(side);
    tabs->addTab(movesTab, tr("Moves"));
    reviewTab = buildReviewTab();
    tabs->addTab(reviewTab, tr("Game Review"));
    connect(tabs, &QTabWidget::currentChanged, this, [this](int) {
        updateEvalBarVisibility();
        positionChanged(false);
    });

    // ---- action buttons
    auto* btnRow = new QWidget(side);
    auto* btnLayout = new QHBoxLayout(btnRow);
    btnLayout->setContentsMargins(0, 0, 0, 0);
    auto* botsBtn = new QPushButton(tr("Play Bots"), btnRow);
    botsBtn->setStyleSheet("QPushButton { background: #81b64c; color: white; font-weight: bold; padding: 4px 6px; }");
    botsBtn->setMinimumWidth(botsBtn->fontMetrics().horizontalAdvance(botsBtn->text()) + 20);
    hintButton = new QPushButton(tr("Hint"), btnRow);
    drawButton = new QPushButton(tr("Draw"), btnRow);
    resignButton = new QPushButton(tr("Resign"), btnRow);
    auto* flipBtn = new QPushButton(tr("Flip"), btnRow);
    connect(botsBtn, &QPushButton::clicked, this, &MainWindow::playBotsDialog);
    connect(hintButton, &QPushButton::clicked, this, &MainWindow::showHint);
    connect(drawButton, &QPushButton::clicked, this, &MainWindow::offerDraw);
    connect(resignButton, &QPushButton::clicked, this, &MainWindow::resign);
    connect(flipBtn, &QPushButton::clicked, this, &MainWindow::flipBoard);
    btnLayout->addWidget(botsBtn);
    btnLayout->addWidget(hintButton);
    btnLayout->addWidget(drawButton);
    btnLayout->addWidget(resignButton);
    btnLayout->addWidget(flipBtn);

    sideLayout->addWidget(topPanel);
    sideLayout->addWidget(openingLabel);
    sideLayout->addWidget(tabs, 1);
    sideLayout->addWidget(btnRow);
    sideLayout->addWidget(bottomPanel);

    mainLayout->addWidget(side, 1);
    setCentralWidget(central);
    statusBar()->showMessage(tr("Welcome to Qt Chess"));
    resize(1180, 800);
}

QWidget* MainWindow::buildReviewTab() {
    auto* w = new QWidget(this);
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(4, 4, 4, 4);

    // Accuracy header: one card per player
    auto* header = new QHBoxLayout();
    for (Color c : {WHITE, BLACK}) {
        auto* card = new QWidget(w);
        auto* cl = new QVBoxLayout(card);
        cl->setContentsMargins(2, 2, 2, 2);
        cl->setSpacing(1);
        reviewAvatar[c] = new QLabel(card);
        reviewAvatar[c]->setAlignment(Qt::AlignCenter);
        reviewName[c] = new QLabel(card);
        reviewName[c]->setAlignment(Qt::AlignCenter);
        reviewAccuracy[c] = new QLabel("--", card);
        reviewAccuracy[c]->setAlignment(Qt::AlignCenter);
        QFont af = reviewAccuracy[c]->font();
        af.setBold(true);
        af.setPointSizeF(af.pointSizeF() * 1.7);
        reviewAccuracy[c]->setFont(af);
        reviewAccuracy[c]->setStyleSheet(c == WHITE ? "QLabel { background: #f0f0f0; color: #222; border-radius: 4px; padding: 2px; }"
                                                    : "QLabel { background: #3a3a3a; color: #eee; border-radius: 4px; padding: 2px; }");
        reviewRating[c] = new QLabel(card);
        reviewRating[c]->setAlignment(Qt::AlignCenter);
        reviewRating[c]->setStyleSheet("QLabel { color: #888; }");
        cl->addWidget(reviewAvatar[c]);
        cl->addWidget(reviewName[c]);
        cl->addWidget(reviewAccuracy[c]);
        cl->addWidget(reviewRating[c]);
        header->addWidget(card, 1);
        if (c == WHITE) {
            auto* acc = new QLabel(tr("Accuracy"), w);
            acc->setAlignment(Qt::AlignCenter);
            acc->setStyleSheet("QLabel { color: #888; font-weight: bold; }");
            header->addWidget(acc);
        }
    }
    l->addLayout(header);

    reviewOpening = new QLabel(w);
    reviewOpening->setWordWrap(true);
    reviewOpening->setAlignment(Qt::AlignCenter);
    reviewOpening->setStyleSheet("QLabel { color: #a88865; }");
    l->addWidget(reviewOpening);

    evalGraph = new EvalGraph(w);
    evalGraph->setMinimumHeight(80);
    connect(evalGraph, &EvalGraph::plyClicked, this, &MainWindow::gotoPly);
    l->addWidget(evalGraph);

    reviewComment = new QLabel(w);
    reviewComment->setWordWrap(true);
    reviewComment->setMinimumHeight(44);
    reviewComment->setTextFormat(Qt::RichText);
    reviewComment->setStyleSheet("QLabel { background: palette(base); border-radius: 6px; padding: 6px; }");
    l->addWidget(reviewComment);

    auto* keyRow = new QHBoxLayout();
    auto* prevKey = new QPushButton(tr("< Key move"), w);
    auto* nextKey = new QPushButton(tr("Key move >"), w);
    prevKey->setToolTip(tr("Previous brilliant/great move, mistake, miss or blunder"));
    nextKey->setToolTip(tr("Next brilliant/great move, mistake, miss or blunder"));
    connect(prevKey, &QPushButton::clicked, this, [this]() { jumpKeyMove(-1); });
    connect(nextKey, &QPushButton::clicked, this, [this]() { jumpKeyMove(+1); });
    keyRow->addWidget(prevKey);
    keyRow->addWidget(nextKey);
    l->addLayout(keyRow);

    reviewTable = new QTableWidget(int(std::size(ReviewRows)), 3, w);
    reviewTable->horizontalHeader()->hide();
    reviewTable->verticalHeader()->hide();
    reviewTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    reviewTable->setSelectionMode(QAbstractItemView::NoSelection);
    reviewTable->setShowGrid(false);
    reviewTable->setFocusPolicy(Qt::NoFocus);
    reviewTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    reviewTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    reviewTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    reviewTable->verticalHeader()->setDefaultSectionSize(22);
    reviewTable->setIconSize(QSize(18, 18));
    for (int i = 0; i < int(std::size(ReviewRows)); ++i) {
        MoveClass c = ReviewRows[i];
        auto* name = new QTableWidgetItem(QIcon(classificationIcon(c, 18)), tr(move_class_name(c)));
        name->setForeground(classificationColor(c));
        QFont f = name->font();
        f.setBold(true);
        name->setFont(f);
        reviewTable->setItem(i, 1, name);
        for (int col : {0, 2}) {
            auto* it = new QTableWidgetItem("-");
            it->setTextAlignment(Qt::AlignCenter);
            it->setFont(f);
            it->setForeground(classificationColor(c));
            reviewTable->setItem(i, col, it);
        }
    }
    l->addWidget(reviewTable, 1);

    auto* runRow = new QHBoxLayout();
    reviewDepthBox = new QComboBox(w);
    reviewDepthBox->addItem(tr("Fast"), 9);
    reviewDepthBox->addItem(tr("Standard"), 12);
    reviewDepthBox->addItem(tr("Deep"), 15);
    reviewDepthBox->setCurrentIndex(1);
    reviewButton = new QPushButton(tr("Start Review"), w);
    reviewButton->setStyleSheet("QPushButton { background: #81b64c; color: white; font-weight: bold; padding: 4px 10px; }");
    connect(reviewButton, &QPushButton::clicked, this, &MainWindow::startReview);
    runRow->addWidget(reviewDepthBox);
    runRow->addWidget(reviewButton, 1);
    l->addLayout(runRow);
    reviewProgress = new QProgressBar(w);
    reviewProgress->hide();
    l->addWidget(reviewProgress);
    return w;
}

void MainWindow::buildMenus() {
    QMenu* game = menuBar()->addMenu(tr("&Game"));
    game->addAction(tr("Play &Bots..."), QKeySequence(Qt::CTRL | Qt::Key_B), this, &MainWindow::playBotsDialog);
    game->addAction(tr("&New Game..."), QKeySequence::New, this, &MainWindow::newGameDialog);
    game->addSeparator();
    game->addAction(tr("&Resign"), this, &MainWindow::resign);
    game->addAction(tr("Offer &Draw"), this, &MainWindow::offerDraw);
    game->addAction(tr("Game Re&view"), QKeySequence(Qt::CTRL | Qt::Key_R), this, &MainWindow::startReview);
    game->addAction(tr("Reset My &Rating..."), this, &MainWindow::resetRating);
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
    moves->addAction(tr("Bot &Move Now"), QKeySequence(Qt::CTRL | Qt::Key_M), this, &MainWindow::moveNow);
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
    evalBarAction = view->addAction(tr("Always Show &Evaluation Bar"));
    evalBarAction->setCheckable(true);
    connect(evalBarAction, &QAction::toggled, this, [this](bool) { updateEvalBarVisibility(); });
    chatAction = view->addAction(tr("Bot C&hat"));
    chatAction->setCheckable(true);
    chatAction->setChecked(true);

    QMenu* help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("&About"), this, &MainWindow::showAbout);
    help->addAction(tr("About &Qt"), qApp, &QApplication::aboutQt);
}

void MainWindow::loadSettings() {
    QSettings s("QtChess", "QtChess");
    mode = Mode(qBound(0, s.value("mode", 0).toInt(), 3));
    botId[WHITE] = s.value("whiteBot", "lena").toString().toStdString();
    botId[BLACK] = s.value("blackBot", "lena").toString().toStdString();
    for (auto& id : botId)
        if (!find_bot(id)) id = "lena";
    colorChoice = qBound(0, s.value("colorChoice", 0).toInt(), 2);
    timeControl = qBound(0, s.value("timeControl", 0).toInt(), TimeControlCount - 1);
    assisted = s.value("assisted", true).toBool();
    playerRating = qMax(100, s.value("playerRating", 800).toInt());
    ratedGames = qMax(0, s.value("ratedGames", 0).toInt());
    showLegalAction->setChecked(s.value("showLegal", true).toBool());
    showCoordsAction->setChecked(s.value("showCoords", true).toBool());
    evalBarAction->setChecked(s.value("evalBarAlways", false).toBool());
    chatAction->setChecked(s.value("botChat", true).toBool());
    reviewDepthBox->setCurrentIndex(qBound(0, s.value("reviewDepth", 1).toInt(), 2));
    QByteArray geom = s.value("geometry").toByteArray();
    if (!geom.isEmpty()) restoreGeometry(geom);
}

void MainWindow::saveSettings() {
    QSettings s("QtChess", "QtChess");
    s.setValue("mode", int(mode));
    s.setValue("whiteBot", QString::fromStdString(botId[WHITE]));
    s.setValue("blackBot", QString::fromStdString(botId[BLACK]));
    s.setValue("colorChoice", colorChoice);
    s.setValue("timeControl", timeControl);
    s.setValue("assisted", assisted);
    s.setValue("playerRating", playerRating);
    s.setValue("ratedGames", ratedGames);
    s.setValue("showLegal", showLegalAction->isChecked());
    s.setValue("showCoords", showCoordsAction->isChecked());
    s.setValue("evalBarAlways", evalBarAction->isChecked());
    s.setValue("botChat", chatAction->isChecked());
    s.setValue("reviewDepth", reviewDepthBox->currentIndex());
    s.setValue("geometry", saveGeometry());
}

// ---------------------------------------------------------------- game flow

void MainWindow::showBotDialogAtStartup() { QTimer::singleShot(0, this, &MainWindow::playBotsDialog); }

void MainWindow::playBotsDialog() {
    std::string current = vsBot() ? botId[~humanColor()] : botId[BLACK];
    BotSelectDialog dlg(timeControlNames(), current, colorChoice, timeControl, assisted, this);
    if (dlg.exec() != QDialog::Accepted) return;
    startBotGame(dlg.selectedBot(), dlg.colorChoice(), dlg.timeControl(), dlg.assisted());
    saveSettings();
}

void MainWindow::startBotGame(const std::string& id, int color, int tc, bool assist) {
    colorChoice = color;
    assisted = assist;
    Color human = color == BotSelectDialog::PlayWhite   ? WHITE
                  : color == BotSelectDialog::PlayBlack ? BLACK
                                                        : (std::uniform_int_distribution<int>(0, 1)(rng) ? BLACK : WHITE);
    botId[~human] = id;
    startNewGame(Position(), human == WHITE ? Mode::HumanWhite : Mode::HumanBlack, tc);
}

void MainWindow::startNewGame(const Position& start, Mode m, int tc) {
    cancelEngine();
    reviewer->cancel();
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
    timeControl = tc;
    gameOver = false;
    gameOverAnnounced = false;
    resultTag = "*";
    gameOverText.clear();
    manualResult.clear();
    manualText.clear();
    manualPly = -1;
    flagged = false;
    haveBotEval = false;
    saidWinning = saidLosing = false;
    ratingDone = false;
    lastGameRated = false;
    lastRatingChange = 0;
    reviewValid = false;
    review = GameReview();
    evalGraph->setReview(nullptr);
    reviewProgress->hide();
    reviewButton->setEnabled(true);

    clockEnabled = TimeControls[tc].baseSec > 0;
    clockRunning = false;
    clockMs[WHITE] = clockMs[BLACK] = qint64(TimeControls[tc].baseSec) * 1000;

    board->setFlipped(mode == Mode::HumanBlack);
    evalBar->setFlipped(board->isFlipped());
    evalBar->setEval(0);
    evalLabel->setText("0.00");
    engineLabel->setText(tr("Idle"));
    pvText->clear();
    topPanel->clearSpeech();
    bottomPanel->clearSpeech();
    tabs->setCurrentIndex(0);
    rebuildCurrent();
    updateMoveTable();
    updateEvalBarVisibility();
    updateReviewView();
    positionChanged(true);
    if (vsBot()) botSay(ChatEvent::Greeting);
    statusBar()->showMessage(
        tr("New game: %1 vs %2, %3").arg(playerName(WHITE), playerName(BLACK), tr(TimeControls[tc].name)), 5000);
}

void MainWindow::rebuildCurrent() {
    current = startPos;
    for (int i = 0; i < ply; ++i) current.do_move(line[size_t(i)]);
}

bool MainWindow::isBotSide(Color c) const {
    switch (mode) {
        case Mode::HumanWhite: return c == BLACK;
        case Mode::HumanBlack: return c == WHITE;
        case Mode::HumanHuman: return false;
        case Mode::BotBot: return true;
    }
    return false;
}

bool MainWindow::isEngineTurn() const { return isBotSide(current.side_to_move()); }

const BotProfile& MainWindow::botFor(Color c) const {
    const BotProfile* b = find_bot(botId[c]);
    return b ? *b : all_bots().front();
}

bool MainWindow::helpAllowed() const { return !vsBot() || assisted || gameOver; }

QString MainWindow::playerName(Color c) const {
    if (isBotSide(c)) return QString::fromStdString(botFor(c).name);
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
    reviewValid = false;
    board->setHintMove(Move::none());
    updateMoveTable();
    positionChanged(true);
}

void MainWindow::gotoPly(int target) {
    target = qBound(0, target, int(line.size()));
    if (target == ply) return;
    cancelEngine();
    if (clockEnabled && !gameOver && target < int(line.size())) {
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
    updatePlayers();
    updateClocks();
    updateInteractivity();
    updateOpening();
    updateReviewView();

    if (gameOver) {
        if (clockRunning) {
            clockMs[current.side_to_move()] -= turnTimer.elapsed();
            clockRunning = false;
        }
        if (atLiveEnd()) applyRating();
        if (!gameOverAnnounced && atLiveEnd()) announceGameOver();
        if (analyzing) startAnalysis();
        return;
    }
    if (analyzing) {
        startAnalysis();
        return;
    }
    if (allowEngine && isEngineTurn() && atLiveEnd()) {
        int delay = mode == Mode::BotBot ? 200 : 30;
        int expectedPly = ply;
        QTimer::singleShot(delay, this, [this, expectedPly]() {
            if (ply == expectedPly && !gameOver && isEngineTurn() && !analyzing && !moveRequest && atLiveEnd())
                requestEngineMove();
        });
    }
}

void MainWindow::checkGameOver() {
    gameOver = false;
    gameOverText.clear();
    if (!manualResult.isEmpty() && ply == manualPly) {
        gameOver = true;
        resultTag = manualResult;
        gameOverText = manualText;
        return;
    }
    if (flagged && atLiveEnd()) {
        gameOver = true;
        Color loser = current.side_to_move();
        if (!hasMatingMaterial(current, ~loser)) {
            resultTag = "1/2-1/2";
            gameOverText = tr("%1 ran out of time, but the opponent cannot mate: draw.").arg(playerName(loser));
        } else {
            resultTag = loser == WHITE ? "0-1" : "1-0";
            gameOverText = tr("%1 won on time.").arg(playerName(~loser));
        }
        return;
    }
    GameStatus st = current.status();
    switch (st) {
        case GameStatus::Ongoing: resultTag = "*"; return;
        case GameStatus::Checkmate:
            gameOverText = tr("%1 won by checkmate.").arg(playerName(~current.side_to_move()));
            resultTag = current.side_to_move() == WHITE ? "0-1" : "1-0";
            break;
        case GameStatus::Stalemate: gameOverText = tr("Draw by stalemate."); break;
        case GameStatus::FiftyMoveRule: gameOverText = tr("Draw by the fifty-move rule."); break;
        case GameStatus::ThreefoldRepetition: gameOverText = tr("Draw by repetition."); break;
        case GameStatus::InsufficientMaterial: gameOverText = tr("Draw by insufficient material."); break;
    }
    if (st != GameStatus::Checkmate) resultTag = "1/2-1/2";
    gameOver = true;
}

void MainWindow::endGameManually(const QString& result, const QString& text) {
    cancelEngine();
    if (ply < int(line.size())) line.resize(size_t(ply));
    manualResult = result;
    manualText = text;
    manualPly = ply;
    updateMoveTable();
    positionChanged(false);
}

void MainWindow::applyRating() {
    if (ratingDone) return;
    ratingDone = true;
    // Only real games against a bot count: no assistance, no "bot plays for you"
    if (!vsBot() || assisted || line.size() < 2 || resultTag == "*") return;
    Color h = humanColor();
    double score = resultTag == "1/2-1/2" ? 0.5 : ((resultTag == "1-0") == (h == WHITE) ? 1.0 : 0.0);
    int before = playerRating;
    playerRating = updated_rating(playerRating, botFor(~h).elo, score, ratedGames);
    ++ratedGames;
    lastRatingChange = playerRating - before;
    lastGameRated = true;
    saveSettings();
    updatePlayers();
}

void MainWindow::resetRating() {
    if (QMessageBox::question(this, tr("Reset rating"),
                              tr("Reset your rating (%1 after %2 rated games) to 800?").arg(playerRating).arg(ratedGames)) !=
        QMessageBox::Yes)
        return;
    playerRating = 800;
    ratedGames = 0;
    saveSettings();
    updatePlayers();
}

void MainWindow::announceGameOver() {
    gameOverAnnounced = true;

    // The bot reacts to the result
    if (vsBot()) {
        Color bot = ~humanColor();
        bool botWon = (resultTag == "1-0" && bot == WHITE) || (resultTag == "0-1" && bot == BLACK);
        bool draw = resultTag == "1/2-1/2";
        botSay(draw ? ChatEvent::Draw : botWon ? ChatEvent::BotWins : ChatEvent::BotLoses);
    }

    QTimer::singleShot(400, this, [this]() {
        QDialog dlg(this);
        dlg.setWindowTitle(tr("Game over"));
        auto* l = new QVBoxLayout(&dlg);
        QString title;
        if (vsBot()) {
            Color h = humanColor();
            bool won = (resultTag == "1-0" && h == WHITE) || (resultTag == "0-1" && h == BLACK);
            title = resultTag == "1/2-1/2" ? tr("Draw") : won ? tr("You Won!") : tr("%1 Won").arg(playerName(~h));
        } else {
            title = resultTag == "1-0" ? tr("White Won") : resultTag == "0-1" ? tr("Black Won") : tr("Draw");
        }
        auto* t = new QLabel(title, &dlg);
        QFont f = t->font();
        f.setBold(true);
        f.setPointSizeF(f.pointSizeF() * 2.0);
        t->setFont(f);
        t->setAlignment(Qt::AlignCenter);
        l->addWidget(t);
        auto* reason = new QLabel(gameOverText, &dlg);
        reason->setAlignment(Qt::AlignCenter);
        reason->setStyleSheet("QLabel { color: #888; }");
        l->addWidget(reason);
        if (lastGameRated) {
            QString sign = lastRatingChange >= 0 ? "+" : "";
            QString color = lastRatingChange > 0 ? "#5d8a2f" : lastRatingChange < 0 ? "#c0392b" : "#888";
            auto* rating = new QLabel(tr("Your rating: <b>%1</b> <span style='color:%2'>(%3%4)</span>")
                                          .arg(playerRating)
                                          .arg(color, sign)
                                          .arg(lastRatingChange),
                                      &dlg);
            rating->setAlignment(Qt::AlignCenter);
            l->addWidget(rating);
        } else if (vsBot() && assisted) {
            auto* note = new QLabel(tr("Assisted games are unrated."), &dlg);
            note->setAlignment(Qt::AlignCenter);
            note->setStyleSheet("QLabel { color: #888; }");
            l->addWidget(note);
        }

        auto* avatars = new QHBoxLayout();
        for (Color c : {WHITE, BLACK}) {
            auto* a = new QLabel(&dlg);
            a->setPixmap(isBotSide(c) ? avatar::forBot(botFor(c), 72) : avatar::forHuman(72));
            a->setAlignment(Qt::AlignCenter);
            avatars->addWidget(a);
            if (c == WHITE) {
                auto* score = new QLabel(resultTag == "1/2-1/2" ? QString::fromUtf8("½ - ½") : resultTag, &dlg);
                QFont sf = score->font();
                sf.setBold(true);
                sf.setPointSizeF(sf.pointSizeF() * 1.5);
                score->setFont(sf);
                score->setAlignment(Qt::AlignCenter);
                avatars->addWidget(score);
            }
        }
        l->addLayout(avatars);

        int choice = 0;
        auto* reviewBtn = new QPushButton(tr("Game Review"), &dlg);
        reviewBtn->setStyleSheet("QPushButton { background: #81b64c; color: white; font-weight: bold; padding: 8px; font-size: 15px; }");
        reviewBtn->setEnabled(!line.empty());
        l->addWidget(reviewBtn);
        auto* row = new QHBoxLayout();
        auto* rematch = new QPushButton(vsBot() ? tr("Rematch") : tr("New Game"), &dlg);
        auto* newBot = new QPushButton(tr("New Bot"), &dlg);
        auto* close = new QPushButton(tr("Close"), &dlg);
        row->addWidget(rematch);
        row->addWidget(newBot);
        row->addWidget(close);
        l->addLayout(row);
        connect(reviewBtn, &QPushButton::clicked, &dlg, [&]() { choice = 1; dlg.accept(); });
        connect(rematch, &QPushButton::clicked, &dlg, [&]() { choice = 2; dlg.accept(); });
        connect(newBot, &QPushButton::clicked, &dlg, [&]() { choice = 3; dlg.accept(); });
        connect(close, &QPushButton::clicked, &dlg, &QDialog::reject);
        dlg.exec();

        if (choice == 1) startReview();
        else if (choice == 2) {
            if (vsBot()) startBotGame(botId[~humanColor()], colorChoice, timeControl, assisted);
            else startNewGame(Position(), mode, timeControl);
        } else if (choice == 3) playBotsDialog();
    });
}

void MainWindow::updateStatus() {
    QString text;
    if (gameOver) {
        text = gameOverText;
        statusLabel->setStyleSheet("QLabel { color: white; background: #8b1a1a; border-radius: 4px; padding: 4px; }");
    } else {
        text = tr("%1 to move").arg(current.side_to_move() == WHITE ? tr("White") : tr("Black"));
        if (vsBot()) text = current.side_to_move() == humanColor() ? tr("Your move") : tr("%1 is thinking...").arg(playerName(current.side_to_move()));
        if (current.in_check()) text += tr(" — check!");
        if (!atLiveEnd()) text += tr("  [viewing move %1 of %2]").arg(ply).arg(line.size());
        statusLabel->setStyleSheet(current.in_check()
                                       ? "QLabel { color: white; background: #b35900; border-radius: 4px; padding: 4px; }"
                                       : "QLabel { background: palette(midlight); border-radius: 4px; padding: 4px; }");
    }
    statusLabel->setText(text);
    bool help = helpAllowed();
    hintButton->setEnabled(help && !gameOver);
    resignButton->setEnabled(!gameOver && mode != Mode::BotBot);
    drawButton->setEnabled(!gameOver && mode != Mode::BotBot);
    engineBox->setVisible(help || analyzing);
    setWindowTitle(tr("Qt Chess — %1 vs %2").arg(playerName(WHITE), playerName(BLACK)));
}

void MainWindow::updatePlayers() {
    // Captured pieces: replay the game up to the current position
    std::vector<Piece> captured[COLOR_NB];  // pieces captured BY each colour
    Position p = startPos;
    for (int i = 0; i < ply; ++i) {
        Move m = line[size_t(i)];
        if (p.is_capture(m)) {
            Piece victim = m.flag() == EN_PASSANT ? make_piece(~p.side_to_move(), PAWN) : p.piece_on(m.to());
            captured[p.side_to_move()].push_back(victim);
        }
        p.do_move(m);
    }
    int material[COLOR_NB] = {0, 0};
    for (Color c : {WHITE, BLACK})
        for (PieceType pt : {PAWN, KNIGHT, BISHOP, ROOK, QUEEN}) material[c] += current.count(c, pt) * Material[pt];

    Color bottom = board->isFlipped() ? BLACK : WHITE;
    for (Color c : {WHITE, BLACK}) {
        PlayerPanel* panel = c == bottom ? bottomPanel : topPanel;
        auto& caps = captured[c];
        std::sort(caps.begin(), caps.end(), [](Piece a, Piece b) { return type_of(a) < type_of(b); });
        if (isBotSide(c)) {
            const BotProfile& b = botFor(c);
            panel->setPlayer(QString::fromStdString(b.name), QString::number(b.elo), avatar::forBot(b, 40));
        } else {
            panel->setPlayer(playerName(c), vsBot() ? QString::number(playerRating) : QString(), avatar::forHuman(40, c == WHITE ? QColor(0x9a, 0xa8, 0xb5) : QColor(0x55, 0x60, 0x6b)));
        }
        panel->setCaptured(caps, material[c] - material[~c]);
        panel->setToMove(!gameOver && current.side_to_move() == c);
    }
}

void MainWindow::updateClocks() {
    Color bottom = board->isFlipped() ? BLACK : WHITE;
    for (Color c : {WHITE, BLACK}) {
        PlayerPanel* panel = c == bottom ? bottomPanel : topPanel;
        if (!clockEnabled && !flagged) {
            panel->setClock("--:--", false, false, false);
            continue;
        }
        qint64 ms = clockMs[c];
        bool active = clockRunning && current.side_to_move() == c && !gameOver;
        if (active) ms -= turnTimer.elapsed();
        panel->setClock(formatClock(ms), active, ms < 20000, true);
    }
}

void MainWindow::updateInteractivity() {
    bool humanTurn = !isEngineTurn() || !atLiveEnd();
    board->setInteractive(!gameOver && humanTurn && !moveRequest);
}

void MainWindow::updateEvalBarVisibility() {
    bool reviewing = tabs && tabs->currentWidget() == reviewTab && reviewValid;
    bool show = evalBarAction->isChecked() || analyzing || reviewing || (helpAllowed() && mode != Mode::BotBot) ||
                mode == Mode::HumanHuman;
    evalBar->setVisible(show);
}

void MainWindow::updateOpening() {
    std::vector<Move> played(line.begin(), line.begin() + ply);
    const Opening* o = identify_opening(startPos, played);
    openingLabel->setText(o ? QString("%1  %2").arg(o->eco, o->name) : QString());
    openingLabel->setVisible(o != nullptr);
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

    const bool showClasses = reviewMatchesGame();
    Position p = startPos;
    for (size_t i = 0; i < line.size(); ++i) {
        int idx = int(i) + (blackFirst ? 1 : 0);
        auto* item = new QTableWidgetItem(QString::fromStdString(p.san(line[i])));
        item->setData(Qt::UserRole, int(i) + 1);  // ply after this move
        if (showClasses && i < review.moves.size()) {
            MoveClass c = review.moves[i].cls;
            item->setIcon(QIcon(classificationIcon(c, 16)));
            item->setToolTip(tr(move_class_name(c)));
            if (c == MoveClass::Blunder || c == MoveClass::Mistake || c == MoveClass::Miss ||
                c == MoveClass::Brilliant || c == MoveClass::Great || c == MoveClass::Inaccuracy)
                item->setForeground(classificationColor(c));
        }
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
    Color us = current.side_to_move();
    const BotProfile& bot = botFor(us);

    int maxThink = 0;
    if (clockEnabled) {
        // Never use more than a reasonable share of the remaining time
        qint64 remaining = clockMs[us] - (clockRunning ? turnTimer.elapsed() : 0);
        qint64 inc = qint64(TimeControls[timeControl].incSec) * 1000;
        qint64 budget = qMax<qint64>(30, remaining / 30 + inc * 3 / 4);
        budget = qMin(budget, qMax<qint64>(10, remaining / 3));
        maxThink = int(budget);
    }
    bool useBook = startPos.key() == Position().key() && startPos.game_ply() == 0;
    std::vector<Move> played(line.begin(), line.begin() + ply);

    moveRequest = nextRequestId++;
    thinkTimer.restart();
    engine->startBotMove(current, bot, useBook, played, maxThink, moveRequest);
    engineLabel->setText(tr("%1 is thinking...").arg(QString::fromStdString(bot.name)));
    updateStatus();
    updateInteractivity();
}

void MainWindow::botSay(ChatEvent e, double probability) {
    if (!vsBot() || !chatAction->isChecked()) return;
    if (probability < 1.0 && std::uniform_real_distribution<double>(0, 1)(rng) >= probability) return;
    Color bot = ~humanColor();
    std::string text = bot_chat(botFor(bot), e, rng);
    if (text.empty()) return;
    PlayerPanel* panel = (board->isFlipped() ? BLACK : WHITE) == bot ? bottomPanel : topPanel;
    panel->say(QString::fromStdString(text), 6000);
}

void MainWindow::onBotMove(int requestId, quint16 raw, int source, int bestScore, int chosenScore) {
    if (requestId != moveRequest || !moveRequest) return;  // stale result
    Move m(raw);
    if (!m || current.parse_uci(m.uci()) != m) {
        moveRequest = 0;
        updateStatus();
        updateInteractivity();
        return;
    }
    Color botColor = current.side_to_move();
    auto src = BotMoveSource(source);
    bool scored = src == BotMoveSource::Search || src == BotMoveSource::Intuition;

    // Bots take a human-like amount of time to move (except in bot-vs-bot games and when short of time)
    BotSkill skill = skill_for_elo(botFor(botColor).elo);
    int target = mode == Mode::BotBot ? 250
                                      : std::uniform_int_distribution<int>(skill.thinkMinMs, skill.thinkMaxMs)(rng);
    if (src == BotMoveSource::Book || src == BotMoveSource::Forced) target = qMin(target, 600);
    if (clockEnabled) {
        qint64 remaining = clockMs[botColor] - (clockRunning ? turnTimer.elapsed() : 0);
        target = int(qMin<qint64>(target, remaining / 40));
    }
    int wait = qMax(0, target - int(thinkTimer.elapsed()));

    QTimer::singleShot(wait, this, [=]() {
        if (requestId != moveRequest) return;
        moveRequest = 0;
        engineLabel->setText(tr("Idle"));

        if (vsBot() && scored) {
            // React to the human's last move first (the bot now sees the position after it)
            bool spoke = false;
            if (haveBotEval) {
                int delta = bestScore - lastBotEval;
                if (delta >= 250 && bestScore >= 150) {
                    botSay(ChatEvent::OpponentBlunder, 0.75);
                    spoke = true;
                } else if (delta <= -200) {
                    botSay(ChatEvent::OpponentGoodMove, 0.6);
                    spoke = true;
                }
            }
            Position after = current;
            after.do_move(m);
            if (!spoke) {
                if (bestScore - chosenScore >= 250 || (src == BotMoveSource::Intuition && bestScore - chosenScore >= 200)) {
                    botSay(ChatEvent::BotBlunder, 0.7);
                } else if (chosenScore >= 400 && !saidWinning) {
                    saidWinning = true;
                    botSay(ChatEvent::BotWinning);
                } else if (chosenScore <= -400 && !saidLosing) {
                    saidLosing = true;
                    botSay(ChatEvent::BotLosing);
                } else if (after.in_check()) {
                    botSay(ChatEvent::BotGivesCheck, 0.3);
                } else if (current.is_capture(m) && chosenScore - (haveBotEval ? lastBotEval : 0) >= 150) {
                    botSay(ChatEvent::BotGoodMove, 0.5);
                }
            }
            haveBotEval = true;
            lastBotEval = chosenScore;
        }
        if (scored && helpAllowed() && !analyzing) {
            Value white = botColor == WHITE ? chosenScore : -chosenScore;
            evalBar->setEval(white);
            evalLabel->setText(QString::fromStdString(score_to_string(white)));
        }
        makeMove(m);
    });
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
}

void MainWindow::onSearchInfo(int requestId, int depth, int scoreWhite, qulonglong nodes, qulonglong nps,
                              const QString& pvSan) {
    if (!requestId || (requestId != hintRequest && requestId != analysisRequest)) return;
    evalLabel->setText(QString::fromStdString(score_to_string(scoreWhite)));
    evalBar->setEval(scoreWhite);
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
    if (on && !helpAllowed()) {
        analyzeAction->blockSignals(true);
        analyzeAction->setChecked(false);
        analyzeAction->blockSignals(false);
        statusBar()->showMessage(tr("Analysis is not available during a non-assisted game"), 4000);
        return;
    }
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
    updateEvalBarVisibility();
    updateStatus();
    updatePlayers();
    updateInteractivity();
}

// ---------------------------------------------------------------- review

bool MainWindow::reviewMatchesGame() const {
    return reviewValid && reviewLine == line && reviewStart.fen() == startPos.fen();
}

void MainWindow::startReview() {
    if (line.empty()) {
        statusBar()->showMessage(tr("Play some moves first"), 3000);
        return;
    }
    tabs->setCurrentWidget(reviewTab);
    if (reviewMatchesGame()) return;
    if (!gameOver && vsBot() && !assisted) {
        if (QMessageBox::question(this, tr("Game Review"),
                                  tr("The game is still in progress. Reviewing now will end it as a resignation. "
                                     "Continue?")) != QMessageBox::Yes)
            return;
        Color loser = humanColor();
        gameOverAnnounced = true;  // go straight to the review instead of the game-over dialog
        endGameManually(loser == WHITE ? "0-1" : "1-0", tr("%1 won by resignation.").arg(playerName(~loser)));
        botSay(ChatEvent::BotWins);
        tabs->setCurrentWidget(reviewTab);
    }
    cancelEngine();
    reviewStart = startPos;
    reviewLine = line;
    reviewValid = false;
    ReviewOptions opt;
    opt.depth = reviewDepthBox->currentData().toInt();
    reviewButton->setEnabled(false);
    reviewProgress->setRange(0, int(line.size()) + 1);
    reviewProgress->setValue(0);
    reviewProgress->show();
    reviewComment->setText(tr("Analysing the game..."));
    reviewer->startReview(startPos, line, opt);
}

void MainWindow::onReviewProgress(int done, int total) {
    reviewProgress->setRange(0, total);
    reviewProgress->setValue(done);
}

void MainWindow::onReviewDone(bool complete) {
    reviewProgress->hide();
    reviewButton->setEnabled(true);
    if (!complete) {
        reviewComment->setText(tr("Review cancelled."));
        return;
    }
    review = reviewer->result();
    reviewValid = reviewLine == line;
    evalGraph->setReview(&review);
    updateMoveTable();
    updateEvalBarVisibility();
    updateReviewView();
    positionChanged(false);
    statusBar()->showMessage(tr("Game review complete"), 4000);
}

void MainWindow::updateReviewView() {
    for (Color c : {WHITE, BLACK}) {
        reviewAvatar[c]->setPixmap(isBotSide(c) ? avatar::forBot(botFor(c), 44) : avatar::forHuman(44));
        reviewName[c]->setText(playerName(c));
    }
    const bool ok = reviewMatchesGame();
    reviewButton->setText(ok ? tr("Review again") : tr("Start Review"));
    for (Color c : {WHITE, BLACK}) {
        reviewAccuracy[c]->setText(ok ? QString::number(review.side[c].accuracy, 'f', 1) : "--");
        reviewRating[c]->setText(ok ? tr("Game rating %1").arg(review.side[c].estimatedElo) : QString());
    }
    reviewOpening->setText(ok ? QString::fromStdString(review.opening) : QString());
    for (int i = 0; i < int(std::size(ReviewRows)); ++i) {
        reviewTable->item(i, 0)->setText(ok ? QString::number(review.side[WHITE].counts[int(ReviewRows[i])]) : "-");
        reviewTable->item(i, 2)->setText(ok ? QString::number(review.side[BLACK].counts[int(ReviewRows[i])]) : "-");
    }
    evalGraph->setReview(ok ? &review : nullptr);
    evalGraph->setCurrentPly(ply);

    if (!ok) {
        if (!reviewProgress->isVisible())
            reviewComment->setText(line.empty() ? tr("Play a game, then review it here.")
                                                : tr("Press <b>Start Review</b> to analyse this game."));
        return;
    }

    // The current move
    if (ply == 0) {
        reviewComment->setText(tr("Starting position. Use the arrows, the move list or the graph to step through the game."));
        if (tabs->currentWidget() == reviewTab && !analyzing) evalBar->setEval(review.evals.front());
        return;
    }
    const ReviewedMove& rm = review.moves[size_t(ply - 1)];
    QString color = classificationColor(rm.cls).name();
    QString text = QString("<span style='color:%1; font-weight:bold; font-size:13pt'>%2 %3</span>")
                       .arg(color, QString::fromStdString(rm.san), article(rm.cls));
    bool showBest = rm.bestSan.size() && rm.move != rm.bestMove && rm.cls != MoveClass::Book &&
                    rm.cls != MoveClass::Forced && rm.cls != MoveClass::Brilliant && rm.cls != MoveClass::Great;
    if (showBest) text += tr("<br>Best was <b>%1</b>").arg(QString::fromStdString(rm.bestSan));
    text += QString("<br><span style='color:#888'>%1 → %2</span>")
                .arg(QString::fromStdString(score_to_string(rm.evalBefore)),
                     QString::fromStdString(score_to_string(rm.evalAfter)));
    reviewComment->setText(text);

    if (tabs->currentWidget() == reviewTab) {
        board->setBadge(rm.move.to(), classificationIcon(rm.cls, 40));
        if (showBest && int(rm.cls) >= int(MoveClass::Inaccuracy)) board->setBestMoveArrow(rm.bestMove);
        if (!analyzing) evalBar->setEval(review.evals[size_t(ply)]);
    }
}

void MainWindow::jumpKeyMove(int direction) {
    if (!reviewMatchesGame()) return;
    auto isKey = [](MoveClass c) {
        return c == MoveClass::Brilliant || c == MoveClass::Great || c == MoveClass::Mistake || c == MoveClass::Miss ||
               c == MoveClass::Blunder;
    };
    int n = int(review.moves.size());
    for (int p = ply + direction; p >= 1 && p <= n; p += direction)
        if (isKey(review.moves[size_t(p - 1)].cls)) {
            gotoPly(p);
            return;
        }
    statusBar()->showMessage(tr("No more key moves in that direction"), 2500);
}

// ---------------------------------------------------------------- actions

void MainWindow::onMoveRequested(quint16 raw) {
    Move m(raw);
    if (gameOver || current.parse_uci(m.uci()) != m) return;
    if (moveRequest) return;  // bot is thinking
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
    auto makeBotBox = [&](const std::string& sel) {
        auto* box = new QComboBox(&dlg);
        box->setIconSize(QSize(24, 24));
        for (const auto& b : all_bots()) {
            box->addItem(QIcon(avatar::forBot(b, 24)), QString("%1 (%2)").arg(QString::fromStdString(b.name)).arg(b.elo),
                         QString::fromStdString(b.id));
            if (b.id == sel) box->setCurrentIndex(box->count() - 1);
        }
        return box;
    };
    auto* whiteBot = makeBotBox(botId[WHITE]);
    auto* blackBot = makeBotBox(botId[BLACK]);
    auto* tcBox = new QComboBox(&dlg);
    tcBox->addItems(timeControlNames());
    tcBox->setCurrentIndex(timeControl);
    auto* fromCurrent = new QComboBox(&dlg);
    fromCurrent->addItem(tr("Standard starting position"));
    fromCurrent->addItem(tr("Current board position"));
    form->addRow(tr("Game type:"), modeBox);
    form->addRow(tr("White bot:"), whiteBot);
    form->addRow(tr("Black bot:"), blackBot);
    form->addRow(tr("Time control:"), tcBox);
    form->addRow(tr("Start from:"), fromCurrent);
    auto sync = [&]() {
        Mode m = Mode(modeBox->currentIndex());
        whiteBot->setEnabled(m == Mode::HumanBlack || m == Mode::BotBot);
        blackBot->setEnabled(m == Mode::HumanWhite || m == Mode::BotBot);
    };
    connect(modeBox, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, sync);
    sync();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) return;

    botId[WHITE] = whiteBot->currentData().toString().toStdString();
    botId[BLACK] = blackBot->currentData().toString().toStdString();
    Position start = fromCurrent->currentIndex() == 1 ? Position(current.fen()) : Position();
    startNewGame(start, Mode(modeBox->currentIndex()), tcBox->currentIndex());
    saveSettings();
}

void MainWindow::undoMove() {
    if (ply == 0) return;
    if (!helpAllowed() && atLiveEnd()) {
        statusBar()->showMessage(tr("Takebacks are only available in assisted mode"), 3000);
        return;
    }
    int target = ply - 1;
    // Against a bot, take back to the human's turn
    if (vsBot() && !gameOver) {
        Color human = humanColor();
        Position p = startPos;
        std::vector<Color> stmAt(line.size() + 1);
        for (size_t i = 0; i <= line.size(); ++i) {
            stmAt[i] = p.side_to_move();
            if (i < line.size()) p.do_move(line[i]);
        }
        while (target > 0 && stmAt[size_t(target)] != human) --target;
    }
    gotoPly(target);
}

void MainWindow::redoMove() {
    if (ply >= int(line.size())) return;
    int target = ply + 1;
    if (vsBot() && !gameOver && target < int(line.size())) {
        Position p = current;
        p.do_move(line[size_t(ply)]);
        if (p.side_to_move() != humanColor()) ++target;  // also replay the bot's answer
    }
    gotoPly(target);
}

void MainWindow::gotoStart() { gotoPly(0); }
void MainWindow::gotoEnd() { gotoPly(int(line.size())); }

void MainWindow::flipBoard() {
    board->setFlipped(!board->isFlipped());
    evalBar->setFlipped(board->isFlipped());
    topPanel->clearSpeech();
    bottomPanel->clearSpeech();
    updatePlayers();
    updateClocks();
}

void MainWindow::moveNow() {
    if (gameOver) return;
    if (moveRequest) {
        engine->stopSearch();  // the bot answers with the best move found so far
        return;
    }
    if (analyzing) analyzeAction->setChecked(false);
    if (!isEngineTurn()) {
        // Let a bot play for the side to move (switching sides against a human)
        ratingDone = true;  // a bot played for you: the game is unrated
        if (mode == Mode::HumanWhite) mode = Mode::HumanBlack, botId[WHITE] = botId[BLACK];
        else if (mode == Mode::HumanBlack) mode = Mode::HumanWhite, botId[BLACK] = botId[WHITE];
        else return;
        board->setFlipped(mode == Mode::HumanBlack);
        evalBar->setFlipped(board->isFlipped());
    }
    cancelEngine();
    updatePlayers();
    requestEngineMove();
}

void MainWindow::showHint() {
    if (gameOver || moveRequest) return;
    if (!helpAllowed()) {
        statusBar()->showMessage(tr("Hints are only available in assisted mode"), 3000);
        return;
    }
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

void MainWindow::resign() {
    if (gameOver || mode == Mode::BotBot) return;
    Color loser = vsBot() ? humanColor() : current.side_to_move();
    if (QMessageBox::question(this, tr("Resign"), tr("Are you sure you want to resign?")) != QMessageBox::Yes) return;
    endGameManually(loser == WHITE ? "0-1" : "1-0", tr("%1 won by resignation.").arg(playerName(~loser)));
}

void MainWindow::offerDraw() {
    if (gameOver || mode == Mode::BotBot) return;
    if (mode == Mode::HumanHuman) {
        if (QMessageBox::question(this, tr("Draw"), tr("Agree to a draw?")) == QMessageBox::Yes)
            endGameManually("1/2-1/2", tr("Draw by agreement."));
        return;
    }
    // A bot accepts when it isn't better (by its own last evaluation) and the game is under way
    bool accept = ply >= 20 && haveBotEval && lastBotEval <= 30;
    if (accept) {
        endGameManually("1/2-1/2", tr("Draw by agreement."));
    } else {
        Color bot = ~humanColor();
        PlayerPanel* panel = (board->isFlipped() ? BLACK : WHITE) == bot ? bottomPanel : topPanel;
        panel->say(ply < 20 ? tr("A draw already? Let's play a bit first!") : tr("No thanks, I'd like to keep playing."));
    }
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
    startNewGame(p, mode, timeControl);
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
    startNewGame(p, mode, timeControl);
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
    if (isBotSide(WHITE)) g.set_tag("WhiteElo", std::to_string(botFor(WHITE).elo));
    if (isBotSide(BLACK)) g.set_tag("BlackElo", std::to_string(botFor(BLACK).elo));
    if (const Opening* o = identify_opening(startPos, line)) {
        g.set_tag("ECO", o->eco);
        g.set_tag("Opening", o->name);
    }
    // The result is only known if the final position of the line ends the game
    Position end = startPos;
    for (Move m : line) end.do_move(m);
    std::string res = result_string(end.result());
    if (res == "*" && (flagged || !manualResult.isEmpty())) res = resultTag.toStdString();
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
    startNewGame(start, Mode::HumanHuman, 0);
    line = g.moves;
    gameOverAnnounced = true;  // don't pop up the result of a loaded game
    gotoPly(int(line.size()));
    updateMoveTable();
    statusBar()->showMessage(tr("Loaded %1 moves from %2. Open Game Review to analyse it.").arg(line.size()).arg(file), 6000);
}

bool MainWindow::playUciMoves(const QStringList& moves) {
    for (const QString& s : moves) {
        Move m = current.parse_uci(s.toStdString());
        if (!m) return false;
        cancelEngine();
        makeMove(m);
        cancelEngine();
    }
    return true;
}

void MainWindow::showAbout() {
    QMessageBox::about(this, tr("About Qt Chess"),
                       tr("<h3>Qt Chess 2.0</h3>"
                          "<p>A complete chess program with its own engine.</p>"
                          "<p><b>Bots:</b> %1 opponents from 250 to 3000 rating, each with its own personality, "
                          "opening repertoire and chat. Weaker bots make human-like mistakes.</p>"
                          "<p><b>Game Review:</b> accuracy, game rating and move classifications "
                          "(brilliant, great, best, excellent, good, book, inaccuracy, mistake, miss, blunder).</p>"
                          "<p><b>Engine:</b> bitboards with magic move generation, alpha-beta (PVS) search with "
                          "iterative deepening, MultiPV, transposition table, quiescence search, null-move pruning, "
                          "late move reductions, killer/history heuristics and a tapered PeSTO evaluation.</p>"
                          "<p>The engine also speaks UCI: run <tt>chess-uci</tt> inside any UCI GUI.</p>")
                           .arg(all_bots().size()));
}
