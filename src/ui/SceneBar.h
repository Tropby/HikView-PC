#pragma once

#include <QWidget>

class QAction;
class QCheckBox;
class QLabel;
class QSpinBox;
class QTabBar;
class QToolButton;

// Row above the grid: one tab per scene and the automatic change between them.
class SceneBar : public QWidget
{
    Q_OBJECT

public:
    // The check box and the action always have the same state.
    explicit SceneBar(QAction *cycle, QWidget *parent = nullptr);

    void setScenes(const QStringList &names, int current);
    void setInterval(int seconds);
    void setCountdown(const QString &text);
    // Otherwise the scenes can only be chosen.
    void setEditable(bool on);

signals:
    void sceneChosen(int index);
    void sceneMoved(int from, int to);
    void addRequested();
    void renameRequested(int index);
    void duplicateRequested(int index);
    void removeRequested(int index);
    void intervalChanged(int seconds);

private:
    void showMenu(const QPoint &position);

    bool m_editable = true;
    QTabBar *m_tabs;
    QToolButton *m_add;
    QCheckBox *m_cycle;
    QSpinBox *m_interval;
    QLabel *m_countdown;
};
