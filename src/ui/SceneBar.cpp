#include "ui/SceneBar.h"

#include "storage/Settings.h"
#include "ui/Theme.h"

#include <QAction>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabBar>
#include <QToolButton>

SceneBar::SceneBar(QAction *cycle, QWidget *parent)
    : QWidget(parent)
    , m_tabs(new QTabBar(this))
    , m_add(new QToolButton(this))
    , m_cycle(new QCheckBox(tr("Automatisch wechseln alle"), this))
    , m_interval(new QSpinBox(this))
    , m_countdown(new QLabel(this))
{
    setObjectName(QStringLiteral("sceneBar"));
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setElideMode(Qt::ElideNone);
    m_tabs->setFocusPolicy(Qt::NoFocus); // the arrow keys belong to the grid
    m_tabs->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tabs->setAccessibleName(tr("Szenen"));

    const QList<QToolButton *> arrows = m_tabs->findChildren<QToolButton *>();
    for (QToolButton *arrow : arrows) {
        const bool left = arrow->arrowType() == Qt::LeftArrow;
        arrow->setToolTip(left ? tr("Vorherige Szenen") : tr("Weitere Szenen"));
        arrow->setAccessibleName(arrow->toolTip());
    }

    m_add->setObjectName(QStringLiteral("addScene"));
    m_add->setIcon(Theme::icon(Theme::Glyph::Add));
    m_add->setToolTip(tr("Neue Szene"));
    m_add->setAccessibleName(m_add->toolTip());
    m_add->setFocusPolicy(Qt::NoFocus);

    m_cycle->setFocusPolicy(Qt::NoFocus);
    m_cycle->setToolTip(tr("Zeigt alle Szenen nacheinander (A)"));
    m_cycle->setChecked(cycle->isChecked());
    m_interval->setRange(Settings::minimumInterval, Settings::maximumInterval);
    m_interval->setSuffix(tr(" s"));
    m_interval->setKeyboardTracking(false);
    m_interval->setFocusPolicy(Qt::ClickFocus);
    m_interval->setAccessibleName(tr("Sekunden je Szene"));
    m_countdown->setObjectName(QStringLiteral("countdown"));
    m_countdown->setMinimumWidth(m_countdown->fontMetrics().horizontalAdvance(tr("angehalten")) + 8);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->addWidget(m_tabs);
    layout->addWidget(m_add);
    layout->addStretch(1);
    layout->addWidget(m_cycle);
    layout->addWidget(m_interval);
    layout->addWidget(m_countdown);

    connect(m_tabs, &QTabBar::currentChanged, this, &SceneBar::sceneChosen);
    connect(m_tabs, &QTabBar::tabMoved, this, &SceneBar::sceneMoved);
    connect(m_tabs, &QTabBar::tabBarDoubleClicked, this, [this](int index) {
        if (index >= 0 && m_editable)
            emit renameRequested(index);
    });
    connect(m_tabs, &QWidget::customContextMenuRequested, this, &SceneBar::showMenu);
    connect(m_add, &QToolButton::clicked, this, &SceneBar::addRequested);
    connect(m_cycle, &QCheckBox::toggled, cycle, &QAction::setChecked);
    connect(cycle, &QAction::toggled, m_cycle, &QCheckBox::setChecked);
    connect(m_interval, &QSpinBox::valueChanged, this, &SceneBar::intervalChanged);
    setEditable(true);
}

void SceneBar::setEditable(bool on)
{
    m_editable = on;
    m_tabs->setMovable(on);
    m_tabs->setToolTip(on ? tr("Klick: Szene zeigen, Doppelklick: umbenennen, Rechtsklick: mehr") : QString());
    for (QWidget *widget : std::initializer_list<QWidget *>{m_add, m_cycle, m_interval})
        widget->setVisible(on);
}

void SceneBar::setScenes(const QStringList &names, int current)
{
    const QSignalBlocker blocker(m_tabs);
    while (m_tabs->count() > names.size())
        m_tabs->removeTab(m_tabs->count() - 1);
    for (int i = 0; i < names.size(); ++i) {
        const QString text = QString(names.at(i)).replace(u'&', QStringLiteral("&&"));
        if (i < m_tabs->count())
            m_tabs->setTabText(i, text);
        else
            m_tabs->addTab(text);
    }
    m_tabs->setCurrentIndex(current);
    m_tabs->updateGeometry(); // filled before the first show, it would stay without height
    layout()->invalidate();
}

void SceneBar::setInterval(int seconds)
{
    const QSignalBlocker blocker(m_interval);
    m_interval->setValue(seconds);
}

void SceneBar::setCountdown(const QString &text)
{
    m_countdown->setText(text);
}

void SceneBar::showMenu(const QPoint &position)
{
    const int index = m_tabs->tabAt(position);
    if (index < 0 || !m_editable)
        return;
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    connect(menu->addAction(tr("Umbenennen …")), &QAction::triggered, this,
            [this, index] { emit renameRequested(index); });
    connect(menu->addAction(tr("Duplizieren")), &QAction::triggered, this,
            [this, index] { emit duplicateRequested(index); });
    menu->addSeparator();
    QAction *remove = menu->addAction(tr("Löschen …"));
    remove->setEnabled(m_tabs->count() > 1);
    connect(remove, &QAction::triggered, this, [this, index] { emit removeRequested(index); });
    menu->popup(m_tabs->mapToGlobal(position));
}
