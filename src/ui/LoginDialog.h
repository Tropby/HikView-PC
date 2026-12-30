#pragma once

#include "core/Device.h"

#include <QDialog>

class QCheckBox;
class QLineEdit;
class QSpinBox;

class LoginDialog : public QDialog
{
    Q_OBJECT

public:
    // Without a host in the device the dialog also asks for the address.
    LoginDialog(const Device &device, bool isNew, const QString &user, bool remember,
                const QString &problem, QWidget *parent);

    Device device() const;
    Credentials credentials() const;
    bool remember() const;

private:
    Device m_device;
    QLineEdit *m_address = nullptr;
    QLineEdit *m_name = nullptr; // only for new devices
    QSpinBox *m_httpPort = nullptr;
    QSpinBox *m_rtspPort = nullptr;
    QCheckBox *m_https = nullptr;
    QLineEdit *m_user;
    QLineEdit *m_password;
    QCheckBox *m_remember;
};
