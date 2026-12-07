#pragma once

#include <QDialog>
#include <QStringList>
#include <string>

class QListWidget;
class QLabel;
class QComboBox;
class QPushButton;
class QButtonGroup;
class QCheckBox;

// "Play vs Bots" screen: pick an opponent, your colour and a time control.
class BotSelectDialog : public QDialog {
    Q_OBJECT
public:
    enum ColorChoice { PlayWhite = 0, PlayRandom = 1, PlayBlack = 2 };

    BotSelectDialog(const QStringList& timeControls, const std::string& botId, int colorChoice, int timeControl,
                    bool assisted, QWidget* parent = nullptr);

    std::string selectedBot() const { return botId; }
    int colorChoice() const;
    int timeControl() const;
    bool assisted() const;

private:
    void showBot(const std::string& id);

    std::string botId;
    QListWidget* list;
    QLabel* bigAvatar;
    QLabel* nameLabel;
    QLabel* metaLabel;
    QLabel* taglineLabel;
    QLabel* bioLabel;
    QLabel* styleLabel;
    QButtonGroup* colorGroup;
    QComboBox* tcBox;
    QCheckBox* assistedBox;
    QPushButton* playButton;
};
