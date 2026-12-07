#include "boardwidget.h"

#include <QHash>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QRadialGradient>
#include <QtMath>

#include "promotiondialog.h"

using namespace chess;

namespace {

const QColor LightSquare(240, 217, 181);
const QColor DarkSquare(181, 136, 99);
const QColor LastMoveColor(205, 210, 106, 160);
const QColor SelectedColor(20, 85, 30, 120);
const QColor LegalColor(20, 85, 30, 100);
const QColor HintColor(21, 120, 200, 190);

QFont pieceFont() {
    QFont f;
    // Fonts known to contain the Unicode chess symbols
    f.setFamilies({"DejaVu Sans", "Segoe UI Symbol", "Noto Sans Symbols2", "Apple Symbols", "Arial Unicode MS",
                   "FreeSerif"});
    f.setPixelSize(200);
    return f;
}

struct GlyphPaths {
    QPainterPath solid;    // filled silhouette (black chess symbol)
    QPainterPath outline;  // white chess symbol: outline and inner details
    QRectF bounds;
};

// Glyph outlines, built once per piece type and cached
const GlyphPaths& glyph(PieceType pt) {
    static QHash<int, GlyphPaths> cache;
    auto it = cache.find(pt);
    if (it != cache.end()) return *it;

    // U+2654..2659 = white K Q R B N P, U+265A..265F = black K Q R B N P
    static const int order[PIECE_TYPE_NB] = {0, 5, 4, 3, 2, 1, 0};  // index into K Q R B N P
    QFont f = pieceFont();
    GlyphPaths g;
    g.solid.addText(0, 0, f, QString(QChar(0x265A + order[pt])));
    g.outline.addText(0, 0, f, QString(QChar(0x2654 + order[pt])));
    g.bounds = g.solid.boundingRect().united(g.outline.boundingRect());
    return *cache.insert(pt, g);
}

}  // namespace

void BoardWidget::paintPiece(QPainter& p, Piece piece, const QRectF& rect) {
    if (piece == NO_PIECE) return;
    const GlyphPaths& g = glyph(type_of(piece));
    if (g.bounds.isEmpty()) return;

    // Fit the glyph into 82% of the square (keeping proportions), bottom-aligned like real pieces
    qreal target = rect.height() * 0.82;
    qreal scale = target / qMax(g.bounds.width(), g.bounds.height());
    QTransform t;
    t.translate(rect.center().x() - g.bounds.center().x() * scale,
                rect.bottom() - rect.height() * 0.08 - g.bounds.bottom() * scale);
    t.scale(scale, scale);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath solid = t.map(g.solid);
    QPainterPath outline = t.map(g.outline);
    // Overlapping contours (e.g. the king's cross) must not punch holes in the silhouette
    solid.setFillRule(Qt::WindingFill);
    if (color_of(piece) == WHITE) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255));
        p.drawPath(solid);
        p.setBrush(QColor(20, 20, 20));
        p.drawPath(outline);
    } else {
        p.setPen(QPen(QColor(255, 255, 255, 140), qMax(0.8, rect.height() / 90.0)));
        p.setBrush(QColor(25, 25, 25));
        p.drawPath(solid);
    }
    p.restore();
}

QIcon BoardWidget::pieceIcon(Piece piece, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    paintPiece(p, piece, QRectF(0, 0, size, size));
    return QIcon(pm);
}

BoardWidget::BoardWidget(QWidget* parent) : QWidget(parent) {
    setMouseTracking(false);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setPosition(Position());
}

void BoardWidget::setPosition(const Position& p, Move last) {
    pos = p;
    lastMove = last;
    hintMove = Move::none();
    bestArrow = Move::none();
    badgeSquare = -1;
    badge = QPixmap();
    generate_legal(pos, legalMoves);
    clearSelection();
    update();
}

void BoardWidget::setFlipped(bool f) {
    flipped = f;
    update();
}

void BoardWidget::setInteractive(bool on) {
    interactive = on;
    if (!on) clearSelection();
    update();
}

void BoardWidget::setShowLegalMoves(bool on) {
    showLegal = on;
    update();
}

void BoardWidget::setShowCoordinates(bool on) {
    showCoords = on;
    update();
}

void BoardWidget::setHintMove(Move m) {
    hintMove = m;
    update();
}

void BoardWidget::setBadge(int square, const QPixmap& icon) {
    badgeSquare = square;
    badge = icon;
    update();
}

