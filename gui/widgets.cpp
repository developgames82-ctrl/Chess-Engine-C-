#include "widgets.h"

#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

#include "boardwidget.h"

using namespace chess;

// ---------------------------------------------------------------- avatars

namespace avatar {

QPixmap forBot(const BotProfile& bot, int size) {
    qreal dpr = 2.0;
    QPixmap pm(int(size * dpr), int(size * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r(0, 0, size, size);
    QColor base = QColor::fromRgb(bot.avatarColor);
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0, base.lighter(125));
    g.setColorAt(1, base.darker(130));
    QPainterPath clip;
    clip.addRoundedRect(r, size * 0.18, size * 0.18);
    p.setClipPath(clip);
    p.fillRect(r, g);

    // A faint chess piece in the background hints at the bot's personality
    PieceType pt = KNIGHT;
    if (bot.style.queenLove >= 40) pt = QUEEN;
    else if (bot.style.kingWalk >= 40) pt = KING;
    else if (bot.style.pawnLove >= 40) pt = PAWN;
    else if (bot.style.caution >= 40) pt = ROOK;
    else if (bot.category == BotCategory::Engine) pt = KING;
    else if (bot.category == BotCategory::Master) pt = BISHOP;
    p.setOpacity(0.28);
    BoardWidget::paintPiece(p, make_piece(base.lightness() > 150 ? BLACK : WHITE, pt),
                            QRectF(size * 0.38, size * 0.30, size * 0.75, size * 0.75));
    p.setOpacity(1.0);

    QFont f;
    f.setBold(true);
    f.setPixelSize(int(size * 0.40));
    p.setFont(f);
    p.setPen(base.lightness() > 170 ? QColor(40, 40, 40) : Qt::white);
    p.drawText(r.adjusted(0, -size * 0.05, -size * 0.12, 0), Qt::AlignCenter,
               QString::fromStdString(bot.avatarText));
    return pm;
}

QPixmap forHuman(int size, const QColor& color) {
    qreal dpr = 2.0;
    QPixmap pm(int(size * dpr), int(size * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r(0, 0, size, size);
    QPainterPath clip;
    clip.addRoundedRect(r, size * 0.18, size * 0.18);
    p.setClipPath(clip);
    p.fillRect(r, color);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 210));
    p.drawEllipse(QPointF(size * 0.5, size * 0.38), size * 0.19, size * 0.19);
    p.drawEllipse(QPointF(size * 0.5, size * 1.02), size * 0.38, size * 0.38);
    return pm;
}

}  // namespace avatar

// ---------------------------------------------------------------- classification icons

QColor classificationColor(MoveClass c) { return QColor::fromRgb(move_class_color(c)); }

QPixmap classificationIcon(MoveClass c, int size) {
    qreal dpr = 2.0;
    QPixmap pm(int(size * dpr), int(size * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r(0.5, 0.5, size - 1, size - 1);
    p.setPen(QPen(QColor(255, 255, 255, 200), qMax(1.0, size / 14.0)));
    p.setBrush(classificationColor(c));
    p.drawEllipse(r);

    if (c == MoveClass::Book) {
        // A small open book
        p.setPen(QPen(Qt::white, qMax(1.0, size / 12.0)));
        p.setBrush(Qt::NoBrush);
        QPointF ctr = r.center();
        qreal w = size * 0.26, h = size * 0.30;
        QPainterPath book;
        book.moveTo(ctr.x(), ctr.y() - h * 0.7);
        book.lineTo(ctr.x(), ctr.y() + h);
        book.moveTo(ctr.x(), ctr.y() - h * 0.7);
        book.quadTo(ctr.x() - w * 0.5, ctr.y() - h * 1.1, ctr.x() - w * 1.2, ctr.y() - h * 0.8);
        book.lineTo(ctr.x() - w * 1.2, ctr.y() + h * 0.8);
        book.quadTo(ctr.x() - w * 0.5, ctr.y() + h * 0.6, ctr.x(), ctr.y() + h);
        book.moveTo(ctr.x(), ctr.y() - h * 0.7);
        book.quadTo(ctr.x() + w * 0.5, ctr.y() - h * 1.1, ctr.x() + w * 1.2, ctr.y() - h * 0.8);
        book.lineTo(ctr.x() + w * 1.2, ctr.y() + h * 0.8);
        book.quadTo(ctr.x() + w * 0.5, ctr.y() + h * 0.6, ctr.x(), ctr.y() + h);
        p.drawPath(book);
        return pm;
    }

    QString text = QString::fromUtf8(move_class_symbol(c));
    if (c == MoveClass::Excellent) text = QString::fromUtf8("\xE2\x9C\x93");
    QFont f;
    f.setBold(true);
    f.setPixelSize(int(size * (text.size() >= 2 ? 0.52 : 0.62)));
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(r, Qt::AlignCenter, text);
    return pm;
}

// ---------------------------------------------------------------- captured pieces strip

class CapturedStrip : public QWidget {
public:
    explicit CapturedStrip(QWidget* parent) : QWidget(parent) { setMinimumHeight(18); }
    void setPieces(const std::vector<Piece>& p) {
        pieces = p;
        update();
    }
    QSize sizeHint() const override { return {160, 20}; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        qreal s = height();
        qreal x = 0;
        PieceType prev = NO_PIECE_TYPE;
        for (Piece pc : pieces) {
            if (prev != NO_PIECE_TYPE && type_of(pc) != prev) x += s * 0.35;  // gap between groups
            BoardWidget::paintPiece(p, pc, QRectF(x, 0, s, s));
            x += s * 0.45;  // overlapping, like most sites do
            prev = type_of(pc);
        }
    }

private:
    std::vector<Piece> pieces;
};

// ---------------------------------------------------------------- player panel

PlayerPanel::PlayerPanel(QWidget* parent) : QWidget(parent) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(2);

    auto* row = new QHBoxLayout();
    row->setSpacing(8);
    avatarLabel = new QLabel(this);
    avatarLabel->setFixedSize(40, 40);
    row->addWidget(avatarLabel);

    auto* info = new QVBoxLayout();
    info->setSpacing(0);
    auto* nameRow = new QHBoxLayout();
    nameRow->setSpacing(6);
    nameLabel = new QLabel(this);
    QFont nf = nameLabel->font();
    nf.setBold(true);
    nf.setPointSizeF(nf.pointSizeF() * 1.1);
    nameLabel->setFont(nf);
    ratingLabel = new QLabel(this);
    ratingLabel->setStyleSheet("QLabel { color: #888; }");
    nameRow->addWidget(nameLabel);
    nameRow->addWidget(ratingLabel);
    nameRow->addStretch(1);
    info->addLayout(nameRow);

    auto* capRow = new QHBoxLayout();
    capRow->setSpacing(4);
    capturedWidget = new CapturedStrip(this);
    leadLabel = new QLabel(this);
    leadLabel->setStyleSheet("QLabel { color: #888; font-weight: bold; }");
    capRow->addWidget(capturedWidget);
    capRow->addWidget(leadLabel);
    capRow->addStretch(1);
    info->addLayout(capRow);
    row->addLayout(info, 1);

    clockLabel = new QLabel("--:--", this);
    QFont cf("Monospace");
    cf.setStyleHint(QFont::TypeWriter);
    cf.setPointSizeF(nf.pointSizeF() * 1.5);
    cf.setBold(true);
    clockLabel->setFont(cf);
    clockLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    clockLabel->setMinimumWidth(110);
    row->addWidget(clockLabel);
    outer->addLayout(row);

    bubble = new QLabel(this);
    bubble->setWordWrap(true);
    bubble->setStyleSheet(
        "QLabel { background: #fffbe6; color: #333; border: 1px solid #e0d38a; border-radius: 10px; "
        "padding: 5px 9px; }");
    bubble->hide();
    outer->addWidget(bubble);

    bubbleTimer = new QTimer(this);
    bubbleTimer->setSingleShot(true);
    connect(bubbleTimer, &QTimer::timeout, this, &PlayerPanel::clearSpeech);
    setClock("--:--", false, false, false);
}

void PlayerPanel::setPlayer(const QString& name, const QString& rating, const QPixmap& av) {
    nameLabel->setText(name);
    ratingLabel->setText(rating.isEmpty() ? QString() : "(" + rating + ")");
    avatarLabel->setPixmap(av);
}

void PlayerPanel::setCaptured(const std::vector<Piece>& pieces, int materialLead) {
    static_cast<CapturedStrip*>(capturedWidget)->setPieces(pieces);
    capturedWidget->setMinimumWidth(int(pieces.size() * 9 + 20));
    leadLabel->setText(materialLead > 0 ? QString("+%1").arg(materialLead) : QString());
}

void PlayerPanel::setClock(const QString& text, bool active, bool low, bool enabled) {
    clockLabel->setText(text);
    QString bg, fg;
    if (!enabled) {
        bg = "#2b2b2b";
        fg = "#9a9a9a";
    } else if (active) {
        bg = low ? "#a31515" : "#f0f0f0";
        fg = low ? "white" : "#111";
    } else {
        bg = "#3a3a3a";
        fg = "#cfcfcf";
    }
    clockLabel->setStyleSheet(
        QString("QLabel { background: %1; color: %2; padding: 3px 8px; border-radius: 4px; }").arg(bg, fg));
}

void PlayerPanel::setToMove(bool on) {
    avatarLabel->setStyleSheet(on ? "QLabel { border: 2px solid #81b64c; border-radius: 8px; }"
                                  : "QLabel { border: 2px solid transparent; }");
}

void PlayerPanel::say(const QString& text, int ms) {
    if (text.isEmpty()) return;
    bubble->setText(text);
    bubble->show();
    bubbleTimer->start(ms);
}

void PlayerPanel::clearSpeech() {
    bubble->hide();
    bubble->clear();
}

// ---------------------------------------------------------------- evaluation bar

EvalBar::EvalBar(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    setFixedWidth(26);
    anim = new QTimer(this);
    anim->setInterval(16);
    connect(anim, &QTimer::timeout, this, [this]() {
        double target = score >= VALUE_MATE_IN_MAX_PLY ? 100.0 : score <= -VALUE_MATE_IN_MAX_PLY ? 0.0 : win_percent(score);
        shown += (target - shown) * 0.2;
        if (std::abs(target - shown) < 0.1) {
            shown = target;
            anim->stop();
        }
        update();
    });
}

void EvalBar::setEval(Value whiteScore) {
    score = whiteScore;
    anim->start();
}

void EvalBar::setFlipped(bool f) {
    flipped = f;
    update();
}

void EvalBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r = rect().adjusted(1, 1, -1, -1);
    QPainterPath clip;
    clip.addRoundedRect(r, 3, 3);
    p.setClipPath(clip);
    p.fillRect(r, QColor(64, 61, 57));
    double whiteH = r.height() * shown / 100.0;
    QRectF w = flipped ? QRectF(r.left(), r.top(), r.width(), whiteH)
                       : QRectF(r.left(), r.bottom() - whiteH, r.width(), whiteH);
    p.fillRect(w, QColor(240, 240, 240));
    // Centre line and outline (the white part must stand out from light window backgrounds)
    p.setPen(QPen(QColor(200, 80, 60, 160), 1));
    p.drawLine(QPointF(r.left(), r.center().y()), QPointF(r.right(), r.center().y()));
    p.setClipping(false);
    p.setPen(QPen(QColor(64, 61, 57), 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 3, 3);

    QString text;
    if (score >= VALUE_MATE_IN_MAX_PLY) text = QString("M%1").arg((VALUE_MATE - score + 1) / 2);
    else if (score <= -VALUE_MATE_IN_MAX_PLY) text = QString("M%1").arg((VALUE_MATE + score) / 2);
    else text = QString::number(std::abs(score) / 100.0, 'f', std::abs(score) >= 1000 ? 0 : 1);
    bool whiteAhead = score >= 0;
    QFont f = font();
    f.setPixelSize(10);
    f.setBold(true);
    p.setFont(f);
    p.setPen(whiteAhead ? QColor(40, 40, 40) : QColor(230, 230, 230));
    bool atBottom = whiteAhead != flipped;
    QRectF tr = atBottom ? QRectF(r.left(), r.bottom() - 18, r.width(), 16) : QRectF(r.left(), r.top() + 2, r.width(), 16);
    p.drawText(tr, Qt::AlignCenter, text);
}

// ---------------------------------------------------------------- evaluation graph

EvalGraph::EvalGraph(QWidget* parent) : QWidget(parent) {
    setMouseTracking(false);
    setCursor(Qt::PointingHandCursor);
}

void EvalGraph::setReview(const GameReview* r) {
    review = r;
    update();
}

void EvalGraph::setCurrentPly(int ply) {
    current = ply;
    update();
}

int EvalGraph::plyAt(double x) const {
    if (!review || review->evals.size() < 2) return 0;
    int n = int(review->evals.size()) - 1;
    int ply = int(std::lround(x / qMax(1, width() - 1) * n));
    return qBound(0, ply, n);
}

static double eventX(QMouseEvent* e) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return e->position().x();
#else
    return e->localPos().x();
#endif
}

void EvalGraph::mousePressEvent(QMouseEvent* e) { emit plyClicked(plyAt(eventX(e))); }
void EvalGraph::mouseMoveEvent(QMouseEvent* e) {
    if (e->buttons() & Qt::LeftButton) emit plyClicked(plyAt(eventX(e)));
}

void EvalGraph::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r = rect();
    p.fillRect(r, QColor(64, 61, 57));
    if (!review || review->evals.size() < 2) {
        p.setPen(QColor(200, 200, 200));
        p.drawText(r, Qt::AlignCenter, tr("Evaluation graph"));
        return;
    }
    const auto& ev = review->evals;
    int n = int(ev.size()) - 1;
    auto xAt = [&](int i) { return r.left() + r.width() * i / double(n); };
    auto yAt = [&](Value v) {
        double w = v >= VALUE_MATE_IN_MAX_PLY ? 100.0 : v <= -VALUE_MATE_IN_MAX_PLY ? 0.0 : win_percent(v);
        return r.bottom() - r.height() * w / 100.0;
    };
    QPainterPath area;
    area.moveTo(r.left(), r.bottom());
    for (int i = 0; i <= n; ++i) area.lineTo(xAt(i), yAt(ev[size_t(i)]));
    area.lineTo(r.right(), r.bottom());
    area.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(240, 240, 240));
    p.drawPath(area);

    p.setPen(QPen(QColor(150, 150, 150, 120), 1, Qt::DashLine));
    p.drawLine(QPointF(r.left(), r.center().y()), QPointF(r.right(), r.center().y()));

    // Markers for big mistakes and great moves
    for (size_t i = 0; i < review->moves.size(); ++i) {
        MoveClass c = review->moves[i].cls;
        if (c != MoveClass::Blunder && c != MoveClass::Mistake && c != MoveClass::Miss && c != MoveClass::Brilliant &&
            c != MoveClass::Great && c != MoveClass::Inaccuracy)
            continue;
        QPointF pt(xAt(int(i) + 1), yAt(ev[i + 1]));
        p.setPen(QPen(Qt::white, 1));
        p.setBrush(classificationColor(c));
        p.drawEllipse(pt, 3.5, 3.5);
    }

    // Current position
    p.setPen(QPen(QColor(129, 182, 76), 2));
    double cx = xAt(qBound(0, current, n));
    p.drawLine(QPointF(cx, r.top()), QPointF(cx, r.bottom()));
}
