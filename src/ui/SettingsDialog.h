#pragma once

#include "storage/Settings.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QSpinBox;

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(const Settings &settings, QWidget *parent = nullptr);

    Settings settings() const;

private:
    Settings m_settings;
    QComboBox *m_design;
    QCheckBox *m_fullScreen;
    QCheckBox *m_devices;
    QCheckBox *m_cycle;
    QSpinBox *m_interval;
    QCheckBox *m_keepConnected;
};
