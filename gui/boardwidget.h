#pragma once

#include <QIcon>
#include <QPixmap>
#include <QPointF>
#include <QWidget>

#include "movegen.h"
#include "position.h"

// Draws the chess board and lets the user move pieces by click-click or drag-and-drop.
class BoardWidget : public QWidget {
    Q_OBJECT
public:
    explicit BoardWidget(QWidget* parent = nullptr);

    void setPosition(const chess::Position& pos, chess::Move lastMove = chess::Move::none());
    const chess::Position& position() const { return pos; }

    void setFlipped(bool f);
    bool isFlipped() const { return flipped; }
    void setInteractive(bool on);  // may the user move pieces of the side to move?
    void setShowLegalMoves(bool on);
    void setShowCoordinates(bool on);
    void setHintMove(chess::Move m);  // drawn as an arrow, cleared by setPosition()
    // Game review: an icon in the corner of a square and the engine's best move as an arrow.
    // Both are cleared by setPosition().
    void setBadge(int square, const QPixmap& icon);
    void setBestMoveArrow(chess::Move m);

    QSize sizeHint() const override { return {640, 640}; }
    QSize minimumSizeHint() const override { return {240, 240}; }

    static void paintPiece(QPainter& p, chess::Piece piece, const QRectF& rect);
    static QIcon pieceIcon(chess::Piece piece, int size);

signals:
    void moveRequested(quint16 move);

protected:
    void paintEvent(QPaintEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;

private:
    QRectF boardRect() const;
    QRectF squareRect(int sq) const;
    int squareAt(const QPointF& pt) const;
    bool canMoveFrom(int sq) const;
    bool tryMove(int from, int to);
    void clearSelection();
    void drawArrow(QPainter& p, int from, int to, const QColor& color);

    chess::Position pos;
    chess::MoveList legalMoves;
    chess::Move lastMove;
    chess::Move hintMove;
    chess::Move bestArrow;
    int badgeSquare = -1;
    QPixmap badge;
    bool flipped = false;
    bool interactive = true;
    bool showLegal = true;
    bool showCoords = true;

    int selected = -1;
    bool dragging = false;
    bool pressedOnSelected = false;
    QPointF dragPos;
    QPointF pressPos;
};
