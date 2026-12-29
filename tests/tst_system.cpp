#include "system/LoadMonitor.h"

#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTest>

class TestSystem : public QObject
{
    Q_OBJECT

private slots:
    void busiestEngineCounts()
    {
        const auto load = LoadValues::busiestEngine(
            {{"pid_42_luid_0x0_0x1_phys_0_eng_0_engtype_3D", 10},
             {"pid_42_luid_0x0_0x1_phys_0_eng_1_engtype_VideoDecode", 30},
             {"pid_421_luid_0x0_0x1_phys_0_eng_0_engtype_3D", 50},
             {"pid_7_luid_0x0_0x1_phys_0_eng_1_engtype_VideoDecode", 5}},
            42);
        QCOMPARE(load.program, 30.0);
        QCOMPARE(load.total, 60.0);
        QCOMPARE(LoadValues::busiestEngine({}, 42).total, 0.0);
    }

    void measuresThisProgram()
    {
        LoadMonitor monitor;
        QSignalSpy spy(&monitor, &LoadMonitor::measured);
        monitor.setActive(true);
        // One busy thread, so at least a good part of one core.
        QElapsedTimer time;
        time.start();
        while (spy.isEmpty() && time.elapsed() < 15'000) {
            QElapsedTimer work;
            work.start();
            while (work.elapsed() < 50) { }
            QCoreApplication::processEvents();
        }
        QCOMPARE(spy.count(), 1);
        const auto load = spy.first().first().value<LoadValues>();
        QVERIFY(load.cpu.program > 30.0 / QThread::idealThreadCount());
        QVERIFY(load.cpu.program <= 100.0 && load.cpu.total <= 100.0);
        QVERIFY(load.memory.program > 1 && load.memory.program < load.memory.total);
        QVERIFY(load.memory.total < load.installedMemory);

        monitor.setActive(false);
        QTest::qWait(200);
        spy.clear();
        QTest::qWait(LoadMonitor::interval + 500);
        QCOMPARE(spy.count(), 0);
    }
};

QTEST_GUILESS_MAIN(TestSystem)
#include "tst_system.moc"
