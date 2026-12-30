#include "ui/SettingsDialog.h"

#include "ui/UpdateCheck.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {

QIcon swatch(const QColor &color)
{
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(2, 2, 28, 28);
    return QIcon(pixmap);
}

} // namespace

SettingsDialog::SettingsDialog(const Settings &settings, QWidget *parent)
    : QDialog(parent)
    , m_settings(settings)
    , m_design(new QComboBox(this))
    , m_accent(new QComboBox(this))
    , m_language(new QComboBox(this))
    , m_fullScreen(new QCheckBox(tr("Im &Vollbild starten"), this))
    , m_devices(new QCheckBox(tr("&Geräteliste anzeigen"), this))
    , m_ptz(new QCheckBox(tr("Steuerung für schwenkbare Kameras (&PTZ) anzeigen"), this))
    , m_motion(new QCheckBox(tr("Bewegung im Livebild &markieren"), this))
    , m_cycle(new QCheckBox(tr("Szenen &automatisch wechseln, alle"), this))
    , m_interval(new QSpinBox(this))
    , m_keepConnected(new QCheckBox(tr("Kameras aller Szenen &verbunden halten"), this))
    , m_keepAwake(new QCheckBox(tr("&Bildschirm anlassen, solange Video zu sehen ist"), this))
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
    m_accent->setObjectName(QStringLiteral("accent"));
    for (const auto &[name, color] : std::initializer_list<std::pair<QString, QString>>{
             {tr("Rot"), Settings::defaultAccent()}, {tr("Orange"), "#e8710a"},
             {tr("Gelb"), "#f2b705"}, {tr("Grün"), "#1f9d55"}, {tr("Türkis"), "#0f9b9b"},
             {tr("Blau"), "#2f6fde"}, {tr("Violett"), "#7c4ddb"}, {tr("Rosa"), "#d6409f"}})
        m_accent->addItem(swatch(color), name, color);
    m_accent->addItem(tr("Andere Farbe …"));
    selectAccent(settings.accent);
    connect(m_accent, &QComboBox::activated, this, &SettingsDialog::chooseAccent);
    auto *accentLabel = new QLabel(tr("A&kzentfarbe"), this);
    accentLabel->setBuddy(m_accent);
    m_language->setObjectName(QStringLiteral("language"));
    m_language->addItem(tr("Wie Windows"), int(Settings::Language::System));
    m_language->addItem(QStringLiteral("Deutsch"), int(Settings::Language::German));
    m_language->addItem(QStringLiteral("English"), int(Settings::Language::English));
    m_language->setCurrentIndex(m_language->findData(int(settings.language)));
    auto *languageLabel = new QLabel(tr("&Sprache"), this);
    languageLabel->setBuddy(m_language);
    m_fullScreen->setObjectName(QStringLiteral("startFullScreen"));
    m_fullScreen->setChecked(settings.startFullScreen);
    m_devices->setChecked(settings.showDevices);
    m_ptz->setObjectName(QStringLiteral("showPtz"));
    m_ptz->setChecked(settings.showPtz);
    m_motion->setObjectName(QStringLiteral("showMotion"));
    m_motion->setChecked(settings.showMotion);
    m_cycle->setChecked(settings.cycleScenes);
    m_interval->setRange(Settings::minimumInterval, Settings::maximumInterval);
    m_interval->setSuffix(tr(" s"));
    m_interval->setValue(settings.cycleInterval);
    m_keepConnected->setObjectName(QStringLiteral("keepConnected"));
    m_keepConnected->setChecked(settings.keepConnected);
    m_keepAwake->setObjectName(QStringLiteral("keepAwake"));
    m_keepAwake->setChecked(settings.keepAwake);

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

    // Only looked for here, never when the program starts.
    auto *update = new QLabel(tr("Sucht nach einer neuen Version …"), this);
    update->setObjectName(QStringLiteral("hint"));
    update->setAccessibleName(tr("Neue Version"));
    update->setTextInteractionFlags(Qt::TextBrowserInteraction);
    update->setOpenExternalLinks(true);
    auto *check = new UpdateCheck(this);
    connect(check, &UpdateCheck::finished, update, [update](const QVersionNumber &latest) {
        const auto own = QVersionNumber::fromString(QCoreApplication::applicationVersion());
        if (latest.isNull())
            update->setText(tr("Es ließ sich nicht feststellen, ob es eine neue Version gibt."));
        else if (latest > own)
            update->setText(QStringLiteral("<a href=\"%1\">%2</a>")
                                .arg(UpdateCheck::page(latest).toString(),
                                     tr("Version %1 ist verfügbar").arg(latest.toString())));
        else
            update->setText(tr("Das ist die neueste Version."));
    });
    check->start();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Übernehmen"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Abbrechen"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *design = new QFormLayout;
    design->setHorizontalSpacing(16);
    design->addRow(designLabel, m_design);
    design->addRow(accentLabel, m_accent);
    design->addRow(languageLabel, m_language);
    auto *restart = hint(tr("Die neue Sprache gilt ab dem nächsten Programmstart."));
    restart->setIndent(0);
    restart->hide();
    design->addRow(QString(), restart);
    connect(m_language, &QComboBox::currentIndexChanged, restart, [this, restart] {
        restart->setVisible(m_language->currentData().toInt() != int(m_settings.language));
    });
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
    layout->addWidget(m_ptz);
    layout->addWidget(m_motion);
    layout->addWidget(hint(tr("Nur bei Kameras und Rekordern, die Bewegungen melden.")));
    layout->addLayout(cycle);
    layout->addWidget(m_keepAwake);
    layout->addWidget(m_keepConnected);
    layout->addWidget(hint(tr("Die Bilder sind beim Szenenwechsel sofort da. Kostet mehr "
                              "Rechenleistung, Speicher und Netzwerk.")));
    layout->addSpacing(12);
    auto *backup = new QPushButton(tr("S&ichern …"), this);
    backup->setObjectName(QStringLiteral("backup"));
    backup->setToolTip(tr("Geräte, Szenen und Einstellungen in einer Datei speichern"));
    auto *restore = new QPushButton(tr("&Wiederherstellen …"), this);
    restore->setObjectName(QStringLiteral("restore"));
    restore->setToolTip(tr("Eine Sicherung übernehmen, auch von einem anderen PC"));
    auto *lock = new QPushButton(tr("Spe&rren …"), this);
    lock->setObjectName(QStringLiteral("lock"));
    lock->setToolTip(tr("Nur noch zusehen lassen, Änderungen nur mit Passwort"));
    for (QPushButton *button : {backup, restore, lock})
        button->setAutoDefault(false);
    connect(backup, &QPushButton::clicked, this, &SettingsDialog::backupRequested);
    connect(restore, &QPushButton::clicked, this, &SettingsDialog::restoreRequested);
    connect(lock, &QPushButton::clicked, this, &SettingsDialog::lockRequested);
    auto *files = new QHBoxLayout;
    files->addWidget(backup);
    files->addWidget(restore);
    files->addWidget(lock);
    files->addStretch(1);
    layout->addLayout(files);
    layout->addSpacing(4);
    layout->addWidget(about);
    layout->addWidget(update);
    layout->addWidget(buttons);
}

