#pragma once

#include <QByteArray>
#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;

// Asks for the password that keeps others from changing anything in the program.
class LockDialog : public QDialog
{
    Q_OBJECT

public:
    enum class Purpose { Lock, Unlock };
    static constexpr int minimumPassword = 4;

    // The lock is the one that exists already, see Settings::lock.
    LockDialog(Purpose purpose, const QByteArray &lock, QWidget *parent = nullptr);

    QByteArray lock() const { return m_lock; } // a new one if there is a new password
    void accept() override;

private:
    void update();
    void showProblem(const QString &text);

    Purpose m_purpose;
    QByteArray m_lock;
    QLineEdit *m_password;
    QLineEdit *m_again = nullptr;
    QLabel *m_problem;
    QPushButton *m_ok;
};
