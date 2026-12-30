#pragma once

#include "core/Device.h"

#include <QDialog>

#include <functional>

class QCheckBox;
class QLineEdit;
class QSpinBox;

// Edits what HikView-PC knows about one of the user's devices: its name and how to reach it.
class DeviceDialog : public QDialog
{
    Q_OBJECT

public:
    // check returns what is wrong with the device as entered, or nothing.
    DeviceDialog(const Device &device, std::function<QString(const Device &)> check, QWidget *parent);

    Device device() const;

private:
    Device m_device;
    QLineEdit *m_name;
    QLineEdit *m_address;
    QSpinBox *m_httpPort;
    QSpinBox *m_rtspPort;
    QCheckBox *m_https;
};
