#include "ui/BackupDialog.h"

#include <QDate>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>

BackupDialog::BackupDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Sichern"));
    build(tr("Gesichert werden Geräte, Szenen und Einstellungen in einer Datei.\n\n"
             "Passwörter kommen nur mit, wenn hier ein Kennwort steht. Sie werden damit verschlüsselt. "
             "Ohne das Kennwort lassen sie sich nicht wiederherstellen."),
          tr("Sichern …"));
}

BackupDialog::BackupDialog(const Backup &backup, QWidget *parent)
    : QDialog(parent), m_backup(backup), m_restores(true)
{
    setWindowTitle(tr("Wiederherstellen"));
    QString text = tr("Inhalt der Sicherung: %1 Gerät(e), %2 Szene(n). Sie ersetzt alle jetzigen Geräte, "
                      "Szenen und Einstellungen. Danach startet das Programm neu.")
                       .arg(backup.deviceCount()).arg(backup.sceneCount());
    text += QStringLiteral("\n\n")
        + (backup.hasPasswords()
               ? tr("Für die Passwörter bitte das Kennwort der Sicherung eingeben. Bleibt es leer, fragt "
                    "das Programm später nach den Anmeldedaten.")
               : tr("Passwörter sind nicht enthalten. Das Programm fragt später nach den Anmeldedaten."));
    build(text, tr("Wiederherstellen"));
}

void BackupDialog::build(const QString &explanation, const QString &action)
{
    setMinimumWidth(440);
    auto *layout = new QFormLayout(this);
    layout->setContentsMargins(20, 20, 20, 16);
    layout->setHorizontalSpacing(16);
    layout->setVerticalSpacing(10);
    auto *text = new QLabel(explanation, this);
    text->setWordWrap(true);
    text->setTextFormat(Qt::PlainText);
    layout->addRow(text);
    const auto field = [this](const QString &name) {
        auto *edit = new QLineEdit(this);
        edit->setObjectName(name);
        edit->setEchoMode(QLineEdit::Password);
        connect(edit, &QLineEdit::textChanged, this, &BackupDialog::update);
        return edit;
    };
    m_passphrase = field(QStringLiteral("passphrase"));
    layout->addRow(tr("&Kennwort"), m_passphrase);
    if (m_restores) {
        layout->setRowVisible(m_passphrase, m_backup.hasPasswords());
    } else {
        m_passphrase->setPlaceholderText(tr("leer: ohne Passwörter"));
        m_again = field(QStringLiteral("again"));
        layout->addRow(tr("&Wiederholen"), m_again);
    }
    m_problem = new QLabel(this);
    m_problem->setObjectName(QStringLiteral("problem"));
    m_problem->setWordWrap(true);
    m_problem->hide();
    layout->addRow(m_problem);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setText(action);
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Abbrechen"));
    layout->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, m_restores ? &BackupDialog::restore : &BackupDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void BackupDialog::showProblem(const QString &text)
{
    m_problem->setText(text);
    m_problem->setVisible(!text.isEmpty());
}

void BackupDialog::update()
{
    showProblem({});
    if (m_restores)
        return;
    const QString passphrase = m_passphrase->text();
    m_ok->setEnabled(passphrase == m_again->text()
                     && (passphrase.isEmpty() || passphrase.size() >= Backup::minimumPassphrase));
    if (!passphrase.isEmpty() && passphrase.size() < Backup::minimumPassphrase)
        showProblem(tr("Das Kennwort braucht mindestens %1 Zeichen.").arg(Backup::minimumPassphrase));
    else if (!m_again->text().isEmpty() && passphrase != m_again->text())
        showProblem(tr("Die beiden Kennwörter sind verschieden."));
}

QString BackupDialog::saveTo(const QString &file)
{
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const Backup::Result result = Backup::save(file, m_passphrase->text());
    QGuiApplication::restoreOverrideCursor();
    switch (result) {
    case Backup::Result::Ok: return {};
    case Backup::Result::NotReadable: return tr("Die gespeicherten Geräte sind nicht lesbar.");
    default: return tr("Die Datei konnte nicht geschrieben werden.");
    }
}

void BackupDialog::save()
{
    const QString name = QStringLiteral("HikView-PC %1.hikview")
                             .arg(QDate::currentDate().toString(Qt::ISODate));
    const QDir folder(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    const QString file = QFileDialog::getSaveFileName(this, tr("Sicherung speichern"), folder.filePath(name),
                                                      tr("Sicherung (*.hikview)"));
    if (file.isEmpty())
        return;
    const QString problem = saveTo(file);
    if (!problem.isEmpty())
        return showProblem(problem);
    emit saved(file);
    accept();
}

void BackupDialog::restore()
{
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const Backup::Result result = m_backup.restore(m_passphrase->text());
    QGuiApplication::restoreOverrideCursor();
    if (result == Backup::Result::WrongPassphrase) {
        showProblem(tr("Das Kennwort stimmt nicht."));
        m_passphrase->selectAll();
        m_passphrase->setFocus();
    } else if (result != Backup::Result::Ok) {
        showProblem(tr("Die Sicherung konnte nicht übernommen werden. Es wurde nichts geändert."));
    } else {
        accept();
        emit restored();
    }
}
