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

signals:
    void backupRequested();
    void restoreRequested();
    void lockRequested();

private:
    void chooseAccent(int index);
    void selectAccent(const QString &color);

    Settings m_settings;
    QComboBox *m_design;
    QComboBox *m_accent;
    QComboBox *m_language;
    int m_lastAccent = 0;
    QCheckBox *m_fullScreen;
    QCheckBox *m_devices;
    QCheckBox *m_ptz;
    QCheckBox *m_motion;
    QCheckBox *m_cycle;
    QSpinBox *m_interval;
    QCheckBox *m_keepConnected;
    QCheckBox *m_keepAwake;
};
