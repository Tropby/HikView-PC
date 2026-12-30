#include "ui/LockDialog.h"

#include "storage/Secret.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

LockDialog::LockDialog(Purpose purpose, const QByteArray &lock, QWidget *parent)
    : QDialog(parent)
    , m_purpose(purpose)
    , m_lock(lock)
    , m_password(new QLineEdit(this))
    , m_problem(new QLabel(this))
{
    const bool locks = purpose == Purpose::Lock;
    setWindowTitle(locks ? tr("Sperren") : tr("Entsperren"));
    setMinimumWidth(420);
    auto *text = new QLabel(
        locks ? tr("Danach lässt sich im Programm nur noch zusehen: Livebilder, Szenen und Aufnahmen. "
                   "Kameras schwenken geht weiterhin. Geräte, Szenen und Einstellungen ändern geht erst "
                   "wieder nach Eingabe des Passworts. Das gilt auch nach einem Neustart.")
              : tr("Das Programm ist gesperrt. Zum Ändern bitte das Passwort eingeben."), this);
    text->setWordWrap(true);
    auto *layout = new QFormLayout(this);
    layout->setContentsMargins(20, 20, 20, 16);
    layout->setHorizontalSpacing(16);
    layout->setVerticalSpacing(10);
    layout->addRow(text);
    m_password->setObjectName(QStringLiteral("password"));
    m_password->setEchoMode(QLineEdit::Password);
    layout->addRow(tr("&Passwort"), m_password);
    if (locks) {
        if (!lock.isEmpty())
            m_password->setPlaceholderText(tr("leer: wie beim letzten Mal"));
        m_again = new QLineEdit(this);
        m_again->setObjectName(QStringLiteral("again"));
        m_again->setEchoMode(QLineEdit::Password);
        layout->addRow(tr("&Wiederholen"), m_again);
        connect(m_again, &QLineEdit::textChanged, this, &LockDialog::update);
    }
    connect(m_password, &QLineEdit::textChanged, this, &LockDialog::update);
    m_problem->setObjectName(QStringLiteral("problem"));
    m_problem->setWordWrap(true);
    layout->addRow(m_problem);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setText(windowTitle());
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Abbrechen"));
    layout->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &LockDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    update();
    resize(minimumWidth(), layout->heightForWidth(minimumWidth()));
    m_password->setFocus();
}

void LockDialog::showProblem(const QString &text)
{
    m_problem->setText(text);
    m_problem->setVisible(!text.isEmpty());
}

void LockDialog::update()
{
    showProblem({});
    const QString password = m_password->text();
    if (m_purpose == Purpose::Unlock) {
        m_ok->setEnabled(!password.isEmpty());
        return;
    }
    const bool same = password == m_again->text();
    m_ok->setEnabled(same && (password.isEmpty() ? !m_lock.isEmpty() : password.size() >= minimumPassword));
    if (!password.isEmpty() && password.size() < minimumPassword)
        showProblem(tr("Das Passwort braucht mindestens %1 Zeichen.").arg(minimumPassword));
    else if (!m_again->text().isEmpty() && !same)
        showProblem(tr("Die beiden Passwörter sind verschieden."));
}

void LockDialog::accept()
{
    if (!m_ok->isEnabled())
        return;
    const QString password = m_password->text();
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    bool done = true;
    if (m_purpose == Purpose::Unlock) {
        done = Secret::unseal(m_lock, password).has_value();
    } else if (!password.isEmpty()) {
        const auto lock = Secret::seal("HikView-PC", password);
        done = lock.has_value();
        m_lock = lock.value_or(m_lock);
    }
    QGuiApplication::restoreOverrideCursor();
    if (done)
        return QDialog::accept();
    showProblem(m_purpose == Purpose::Unlock ? tr("Das Passwort stimmt nicht.")
                                             : tr("Das Passwort konnte nicht gespeichert werden."));
    m_password->selectAll();
    m_password->setFocus();
}
