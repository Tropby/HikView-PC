#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QThread>

// How busy the computer is. Percentages refer to the whole processor or graphics card.
struct LoadValues
{
    struct Share
    {
        double program = 0; // this program only
        double total = 0;   // everything on this computer
    };
    Share cpu;
    Share memory; // MB
    double installedMemory = 0; // MB
    Share gpu;
    bool hasGpu = false; // false: Windows offers no values

    struct EngineUse
    {
        QString instance; // like pid_42_luid_0x0_0x1_phys_0_eng_0_engtype_3D
        double percent = 0;
    };
    // A graphics card has several engines, for example for 3D and for video. Like in the task
    // manager the busiest one counts.
    static Share busiestEngine(const QList<EngineUse> &uses, qint64 processId);
};

// Measures in a thread of its own, because asking for the graphics card takes a while.
class LoadMonitor : public QObject
{
    Q_OBJECT

public:
    static constexpr int interval = 2000; // ms

    explicit LoadMonitor(QObject *parent = nullptr);
    ~LoadMonitor() override;

    void setActive(bool on);

signals:
    void measured(const LoadValues &load);

private:
    QThread m_thread;
    QObject *m_worker;
};
