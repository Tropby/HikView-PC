#pragma once

#include <QString>

// Keeps the program from running twice for the same user. Two of them would open every stream
// twice and overwrite each other's scenes.
class SingleInstance
{
public:
    explicit SingleInstance(const QString &name);
    ~SingleInstance();
    Q_DISABLE_COPY_MOVE(SingleInstance)

    // Otherwise the running one is asked to show its window. If that one is just ending, its
    // place is taken. False: this program has nothing to do.
    bool start(int patience = 10'000);

    // For the window of the running program: what it is asked with, and its answer.
    static unsigned request();
    static void answer();

private:
    void *m_mutex = nullptr;
    void *m_answer = nullptr;
    bool m_owner = false;
};
