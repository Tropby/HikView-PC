#pragma once

#include "storage/Backup.h"

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;

// Asks for the passphrase and saves a backup or restores one.
class BackupDialog : public QDialog
{
    Q_OBJECT

public:
    // Saves to a file that is chosen afterwards.
    explicit BackupDialog(QWidget *parent = nullptr);
    // Restores this one, which has been opened already.
    explicit BackupDialog(const Backup &backup, QWidget *parent = nullptr);

    // Without asking where to. Empty text: done, otherwise what went wrong.
    QString saveTo(const QString &file);

signals:
    void saved(const QString &file);
    void restored(); // the program has to start again

private:
    void build(const QString &explanation, const QString &action);
    void showProblem(const QString &text);
    void update();
    void save();
    void restore();

    Backup m_backup;
    bool m_restores = false;
    QLineEdit *m_passphrase = nullptr;
    QLineEdit *m_again = nullptr;
    QLabel *m_problem = nullptr;
    QPushButton *m_ok = nullptr;
};
