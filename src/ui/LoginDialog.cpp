#include "ui/LoginDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>

LoginDialog::LoginDialog(const Device &device, bool isNew, const QString &user, bool remember,
                         const QString &problem, QWidget *parent)
    : QDialog(parent)
    , m_device(device)
    , m_user(new QLineEdit(user, this))
    , m_password(new QLineEdit(this))
    , m_remember(new QCheckBox(tr("Passwort &speichern"), this))
{
    setWindowTitle(isNew ? tr("Gerät hinzufügen") : tr("Anmelden"));
    setMinimumWidth(360);
    m_password->setEchoMode(QLineEdit::Password);
    m_remember->setChecked(remember);
    m_remember->setToolTip(tr("Nötig, damit die Kameras beim nächsten Start von selbst erscheinen. "
                              "Das Passwort wird verschlüsselt und lässt sich nur mit diesem "
                              "Windows-Benutzerkonto lesen."));

    const auto label = [this](const QString &text) {
        auto *result = new QLabel(text, this);
        result->setTextFormat(Qt::PlainText);
        result->setWordWrap(true);
        return result;
    };
    auto *layout = new QFormLayout(this);
    layout->setContentsMargins(20, 20, 20, 16);
    layout->setSpacing(10);
    if (device.host.isEmpty()) {
        const auto port = [this](int value) {
            auto *box = new QSpinBox(this);
            box->setRange(1, 65535);
            box->setValue(value);
            return box;
        };
        m_address = new QLineEdit(this);
        m_address->setObjectName(QStringLiteral("address"));
        m_address->setPlaceholderText(tr("z. B. 192.168.1.64"));
        m_httpPort = port(device.httpPort);
        m_rtspPort = port(device.rtspPort);
        m_https = new QCheckBox(tr("Anmeldung über &HTTPS"), this);
        m_https->setObjectName(QStringLiteral("https"));
        m_https->setToolTip(tr("Nur nötig, wenn das Gerät kein HTTP mehr annimmt. Leitet es selbst auf "
                               "HTTPS um, geht das von allein."));
        connect(m_https, &QCheckBox::toggled, this, [this](bool on) {
            if (m_httpPort->value() == Device::usualHttpPort(!on))
                m_httpPort->setValue(Device::usualHttpPort(on));
        });
        connect(m_address, &QLineEdit::textChanged, this, [this](const QString &text) {
            if (text.trimmed().startsWith(QStringLiteral("https://"), Qt::CaseInsensitive))
                m_https->setChecked(true);
        });
        QWidget::setTabOrder({m_address, m_httpPort, m_https, m_rtspPort, m_user, m_password, m_remember});
        layout->addRow(tr("&Adresse"), m_address);
        layout->addRow(tr("&Web-Port"), m_httpPort);
        layout->addRow(QString(), m_https);
        layout->addRow(tr("&RTSP-Port"), m_rtspPort);
    } else {
        const QString name = device.displayName();
        layout->addRow(label(name == device.host
                                 ? name : name + QStringLiteral("  (") + device.host + u')'));
    }
    if (isNew) {
        m_name = new QLineEdit(device.name, this);
        m_name->setObjectName(QStringLiteral("name"));
        m_name->setPlaceholderText(tr("frei wählbar, z. B. Einfahrt"));
        layout->addRow(tr("&Name"), m_name);
        if (m_rtspPort)
            QWidget::setTabOrder(m_rtspPort, m_name);
        QWidget::setTabOrder({m_name, m_user, m_password, m_remember});
    }
    if (!problem.isEmpty()) {
        QLabel *message = label(problem);
        message->setObjectName(QStringLiteral("problem"));
        layout->addRow(message);
    }
    layout->addRow(tr("&Benutzer"), m_user);
    layout->addRow(tr("&Passwort"), m_password);
    layout->addRow(QString(), m_remember);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText(isNew ? tr("Hinzufügen") : tr("Anmelden"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Abbrechen"));
    layout->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    // An empty password would only waste one of the device's login attempts.
    const auto update = [this, ok] {
        ok->setEnabled((!m_address || Device::fromAddress(m_address->text()))
                       && !m_user->text().isEmpty() && !m_password->text().isEmpty());
    };
    connect(m_user, &QLineEdit::textChanged, this, update);
    connect(m_password, &QLineEdit::textChanged, this, update);
    if (m_address)
        connect(m_address, &QLineEdit::textChanged, this, update);
    update();
    (m_address ? m_address : user.isEmpty() ? m_user : m_password)->setFocus();
}

Device LoginDialog::device() const
{
    Device device = m_device;
    if (m_address) {
        device = Device::fromAddress(m_address->text()).value_or(Device{});
        if (device.httpPort == Device::usualHttpPort(device.https)) // none given in the address
            device.httpPort = quint16(m_httpPort->value());
        device.https = m_https->isChecked();
        device.rtspPort = quint16(m_rtspPort->value());
    }
    if (m_name)
        device.name = m_name->text().simplified();
    return device;
}

Credentials LoginDialog::credentials() const
{
    return {m_user->text(), m_password->text()};
}

bool LoginDialog::remember() const
{
    return m_remember->isChecked();
}
