#pragma once

// Small custom widgets used by the main window: avatars, player panels with captured
// pieces and chat bubbles, the evaluation bar and the evaluation graph of a game review.

#include <QLabel>
#include <QPixmap>
#include <QWidget>
#include <vector>

#include "bot.h"
#include "position.h"
#include "review.h"

class QTimer;

namespace avatar {
// Round avatar for a bot (coloured disc with its initials)
QPixmap forBot(const chess::BotProfile& bot, int size);
// Avatar for a human player (neutral silhouette)
QPixmap forHuman(int size, const QColor& color = QColor(0x7a, 0x8a, 0x99));
}  // namespace avatar

// Name, rating, captured pieces, material balance, clock and (for bots) a chat bubble.
class PlayerPanel : public QWidget {
    Q_OBJECT
public:
    explicit PlayerPanel(QWidget* parent = nullptr);

    void setPlayer(const QString& name, const QString& rating, const QPixmap& avatar);
    // Pieces of the *opponent* that this player has captured, and the material lead (in pawns)
    void setCaptured(const std::vector<chess::Piece>& pieces, int materialLead);
    void setClock(const QString& text, bool active, bool low, bool enabled);
    void setToMove(bool on);
    void say(const QString& text, int ms = 5000);  // shows a speech bubble
    void clearSpeech();

private:
    QLabel* avatarLabel;
    QLabel* nameLabel;
    QLabel* ratingLabel;
    QWidget* capturedWidget;
    QLabel* leadLabel;
    QLabel* clockLabel;
    QLabel* bubble;
    QTimer* bubbleTimer;
};

// Vertical evaluation bar (White at the bottom unless flipped)
class EvalBar : public QWidget {
    Q_OBJECT
public:
    explicit EvalBar(QWidget* parent = nullptr);
    void setEval(chess::Value whiteScore);  // centipawns or mate score, White POV
    void setFlipped(bool f);
    QSize sizeHint() const override { return {26, 400}; }
    QSize minimumSizeHint() const override { return {20, 100}; }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    chess::Value score = 0;
    double shown = 50.0;  // white share in %, animated
    bool flipped = false;
    QTimer* anim;
};

// Evaluation graph of a reviewed game. Click to jump to a position.
class EvalGraph : public QWidget {
    Q_OBJECT
public:
    explicit EvalGraph(QWidget* parent = nullptr);
    void setReview(const chess::GameReview* review);
    void setCurrentPly(int ply);
    QSize sizeHint() const override { return {300, 90}; }
    QSize minimumSizeHint() const override { return {120, 60}; }

signals:
    void plyClicked(int ply);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;

private:
    int plyAt(double x) const;
    const chess::GameReview* review = nullptr;
    int current = 0;
};

// Coloured circle with a classification symbol (used in lists and on the board)
QPixmap classificationIcon(chess::MoveClass c, int size);
QColor classificationColor(chess::MoveClass c);