Settings SettingsDialog::settings() const
{
    Settings result = m_settings;
    result.design = Settings::Design(m_design->currentData().toInt());
    result.language = Settings::Language(m_language->currentData().toInt());
    result.accent = m_accent->currentData().toString();
    result.startFullScreen = m_fullScreen->isChecked();
    result.showDevices = m_devices->isChecked();
    result.showPtz = m_ptz->isChecked();
    result.showMotion = m_motion->isChecked();
    result.cycleScenes = m_cycle->isChecked();
    result.cycleInterval = m_interval->value();
    result.keepConnected = m_keepConnected->isChecked();
    result.keepAwake = m_keepAwake->isChecked();
    return result;
}

// Colours that are not in the list get an entry of their own before the last one.
void SettingsDialog::selectAccent(const QString &color)
{
    int index = m_accent->findData(color);
    if (index < 0) {
        index = m_accent->count() - 1;
        m_accent->insertItem(index, swatch(color), color, color);
    }
    m_accent->setCurrentIndex(index);
    m_lastAccent = index;
}

void SettingsDialog::chooseAccent(int index)
{
    if (index != m_accent->count() - 1) {
        m_lastAccent = index;
        return;
    }
    m_accent->setCurrentIndex(m_lastAccent);
    const QColor color = QColorDialog::getColor(m_accent->currentData().toString(), this,
                                                tr("Akzentfarbe wählen"));
    if (color.isValid())
        selectAccent(color.name());
}
