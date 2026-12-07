#pragma once

#include <QDialog>

#include "types.h"

// Lets the user pick the piece a pawn promotes to.
class PromotionDialog : public QDialog {
    Q_OBJECT
public:
    PromotionDialog(chess::Color color, QWidget* parent = nullptr);
    chess::PieceType selected() const { return choice; }

    // Convenience: shows the dialog, returns NO_PIECE_TYPE if cancelled
    static chess::PieceType ask(chess::Color color, QWidget* parent);

private:
    chess::PieceType choice = chess::QUEEN;
};