void BoardWidget::setBestMoveArrow(Move m) {
    bestArrow = m;
    update();
}

void BoardWidget::clearSelection() {
    selected = -1;
    dragging = false;
    pressedOnSelected = false;
}

QRectF BoardWidget::boardRect() const {
    qreal side = qMin(width(), height()) - 8;
    side = qMax<qreal>(side, 8);
    return QRectF((width() - side) / 2.0, (height() - side) / 2.0, side, side);
}

QRectF BoardWidget::squareRect(int sq) const {
    QRectF b = boardRect();
    qreal s = b.width() / 8.0;
    int f = file_of(sq), r = rank_of(sq);
    int col = flipped ? 7 - f : f;
    int row = flipped ? r : 7 - r;
    return QRectF(b.left() + col * s, b.top() + row * s, s, s);
}

int BoardWidget::squareAt(const QPointF& pt) const {
    QRectF b = boardRect();
    if (!b.contains(pt)) return -1;
    qreal s = b.width() / 8.0;
    int col = qBound(0, int((pt.x() - b.left()) / s), 7);
    int row = qBound(0, int((pt.y() - b.top()) / s), 7);
    int f = flipped ? 7 - col : col;
    int r = flipped ? row : 7 - row;
    return make_square(f, r);
}

bool BoardWidget::canMoveFrom(int sq) const {
    if (!interactive || sq < 0) return false;
    Piece pc = pos.piece_on(sq);
    if (pc == NO_PIECE || color_of(pc) != pos.side_to_move()) return false;
    for (const auto& em : legalMoves)
        if (em.move.from() == sq) return true;
    return false;
}

bool BoardWidget::tryMove(int from, int to) {
    QVector<Move> candidates;
    for (const auto& em : legalMoves)
        if (em.move.from() == from && em.move.to() == to) candidates.push_back(em.move);
    if (candidates.isEmpty()) return false;

    Move chosen = candidates.first();
    if (candidates.size() > 1) {  // promotion: ask which piece
        dragging = false;
        update();
        PieceType pt = PromotionDialog::ask(pos.side_to_move(), this);
        if (pt == NO_PIECE_TYPE) {
            clearSelection();
            update();
            return true;  // handled (cancelled)
        }
        for (Move m : candidates)
            if (m.promotion() == pt) chosen = m;
    }
    clearSelection();
    emit moveRequested(chosen.raw());
    return true;
}

void BoardWidget::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) {
        clearSelection();
        update();
        return;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QPointF pt = e->position();
#else
    QPointF pt = e->localPos();
#endif
    int sq = squareAt(pt);
    if (sq < 0) return;

    // Second click of click-to-move
    if (selected >= 0 && sq != selected && !canMoveFrom(sq)) {
        if (!tryMove(selected, sq)) clearSelection();
        update();
        return;
    }
    if (canMoveFrom(sq)) {
        pressedOnSelected = (sq == selected);
        selected = sq;
        dragging = true;
        dragPos = pt;
        pressPos = pt;
    } else {
        clearSelection();
    }
    update();
}

void BoardWidget::mouseMoveEvent(QMouseEvent* e) {
    if (!dragging) return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    dragPos = e->position();
#else
    dragPos = e->localPos();
#endif
    update();
}

void BoardWidget::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton || !dragging) return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QPointF pt = e->position();
#else
    QPointF pt = e->localPos();
#endif
    dragging = false;
    int sq = squareAt(pt);
    if (sq >= 0 && sq != selected) {
        if (!tryMove(selected, sq)) clearSelection();
    } else if (sq == selected && pressedOnSelected) {
        clearSelection();  // clicking the selected piece again deselects it
    }
    update();
}

void BoardWidget::drawArrow(QPainter& p, int from, int to, const QColor& color) {
    QPointF a = squareRect(from).center(), b = squareRect(to).center();
    qreal s = squareRect(from).width();
    QLineF line(a, b);
    qreal len = line.length();
    if (len < 1) return;
    QPointF dir = (b - a) / len;
    QPointF normal(-dir.y(), dir.x());
    qreal headLen = s * 0.4, headW = s * 0.25, shaftW = s * 0.09;
    QPointF headBase = b - dir * headLen;
    QPainterPath path;
    path.moveTo(a + normal * shaftW);
    path.lineTo(headBase + normal * shaftW);
    path.lineTo(headBase + normal * headW);
    path.lineTo(b);
    path.lineTo(headBase - normal * headW);
    path.lineTo(headBase - normal * shaftW);
    path.lineTo(a - normal * shaftW);
    path.closeSubpath();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPath(path);
    p.restore();
}

void BoardWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    QRectF b = boardRect();
    qreal s = b.width() / 8.0;

    // Frame
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(90, 60, 40));
    p.drawRect(b.adjusted(-3, -3, 3, 3));

    // Squares and highlights
    for (int sq = 0; sq < 64; ++sq) {
        QRectF r = squareRect(sq);
        bool light = (file_of(sq) + rank_of(sq)) % 2 == 1;
        p.fillRect(r, light ? LightSquare : DarkSquare);
        if (lastMove && (sq == lastMove.from() || sq == lastMove.to())) p.fillRect(r, LastMoveColor);
        if (sq == selected) p.fillRect(r, SelectedColor);
    }

    // King in check
    if (pos.in_check()) {
        QRectF r = squareRect(pos.king_square(pos.side_to_move()));
        QRadialGradient grad(r.center(), r.width() * 0.6);
        grad.setColorAt(0.0, QColor(255, 0, 0, 230));
        grad.setColorAt(0.5, QColor(231, 0, 0, 160));
        grad.setColorAt(1.0, QColor(169, 0, 0, 0));
        p.fillRect(r, grad);
    }

    // Coordinates
    if (showCoords) {
        QFont f = font();
        f.setPixelSize(qMax(8, int(s * 0.17)));
        f.setBold(true);
        p.setFont(f);
        for (int i = 0; i < 8; ++i) {
            int fileSq = make_square(i, flipped ? 7 : 0);
            QRectF fr = squareRect(fileSq).adjusted(2, 2, -3, -1);
            bool light = (file_of(fileSq) + rank_of(fileSq)) % 2 == 1;
            p.setPen(light ? DarkSquare : LightSquare);
            p.drawText(fr, Qt::AlignRight | Qt::AlignBottom, QString(QChar('a' + i)));

            int rankSq = make_square(flipped ? 7 : 0, i);
            QRectF rr = squareRect(rankSq).adjusted(3, 2, -2, -2);
            light = (file_of(rankSq) + rank_of(rankSq)) % 2 == 1;
            p.setPen(light ? DarkSquare : LightSquare);
            p.drawText(rr, Qt::AlignLeft | Qt::AlignTop, QString(QChar('1' + i)));
        }
    }

    // Pieces (except the one being dragged)
    for (int sq = 0; sq < 64; ++sq) {
        if (dragging && sq == selected) continue;
        paintPiece(p, pos.piece_on(sq), squareRect(sq));
    }

    // Legal move markers
    if (showLegal && selected >= 0) {
        p.setPen(Qt::NoPen);
        for (const auto& em : legalMoves) {
            if (em.move.from() != selected) continue;
            QRectF r = squareRect(em.move.to());
            if (pos.is_capture(em.move)) {
                QPainterPath ring;
                ring.addRect(r);
                QPainterPath inner;
                inner.addEllipse(r.adjusted(-s * 0.02, -s * 0.02, s * 0.02, s * 0.02));
                p.setBrush(LegalColor);
                p.drawPath(ring.subtracted(inner));
            } else {
                p.setBrush(LegalColor);
                p.drawEllipse(r.center(), s * 0.15, s * 0.15);
            }
        }
    }

    if (hintMove) drawArrow(p, hintMove.from(), hintMove.to(), HintColor);
    if (bestArrow) drawArrow(p, bestArrow.from(), bestArrow.to(), QColor(129, 182, 76, 190));

    // Classification badge in the top-right corner of the square
    if (badgeSquare >= 0 && !badge.isNull()) {
        QRectF r = squareRect(badgeSquare);
        qreal bs = s * 0.42;
        QRectF br(r.right() - bs * 0.72, r.top() - bs * 0.28, bs, bs);
        if (br.top() < 0) br.moveTop(0);
        if (br.right() > width()) br.moveRight(width());
        p.drawPixmap(br, badge, QRectF(QPointF(0, 0), badge.size()));
    }

    // Dragged piece follows the cursor
    if (dragging && selected >= 0 && (dragPos - pressPos).manhattanLength() > 3) {
        QRectF r(dragPos.x() - s / 2, dragPos.y() - s / 2, s, s);
        paintPiece(p, pos.piece_on(selected), r);
    } else if (dragging && selected >= 0) {
        paintPiece(p, pos.piece_on(selected), squareRect(selected));
    }
}
