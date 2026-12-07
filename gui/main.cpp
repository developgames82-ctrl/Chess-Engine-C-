#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

#include "boardwidget.h"
#include "mainwindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Qt Chess");
    QApplication::setOrganizationName("QtChess");
    QApplication::setApplicationVersion("2.0");

    QCommandLineParser parser;
    parser.setApplicationDescription("Chess game with a built-in engine");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption movesOpt("moves", "Play these UCI moves (comma separated) at start-up.", "moves");
    QCommandLineOption shotOpt("screenshot", "Save a screenshot to <file> and exit (for testing).", "file");
    QCommandLineOption reviewOpt("review", "Open the Game Review of the moves given with --moves.");
    QCommandLineOption botsOpt("bots", "Show the bot selection screen (also shown at start-up without options).");
    parser.addOption(movesOpt);
    parser.addOption(shotOpt);
    parser.addOption(reviewOpt);
    parser.addOption(botsOpt);
    parser.process(app);

    MainWindow w;
    w.show();

    if (parser.isSet(movesOpt)) w.playUciMoves(parser.value(movesOpt).split(',', Qt::SkipEmptyParts));
    if (parser.isSet(reviewOpt)) QTimer::singleShot(100, &w, [&w]() { w.startReview(); });
    if (parser.isSet(botsOpt) || (!parser.isSet(movesOpt) && !parser.isSet(shotOpt))) w.showBotDialogAtStartup();

    if (parser.isSet(shotOpt)) {
        QString file = parser.value(shotOpt);
        QTimer::singleShot(qEnvironmentVariableIntValue("SHOT_DELAY") ? qEnvironmentVariableIntValue("SHOT_DELAY") : 1500, &w, [&w, file]() {
            QWidget* target = QApplication::activeModalWidget() ? QApplication::activeModalWidget() : &w;
            target->grab().save(file);
            QApplication::quit();
        });
    }
    return app.exec();
}
