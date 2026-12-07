#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

#include "boardwidget.h"
#include "mainwindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Qt Chess");
    QApplication::setOrganizationName("QtChess");
    QApplication::setApplicationVersion("1.0");

    QCommandLineParser parser;
    parser.setApplicationDescription("Chess game with a built-in engine");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption movesOpt("moves", "Play these UCI moves (comma separated) at start-up.", "moves");
    QCommandLineOption shotOpt("screenshot", "Save a screenshot to <file> and exit (for testing).", "file");
    parser.addOption(movesOpt);
    parser.addOption(shotOpt);
    parser.process(app);

    MainWindow w;
    w.show();

    if (parser.isSet(movesOpt)) w.playUciMoves(parser.value(movesOpt).split(',', Qt::SkipEmptyParts));

    if (parser.isSet(shotOpt)) {
        QString file = parser.value(shotOpt);
        QTimer::singleShot(qEnvironmentVariableIntValue("SHOT_DELAY") ? qEnvironmentVariableIntValue("SHOT_DELAY") : 1500, &w, [&w, file]() {
            w.grab().save(file);
            QApplication::quit();
        });
    }
    return app.exec();
}
