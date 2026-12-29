#include "ui/SettingsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(const Settings &settings, QWidget *parent)
    : QDialog(parent)
    , m_settings(settings)
    , m_design(new QComboBox(this))
    , m_fullScreen(new QCheckBox(tr("Im &Vollbild starten"), this))
    , m_devices(new QCheckBox(tr("&Geräteliste anzeigen"), this))
    , m_cycle(new QCheckBox(tr("Szenen &automatisch wechseln, alle"), this))
    , m_interval(new QSpinBox(this))
    , m_keepConnected(new QCheckBox(tr("Kameras aller Szenen &verbunden halten"), this))
{
    setWindowTitle(tr("Einstellungen"));
    setMinimumWidth(420);
    m_design->setObjectName(QStringLiteral("design"));
    m_design->addItem(tr("Wie Windows"), int(Settings::Design::System));
    m_design->addItem(tr("Hell"), int(Settings::Design::Light));
    m_design->addItem(tr("Dunkel"), int(Settings::Design::Dark));
    m_design->setCurrentIndex(m_design->findData(int(settings.design)));
    auto *designLabel = new QLabel(tr("&Design"), this);
    designLabel->setBuddy(m_design);
    m_fullScreen->setObjectName(QStringLiteral("startFullScreen"));
    m_fullScreen->setChecked(settings.startFullScreen);
    m_devices->setChecked(settings.showDevices);
    m_cycle->setChecked(settings.cycleScenes);
    m_interval->setRange(Settings::minimumInterval, Settings::maximumInterval);
    m_interval->setSuffix(tr(" s"));
    m_interval->setValue(settings.cycleInterval);
    m_keepConnected->setObjectName(QStringLiteral("keepConnected"));
    m_keepConnected->setChecked(settings.keepConnected);

    const auto hint = [this](const QString &text) {
        auto *label = new QLabel(text, this);
        label->setObjectName(QStringLiteral("hint"));
        label->setWordWrap(true);
        label->setIndent(24);
        return label;
    };
    auto *about = new QLabel(tr("HikView-PC %1\nGespeichert in %2")
                                 .arg(QCoreApplication::applicationVersion(),
                                      QFileInfo(Settings::defaultPath()).absolutePath()), this);
    about->setObjectName(QStringLiteral("hint"));
    about->setTextFormat(Qt::PlainText);
    about->setTextInteractionFlags(Qt::TextSelectableByMouse);
    about->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Übernehmen"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Abbrechen"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *design = new QHBoxLayout;
    design->addWidget(designLabel);
    design->addWidget(m_design, 1);
    auto *cycle = new QHBoxLayout;
    cycle->addWidget(m_cycle);
    cycle->addWidget(m_interval);
    cycle->addStretch(1);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 16);
    layout->setSpacing(10);
    layout->addLayout(design);
    layout->addWidget(m_fullScreen);
    layout->addWidget(hint(tr("Zeigt beim Programmstart sofort nur die Kameras. Esc oder F führt "
                              "zum Fenster zurück.")));
    layout->addWidget(m_devices);
    layout->addLayout(cycle);
    layout->addWidget(m_keepConnected);
    layout->addWidget(hint(tr("Die Bilder sind beim Szenenwechsel sofort da. Kostet mehr "
                              "Rechenleistung, Speicher und Netzwerk.")));
    layout->addSpacing(12);
    layout->addWidget(about);
    layout->addWidget(buttons);
}

Settings SettingsDialog::settings() const
{
    Settings result = m_settings;
    result.design = Settings::Design(m_design->currentData().toInt());
    result.startFullScreen = m_fullScreen->isChecked();
    result.showDevices = m_devices->isChecked();
    result.cycleScenes = m_cycle->isChecked();
    result.cycleInterval = m_interval->value();
    result.keepConnected = m_keepConnected->isChecked();
    return result;
}
