#include "system/LoadMonitor.h"

#include <QElapsedTimer>
#include <QHash>
#include <QTimer>

#include <algorithm>
#include <optional>
#include <vector>

#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>

namespace {

constexpr double megabyte = 1024.0 * 1024.0;

quint64 ticks(const FILETIME &time)
{
    return quint64(time.dwHighDateTime) << 32 | time.dwLowDateTime;
}

// Lives in the thread of the monitor.
class Worker : public QObject
{
public:
    explicit Worker(LoadMonitor *monitor) : m_monitor(monitor)
    {
        m_timer.setInterval(LoadMonitor::interval);
        connect(&m_timer, &QTimer::timeout, this, &Worker::measure);
    }
    ~Worker() override
    {
        if (m_query)
            PdhCloseQuery(m_query);
    }

    void setActive(bool on)
    {
        if (on == m_timer.isActive())
            return;
        if (!on) {
            m_timer.stop();
            return;
        }
        if (!m_query)
            openGpu();
        // All values are differences between two moments.
        m_last = readCpu();
        m_sinceLast.start();
        if (m_gpu)
            PdhCollectQueryData(m_query);
        m_timer.start();
    }

private:
    struct CpuTimes
    {
        quint64 program = 0;
        quint64 idle = 0; // of all processor cores together
    };

    static CpuTimes readCpu()
    {
        FILETIME created, ended, kernel, user, idle;
        CpuTimes result;
        if (GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user))
            result.program = ticks(kernel) + ticks(user);
        if (GetSystemTimes(&idle, &kernel, &user))
            result.idle = ticks(idle);
        return result;
    }

    void openGpu()
    {
        if (PdhOpenQueryW(nullptr, 0, &m_query) != ERROR_SUCCESS) {
            m_query = nullptr;
            return;
        }
        if (PdhAddEnglishCounterW(m_query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &m_gpu)
            != ERROR_SUCCESS)
            m_gpu = nullptr;
    }

    std::optional<QList<LoadValues::EngineUse>> readGpu()
    {
        if (!m_gpu || PdhCollectQueryData(m_query) != ERROR_SUCCESS)
            return std::nullopt;
        DWORD size = 0;
        DWORD count = 0;
        if (PdhGetFormattedCounterArrayW(m_gpu, PDH_FMT_DOUBLE, &size, &count, nullptr)
            != PDH_STATUS(PDH_MORE_DATA))
            return std::nullopt;
        // The names follow behind the items in the same memory.
        std::vector<PDH_FMT_COUNTERVALUE_ITEM_W> items(size / sizeof(PDH_FMT_COUNTERVALUE_ITEM_W) + 1);
        size = DWORD(items.size() * sizeof(PDH_FMT_COUNTERVALUE_ITEM_W));
        if (PdhGetFormattedCounterArrayW(m_gpu, PDH_FMT_DOUBLE, &size, &count, items.data())
            != ERROR_SUCCESS)
            return std::nullopt;
        QList<LoadValues::EngineUse> result;
        for (DWORD i = 0; i < count; ++i) {
            const auto &value = items[i].FmtValue;
            if (value.CStatus == PDH_CSTATUS_VALID_DATA || value.CStatus == PDH_CSTATUS_NEW_DATA)
                result.append({QString::fromWCharArray(items[i].szName), value.doubleValue});
        }
        return result;
    }

    void measure()
    {
        // After a delay the timer fires twice in a row, and hardly any time says nothing.
        if (m_sinceLast.elapsed() < LoadMonitor::interval / 2)
            return;
        LoadValues load;
        // By the clock, because Windows updates the total of its own times unevenly.
        const double all = double(m_sinceLast.nsecsElapsed()) / 100 * GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
        const CpuTimes now = readCpu();
        m_sinceLast.start();
        load.cpu.program = std::clamp(100.0 * double(now.program - m_last.program) / all, 0.0, 100.0);
        load.cpu.total = std::clamp(100.0 - 100.0 * double(now.idle - m_last.idle) / all, load.cpu.program, 100.0);
        m_last = now;

        PROCESS_MEMORY_COUNTERS program{};
        if (GetProcessMemoryInfo(GetCurrentProcess(), &program, sizeof program))
            load.memory.program = double(program.WorkingSetSize) / megabyte;
        MEMORYSTATUSEX memory{};
        memory.dwLength = sizeof memory;
        if (GlobalMemoryStatusEx(&memory)) {
            load.installedMemory = double(memory.ullTotalPhys) / megabyte;
            load.memory.total = double(memory.ullTotalPhys - memory.ullAvailPhys) / megabyte;
        }

        if (const auto uses = readGpu()) {
            load.hasGpu = true;
            load.gpu = LoadValues::busiestEngine(*uses, GetCurrentProcessId());
        }
        emit m_monitor->measured(load);
    }

    LoadMonitor *m_monitor;
    QTimer m_timer{this};
    CpuTimes m_last;
    QElapsedTimer m_sinceLast;
    PDH_HQUERY m_query = nullptr;
    PDH_HCOUNTER m_gpu = nullptr;
};

} // namespace

LoadValues::Share LoadValues::busiestEngine(const QList<EngineUse> &uses, qint64 processId)
{
    const QString own = QStringLiteral("pid_%1_").arg(processId);
    QHash<QString, Share> engines;
    for (const EngineUse &use : uses) {
        Share &engine = engines[use.instance.section(u'_', 2)]; // without the process
        engine.total += use.percent;
        if (use.instance.startsWith(own))
            engine.program += use.percent;
    }
    Share result;
    for (const Share &engine : std::as_const(engines)) {
        result.program = std::max(result.program, std::min(100.0, engine.program));
        result.total = std::max(result.total, std::min(100.0, engine.total));
    }
    return result;
}

LoadMonitor::LoadMonitor(QObject *parent) : QObject(parent), m_worker(new Worker(this))
{
    qRegisterMetaType<LoadValues>();
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread.start(QThread::LowPriority);
}

LoadMonitor::~LoadMonitor()
{
    m_thread.quit();
    m_thread.wait();
}

void LoadMonitor::setActive(bool on)
{
    QMetaObject::invokeMethod(m_worker, [worker = static_cast<Worker *>(m_worker), on] {
        worker->setActive(on);
    });
}
