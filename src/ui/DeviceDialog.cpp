#include "ui/DeviceDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>

DeviceDialog::DeviceDialog(const Device &device, std::function<QString(const Device &)> check,
                           QWidget *parent)
    : QDialog(parent)
    , m_device(device)
    , m_name(new QLineEdit(device.name, this))
    , m_address(new QLineEdit(device.host.contains(u':') ? u'[' + device.host + u']' : device.host, this))
    , m_httpPort(new QSpinBox(this))
    , m_rtspPort(new QSpinBox(this))
    , m_https(new QCheckBox(tr("Anmeldung über &HTTPS"), this))
{
    setWindowTitle(tr("Gerät bearbeiten"));
    setMinimumWidth(360);
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setPlaceholderText(device.title.isEmpty() ? device.host : device.title);
    m_address->setObjectName(QStringLiteral("address"));
    m_httpPort->setObjectName(QStringLiteral("httpPort"));
    m_rtspPort->setObjectName(QStringLiteral("rtspPort"));
    for (QSpinBox *port : {m_httpPort, m_rtspPort})
        port->setRange(1, 65535);
    m_httpPort->setValue(device.httpPort);
    m_rtspPort->setValue(device.rtspPort);
    m_https->setObjectName(QStringLiteral("https"));
    m_https->setChecked(device.https);
    connect(m_https, &QCheckBox::toggled, this, [this](bool on) {
        if (m_httpPort->value() == Device::usualHttpPort(!on))
            m_httpPort->setValue(Device::usualHttpPort(on));
    });

    auto *hint = new QLabel(tr("Gilt nur in HikView-PC. Am Gerät selbst ändert sich nichts."), this);
    hint->setObjectName(QStringLiteral("status"));
    auto *problem = new QLabel(this);
    problem->setObjectName(QStringLiteral("problem"));
    problem->setTextFormat(Qt::PlainText);
    for (QLabel *label : {hint, problem})
        label->setWordWrap(true);
    problem->hide();

    auto *layout = new QFormLayout(this);
    layout->setContentsMargins(20, 20, 20, 16);
    layout->setSpacing(10);
    layout->addRow(tr("&Name"), m_name);
    layout->addRow(tr("&Adresse"), m_address);
    layout->addRow(tr("&Web-Port"), m_httpPort);
    layout->addRow(QString(), m_https);
    layout->addRow(tr("&RTSP-Port"), m_rtspPort);
    layout->addRow(hint);
    layout->addRow(problem);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText(tr("Übernehmen"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Abbrechen"));
    layout->addRow(buttons);
    connect(m_address, &QLineEdit::textChanged, this, [this, ok, problem] {
        ok->setEnabled(Device::fromAddress(m_address->text()).has_value());
        problem->hide();
        if (m_address->text().trimmed().startsWith(QStringLiteral("https://"), Qt::CaseInsensitive))
            m_https->setChecked(true);
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this, problem, check = std::move(check)] {
        const QString text = check(this->device());
        problem->setText(text);
        problem->setVisible(!text.isEmpty());
        if (text.isEmpty())
            accept();
    });
    m_name->setFocus();
    m_name->selectAll();
}

Device DeviceDialog::device() const
{
    Device device = m_device;
    device.name = m_name->text().simplified();
    if (const auto entered = Device::fromAddress(m_address->text())) {
        device.host = entered->host;
        // A port in the address counts more than the field.
        device.httpPort = entered->httpPort != Device::usualHttpPort(entered->https)
            ? entered->httpPort : quint16(m_httpPort->value());
    }
    device.https = m_https->isChecked();
    // What was confirmed for one address says nothing about another.
    if (!device.https || device.host != m_device.host)
        device.certificate.clear();
    device.rtspPort = quint16(m_rtspPort->value());
    return device;
}
