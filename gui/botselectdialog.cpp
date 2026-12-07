#include "botselectdialog.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include "bot.h"
#include "boardwidget.h"
#include "widgets.h"

using namespace chess;

namespace {

QString styleSummary(const BotStyle& s) {
    QStringList tags;
    if (s.aggression >= 20) tags << QObject::tr("Aggressive");
    if (s.aggression <= -10) tags << QObject::tr("Peaceful");
    if (s.greed >= 20) tags << QObject::tr("Materialistic");
    if (s.greed < 0) tags << QObject::tr("Gambiteer");
    if (s.caution >= 20) tags << QObject::tr("Cautious");
    if (s.caution <= -10) tags << QObject::tr("Reckless");
    if (s.queenLove >= 30) tags << QObject::tr("Queen lover");
    if (s.pawnLove >= 20) tags << QObject::tr("Pawn pusher");
    if (s.tradeLove >= 20) tags << QObject::tr("Likes trades");
    if (s.tradeLove <= -10) tags << QObject::tr("Avoids trades");
    if (s.kingWalk >= 30) tags << QObject::tr("Adventurous king");
    if (tags.isEmpty()) tags << QObject::tr("Balanced");
    return tags.join(QString::fromUtf8("  ·  "));
}

}  // namespace

BotSelectDialog::BotSelectDialog(const QStringList& timeControls, const std::string& initialBot, int color,
                                 int timeControl, bool assisted, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(tr("Play vs Bots"));
    resize(820, 560);

    auto* root = new QHBoxLayout(this);

    // ---- bot list, grouped by category
    list = new QListWidget(this);
    list->setIconSize(QSize(44, 44));
    list->setMinimumWidth(320);
    list->setSpacing(1);
    list->setStyleSheet("QListWidget::item { padding: 3px; }");
    BotCategory lastCat = BotCategory(-1);
    QListWidgetItem* initialItem = nullptr;
    for (const auto& b : all_bots()) {
        if (b.category != lastCat) {
            auto* header = new QListWidgetItem(QString(category_name(b.category)).toUpper());
            QFont f = header->font();
            f.setBold(true);
            f.setPointSizeF(f.pointSizeF() * 0.9);
            header->setFont(f);
            header->setFlags(Qt::NoItemFlags);
            header->setForeground(QColor(130, 130, 130));
            list->addItem(header);
            lastCat = b.category;
        }
        auto* item = new QListWidgetItem(QIcon(avatar::forBot(b, 44)),
                                         QString("%1  (%2)\n%3")
                                             .arg(QString::fromStdString(b.name))
                                             .arg(b.elo)
                                             .arg(QString::fromStdString(b.tagline)));
        item->setData(Qt::UserRole, QString::fromStdString(b.id));
        item->setToolTip(QString::fromStdString(b.bio));
        list->addItem(item);
        if (b.id == initialBot) initialItem = item;
    }
    root->addWidget(list, 1);

    // ---- details
    auto* detail = new QWidget(this);
    auto* dl = new QVBoxLayout(detail);
    dl->setContentsMargins(12, 6, 6, 6);
    bigAvatar = new QLabel(detail);
    bigAvatar->setAlignment(Qt::AlignCenter);
    nameLabel = new QLabel(detail);
    nameLabel->setAlignment(Qt::AlignCenter);
    QFont nf = nameLabel->font();
    nf.setBold(true);
    nf.setPointSizeF(nf.pointSizeF() * 1.8);
    nameLabel->setFont(nf);
    metaLabel = new QLabel(detail);
    metaLabel->setAlignment(Qt::AlignCenter);
    metaLabel->setStyleSheet("QLabel { color: #888; }");
    taglineLabel = new QLabel(detail);
    taglineLabel->setAlignment(Qt::AlignCenter);
    taglineLabel->setWordWrap(true);
    QFont tf = taglineLabel->font();
    tf.setItalic(true);
    taglineLabel->setFont(tf);
    bioLabel = new QLabel(detail);
    bioLabel->setWordWrap(true);
    bioLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    styleLabel = new QLabel(detail);
    styleLabel->setAlignment(Qt::AlignCenter);
    styleLabel->setWordWrap(true);
    styleLabel->setStyleSheet("QLabel { color: #5d8a2f; font-weight: bold; }");

    dl->addWidget(bigAvatar);
    dl->addWidget(nameLabel);
    dl->addWidget(metaLabel);
    dl->addWidget(taglineLabel);
    dl->addSpacing(6);
    dl->addWidget(styleLabel);
    dl->addSpacing(6);
    dl->addWidget(bioLabel, 1);

    // Colour choice with piece icons
    auto* colorRow = new QHBoxLayout();
    colorGroup = new QButtonGroup(this);
    const char* colorNames[] = {QT_TR_NOOP("White"), QT_TR_NOOP("Random"), QT_TR_NOOP("Black")};
    for (int i = 0; i < 3; ++i) {
        auto* b = new QPushButton(tr(colorNames[i]), detail);
        b->setCheckable(true);
        b->setMinimumHeight(40);
        if (i == 0) b->setIcon(BoardWidget::pieceIcon(W_KING, 32));
        if (i == 2) b->setIcon(BoardWidget::pieceIcon(B_KING, 32));
        if (i == 1) {
            QPixmap pm(32, 32);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            p.setClipRect(0, 0, 16, 32);
            BoardWidget::paintPiece(p, W_KING, QRectF(0, 0, 32, 32));
            p.setClipRect(16, 0, 16, 32);
            BoardWidget::paintPiece(p, B_KING, QRectF(0, 0, 32, 32));
            p.end();
            b->setIcon(QIcon(pm));
        }
        b->setIconSize(QSize(26, 26));
        colorGroup->addButton(b, i);
        colorRow->addWidget(b);
    }
    if (auto* b = colorGroup->button(qBound(0, color, 2))) b->setChecked(true);
    dl->addLayout(colorRow);

    auto* tcRow = new QHBoxLayout();
    tcRow->addWidget(new QLabel(tr("Time control:"), detail));
    tcBox = new QComboBox(detail);
    tcBox->addItems(timeControls);
    tcBox->setCurrentIndex(qBound(0, timeControl, timeControls.size() - 1));
    tcRow->addWidget(tcBox, 1);
    dl->addLayout(tcRow);

    assistedBox = new QCheckBox(tr("Assisted mode (hints, takebacks and evaluation bar; unrated)"), detail);
    assistedBox->setChecked(assisted);
    dl->addWidget(assistedBox);

    auto* btnRow = new QHBoxLayout();
    auto* cancel = new QPushButton(tr("Cancel"), detail);
    playButton = new QPushButton(tr("Play"), detail);
    playButton->setDefault(true);
    playButton->setMinimumHeight(44);
    playButton->setStyleSheet(
        "QPushButton { background: #81b64c; color: white; font-weight: bold; font-size: 16px; border-radius: 6px; "
        "padding: 6px 24px; } QPushButton:hover { background: #a3d160; }");
    btnRow->addWidget(cancel);
    btnRow->addWidget(playButton, 1);
    dl->addLayout(btnRow);
    root->addWidget(detail, 1);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(playButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* cur) {
        if (cur && cur->data(Qt::UserRole).isValid()) showBot(cur->data(Qt::UserRole).toString().toStdString());
    });
    connect(list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) {
        if (it && it->data(Qt::UserRole).isValid()) accept();
    });

    if (!initialItem)
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->data(Qt::UserRole).isValid()) {
                initialItem = list->item(i);
                break;
            }
    list->setCurrentItem(initialItem);
    list->scrollToItem(initialItem, QAbstractItemView::PositionAtCenter);
}

void BotSelectDialog::showBot(const std::string& id) {
    const BotProfile* b = find_bot(id);
    if (!b) return;
    botId = id;
    bigAvatar->setPixmap(avatar::forBot(*b, 120));
    nameLabel->setText(QString::fromStdString(b->name));
    metaLabel->setText(tr("Rating %1  ·  %2  ·  %3")
                           .arg(b->elo)
                           .arg(tr(category_name(b->category)), QString::fromStdString(b->country)));
    taglineLabel->setText(QString::fromStdString(b->tagline));
    bioLabel->setText(QString::fromStdString(b->bio));
    styleLabel->setText(styleSummary(b->style));
    playButton->setText(tr("Play %1").arg(QString::fromStdString(b->name)));
}

int BotSelectDialog::colorChoice() const { return qMax(0, colorGroup->checkedId()); }
int BotSelectDialog::timeControl() const { return tcBox->currentIndex(); }
bool BotSelectDialog::assisted() const { return assistedBox->isChecked(); }
