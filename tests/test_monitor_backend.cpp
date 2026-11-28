#include "system_monitor_backend.h"

#include <QtTest/QtTest>

class TestMonitorBackend : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parseProcStatAggregateAndCores()
    {
        const QByteArray sample =
            "cpu  100 20 30 400 50 0 0 0 0 0\n"
            "cpu0 50 10 15 200 25 0 0 0 0 0\n"
            "cpu1 50 10 15 200 25 0 0 0 0 0\n"
            "intr 12345\n";
        const CpuStatSample s = SystemMonitorBackend::parseProcStat(sample);
        QVERIFY(s.valid);
        QCOMPARE(s.aggregate.total, 600ull);
        QCOMPARE(s.aggregate.idle, 450ull);
        QCOMPARE(s.perCore.size(), 2);
        QCOMPARE(s.perCore.at(0).total, 300ull);
        QCOMPARE(s.perCore.at(1).idle, 225ull);
    }

    void parseProcMeminfoWithSwap()
    {
        const QByteArray sample =
            "MemTotal:       8388608 kB\n"
            "MemFree:        1048576 kB\n"
            "MemAvailable:   4194304 kB\n"
            "SwapTotal:      4194304 kB\n"
            "SwapFree:       3145728 kB\n";
        const MemInfoSample m = SystemMonitorBackend::parseProcMeminfo(sample);
        QVERIFY(m.valid);
        QCOMPARE(qRound(m.totalGb), 8);
        QCOMPARE(qRound(m.usedGb), 4);
        QCOMPARE(qRound(m.percent), 50);
        QVERIFY(m.hasSwap);
        QCOMPARE(qRound(m.swapTotalGb), 4);
        QCOMPARE(qRound(m.swapUsedGb), 1);
        QCOMPARE(qRound(m.swapPercent), 25);
    }

    void parseProcNetDevFiltersLoopbackAndVirtual()
    {
        const QByteArray sample =
            "Inter-|   Receive                                                |  Transmit\n"
            " face |bytes    packets errs drop fifo frame compressed multicast|bytes    packets\n"
            "    lo: 999999  10 0 0 0 0 0 0 999999 10 0 0 0 0 0 0\n"
            "docker0: 55555  10 0 0 0 0 0 0 55555  10 0 0 0 0 0 0\n"
            "veth12a: 44444  10 0 0 0 0 0 0 44444  10 0 0 0 0 0 0\n"
            "enp4s0: 102400  10 0 0 0 0 0 0 20480  10 0 0 0 0 0 0\n"
            "wlan0:  204800  10 0 0 0 0 0 0 40960  10 0 0 0 0 0 0\n";
        const NetDevSample n = SystemMonitorBackend::parseProcNetDev(sample);
        QVERIFY(n.valid);
        QCOMPARE(n.rxBytes, 307200ull);
        QCOMPARE(n.txBytes, 61440ull);
    }

    void normalizeAmdGpuNames()
    {
        QCOMPARE(
            SystemMonitorBackend::normalizeAmdGpuName(
                QStringLiteral("Advanced Micro Devices, Inc. [AMD/ATI] Navi 23 [Radeon RX 6600/6600 XT/6600M] (rev c7)")),
            QStringLiteral("AMD RX 6600"));
        QCOMPARE(
            SystemMonitorBackend::normalizeAmdGpuName(
                QStringLiteral("Advanced Micro Devices, Inc. [AMD/ATI] Rembrandt [Radeon 680M] (rev 0a)")),
            QStringLiteral("AMD 680M"));
    }

    void formattingHelpers()
    {
        QCOMPARE(SystemMonitorBackend::formatRate(0.0), QStringLiteral("0 B/s"));
        QCOMPARE(SystemMonitorBackend::formatRate(512.0), QStringLiteral("512 B/s"));
        QCOMPARE(SystemMonitorBackend::formatRate(1536.0), QStringLiteral("1.5 KB/s"));
        QCOMPARE(SystemMonitorBackend::formatRate(10.0 * 1024.0 * 1024.0), QStringLiteral("10.0 MB/s"));
        QCOMPARE(SystemMonitorBackend::formatBytes(1024ull * 1024ull * 1024ull), QStringLiteral("1.0 GB"));
        QCOMPARE(SystemMonitorBackend::formatUptime(3661), QStringLiteral("01:01:01"));
        QCOMPARE(SystemMonitorBackend::formatUptime(90061), QStringLiteral("1d 01h 01m"));
    }
};

QTEST_MAIN(TestMonitorBackend)
#include "test_monitor_backend.moc"
