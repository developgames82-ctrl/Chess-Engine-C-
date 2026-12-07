#include "promotiondialog.h"

#include <QHBoxLayout>
#include <QToolButton>

#include "boardwidget.h"

using namespace chess;

PromotionDialog::PromotionDialog(Color color, QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Promote pawn to"));
    setModal(true);
    auto* layout = new QHBoxLayout(this);
    const PieceType types[] = {QUEEN, ROOK, BISHOP, KNIGHT};
    const char* names[] = {"Queen", "Rook", "Bishop", "Knight"};
    for (int i = 0; i < 4; ++i) {
        auto* btn = new QToolButton(this);
        btn->setIcon(BoardWidget::pieceIcon(make_piece(color, types[i]), 64));
        btn->setIconSize(QSize(64, 64));
        btn->setToolTip(tr(names[i]));
        btn->setAutoRaise(true);
        PieceType pt = types[i];
        connect(btn, &QToolButton::clicked, this, [this, pt]() {
            choice = pt;
            accept();
        });
        layout->addWidget(btn);
    }
}

PieceType PromotionDialog::ask(Color color, QWidget* parent) {
    PromotionDialog dlg(color, parent);
    if (dlg.exec() == QDialog::Accepted) return dlg.selected();
    return NO_PIECE_TYPE;
}
