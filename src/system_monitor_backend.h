#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include <atomic>

class QNetworkAccessManager;
class QQuickWindow;

struct CpuTickSnapshot {
    quint64 total = 0;
    quint64 idle = 0;
};

struct CpuStatSample {
    CpuTickSnapshot aggregate;
    QList<CpuTickSnapshot> perCore;
    bool valid = false;
};

struct MemInfoSample {
    double percent = 0.0;
    double usedGb = 0.0;
    double totalGb = 0.0;
    double swapPercent = 0.0;
    double swapUsedGb = 0.0;
    double swapTotalGb = 0.0;
    bool hasSwap = false;
    bool valid = false;
};

struct NetDevSample {
    quint64 rxBytes = 0;
    quint64 txBytes = 0;
    bool valid = false;
};

struct ProcessSnapshotItem {
    qint64 pid = 0;
    QString name;
    double cpuPercent = 0.0;
    double memPercent = 0.0;
    double memMb = 0.0;
};

class SystemMonitorBackend : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QString systemLabel READ systemLabel CONSTANT)
    Q_PROPERTY(QString cpuName READ cpuName CONSTANT)
    Q_PROPERTY(QString gpuName READ gpuName NOTIFY metricsChanged)
    Q_PROPERTY(QString gpuBackend READ gpuBackend NOTIFY metricsChanged)

    Q_PROPERTY(QString clockText READ clockText NOTIFY metricsChanged)
    Q_PROPERTY(QString uptimeText READ uptimeText NOTIFY metricsChanged)

    Q_PROPERTY(double cpuPercent READ cpuPercent NOTIFY metricsChanged)
    Q_PROPERTY(double cpuTempC READ cpuTempC NOTIFY metricsChanged)
    Q_PROPERTY(bool hasCpuTemp READ hasCpuTemp NOTIFY metricsChanged)
    Q_PROPERTY(int cpuFreqMhz READ cpuFreqMhz NOTIFY metricsChanged)
    Q_PROPERTY(QVariantList cpuCorePercents READ cpuCorePercents NOTIFY metricsChanged)
    Q_PROPERTY(QVariantList cpuHistory READ cpuHistory NOTIFY metricsChanged)

    Q_PROPERTY(bool hasGpu READ hasGpu NOTIFY metricsChanged)
    Q_PROPERTY(double gpuPercent READ gpuPercent NOTIFY metricsChanged)
    Q_PROPERTY(double gpuEdgeTempC READ gpuEdgeTempC NOTIFY metricsChanged)
    Q_PROPERTY(double gpuHotspotTempC READ gpuHotspotTempC NOTIFY metricsChanged)
    Q_PROPERTY(double gpuMemTempC READ gpuMemTempC NOTIFY metricsChanged)
    Q_PROPERTY(double gpuVramUsedGb READ gpuVramUsedGb NOTIFY metricsChanged)
    Q_PROPERTY(double gpuVramTotalGb READ gpuVramTotalGb NOTIFY metricsChanged)
    Q_PROPERTY(bool hasGpuVram READ hasGpuVram NOTIFY metricsChanged)
    Q_PROPERTY(double gpuPowerWatts READ gpuPowerWatts NOTIFY metricsChanged)
    Q_PROPERTY(bool hasGpuPower READ hasGpuPower NOTIFY metricsChanged)
    Q_PROPERTY(int gpuFanRpm READ gpuFanRpm NOTIFY metricsChanged)
    Q_PROPERTY(bool hasGpuFan READ hasGpuFan NOTIFY metricsChanged)
    Q_PROPERTY(int gpuClockMhz READ gpuClockMhz NOTIFY metricsChanged)
    Q_PROPERTY(QVariantList gpuHistory READ gpuHistory NOTIFY metricsChanged)

    Q_PROPERTY(double ramPercent READ ramPercent NOTIFY metricsChanged)
    Q_PROPERTY(double ramUsedGb READ ramUsedGb NOTIFY metricsChanged)
    Q_PROPERTY(double ramTotalGb READ ramTotalGb NOTIFY metricsChanged)
    Q_PROPERTY(bool hasSwap READ hasSwap NOTIFY metricsChanged)
    Q_PROPERTY(double swapPercent READ swapPercent NOTIFY metricsChanged)
    Q_PROPERTY(double swapUsedGb READ swapUsedGb NOTIFY metricsChanged)
    Q_PROPERTY(double swapTotalGb READ swapTotalGb NOTIFY metricsChanged)
    Q_PROPERTY(QVariantList ramHistory READ ramHistory NOTIFY metricsChanged)

    Q_PROPERTY(QString diskMount READ diskMount NOTIFY metricsChanged)
    Q_PROPERTY(double diskPercent READ diskPercent NOTIFY metricsChanged)
    Q_PROPERTY(double diskFreeGb READ diskFreeGb NOTIFY metricsChanged)
    Q_PROPERTY(double diskTotalGb READ diskTotalGb NOTIFY metricsChanged)
    Q_PROPERTY(QString secondaryDiskLabel READ secondaryDiskLabel NOTIFY metricsChanged)
    Q_PROPERTY(double nvmeTempC READ nvmeTempC NOTIFY metricsChanged)
    Q_PROPERTY(bool hasNvmeTemp READ hasNvmeTemp NOTIFY metricsChanged)

    Q_PROPERTY(double netDownBytesPerSec READ netDownBytesPerSec NOTIFY metricsChanged)
    Q_PROPERTY(double netUpBytesPerSec READ netUpBytesPerSec NOTIFY metricsChanged)
    Q_PROPERTY(QString netDownText READ netDownText NOTIFY metricsChanged)
    Q_PROPERTY(QString netUpText READ netUpText NOTIFY metricsChanged)
    Q_PROPERTY(QString netTotalDownText READ netTotalDownText NOTIFY metricsChanged)
    Q_PROPERTY(QString netTotalUpText READ netTotalUpText NOTIFY metricsChanged)
    Q_PROPERTY(QVariantList netDownHistory READ netDownHistory NOTIFY metricsChanged)
    Q_PROPERTY(QVariantList netUpHistory READ netUpHistory NOTIFY metricsChanged)

    Q_PROPERTY(QString processFilter READ processFilter WRITE setProcessFilter NOTIFY processFilterChanged)
    Q_PROPERTY(QVariantList topCpuProcesses READ topCpuProcesses NOTIFY processesChanged)
    Q_PROPERTY(QVariantList topRamProcesses READ topRamProcesses NOTIFY processesChanged)
    Q_PROPERTY(int totalProcessCount READ totalProcessCount NOTIFY processesChanged)

    Q_PROPERTY(int pollIntervalMs READ pollIntervalMs WRITE setPollIntervalMs NOTIFY pollIntervalMsChanged)
    Q_PROPERTY(bool compactMode READ compactMode WRITE setCompactMode NOTIFY compactModeChanged)

    Q_PROPERTY(bool updateChecking READ updateChecking NOTIFY updateStatusChanged)
    Q_PROPERTY(QString updateStatusText READ updateStatusText NOTIFY updateStatusChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY updateStatusChanged)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY updateStatusChanged)

public:
    explicit SystemMonitorBackend(QObject *parent = nullptr);
    ~SystemMonitorBackend() override;

    QString appVersion() const;
    QString systemLabel() const { return m_systemLabel; }
    QString cpuName() const { return m_cpuName; }
    QString gpuName() const { return m_gpuName; }
    QString gpuBackend() const { return m_gpuBackend; }

    QString clockText() const { return m_clockText; }
    QString uptimeText() const { return m_uptimeText; }

    double cpuPercent() const { return m_cpuPercent; }
    double cpuTempC() const { return m_cpuTempC; }
    bool hasCpuTemp() const { return m_hasCpuTemp; }
    int cpuFreqMhz() const { return m_cpuFreqMhz; }
    QVariantList cpuCorePercents() const { return m_cpuCorePercents; }
    QVariantList cpuHistory() const;

    bool hasGpu() const { return m_hasGpu; }
    double gpuPercent() const { return m_gpuPercent; }
    double gpuEdgeTempC() const { return m_gpuEdgeTempC; }
    double gpuHotspotTempC() const { return m_gpuHotspotTempC; }
    double gpuMemTempC() const { return m_gpuMemTempC; }
    double gpuVramUsedGb() const { return m_gpuVramUsedGb; }
    double gpuVramTotalGb() const { return m_gpuVramTotalGb; }
    bool hasGpuVram() const { return m_hasGpuVram; }
    double gpuPowerWatts() const { return m_gpuPowerWatts; }
    bool hasGpuPower() const { return m_hasGpuPower; }
    int gpuFanRpm() const { return m_gpuFanRpm; }
    bool hasGpuFan() const { return m_hasGpuFan; }
    int gpuClockMhz() const { return m_gpuClockMhz; }
    QVariantList gpuHistory() const;

    double ramPercent() const { return m_ramPercent; }
    double ramUsedGb() const { return m_ramUsedGb; }
    double ramTotalGb() const { return m_ramTotalGb; }
    bool hasSwap() const { return m_hasSwap; }
    double swapPercent() const { return m_swapPercent; }
    double swapUsedGb() const { return m_swapUsedGb; }
    double swapTotalGb() const { return m_swapTotalGb; }
    QVariantList ramHistory() const;

    QString diskMount() const { return m_diskMount; }
    double diskPercent() const { return m_diskPercent; }
    double diskFreeGb() const { return m_diskFreeGb; }
    double diskTotalGb() const { return m_diskTotalGb; }
    QString secondaryDiskLabel() const { return m_secondaryDiskLabel; }
    double nvmeTempC() const { return m_nvmeTempC; }
    bool hasNvmeTemp() const { return m_hasNvmeTemp; }

    double netDownBytesPerSec() const { return m_netDownBytesPerSec; }
    double netUpBytesPerSec() const { return m_netUpBytesPerSec; }
    QString netDownText() const { return m_netDownText; }
    QString netUpText() const { return m_netUpText; }
    QString netTotalDownText() const { return m_netTotalDownText; }
    QString netTotalUpText() const { return m_netTotalUpText; }
    QVariantList netDownHistory() const;
    QVariantList netUpHistory() const;

    QString processFilter() const { return m_processFilter; }
    void setProcessFilter(const QString &filter);
    QVariantList topCpuProcesses() const { return m_topCpuProcesses; }
    QVariantList topRamProcesses() const { return m_topRamProcesses; }
    int totalProcessCount() const { return m_totalProcessCount; }

    int pollIntervalMs() const { return m_pollIntervalMs; }
    void setPollIntervalMs(int ms);
    bool compactMode() const { return m_compactMode; }
    void setCompactMode(bool compact);

    bool updateChecking() const { return m_updateChecking; }
    QString updateStatusText() const { return m_updateStatusText; }
    bool updateAvailable() const { return m_updateAvailable; }
    QString latestVersion() const { return m_latestVersion; }

    Q_INVOKABLE void refreshNow();
    Q_INVOKABLE QVariantMap terminateProcess(qint64 pid, bool forceKill);
    Q_INVOKABLE void checkForUpdates();
    Q_INVOKABLE void dismissUpdateBanner();
    Q_INVOKABLE void openReleasesPage() const;
    Q_INVOKABLE void openProjectHomepage() const;
    Q_INVOKABLE void applyWindowBlur(QQuickWindow *window, bool enable, int radius = 20) const;

    // Parsers puros expostos para testes unitários determinísticos
    static CpuStatSample parseProcStat(const QByteArray &raw);
    static MemInfoSample parseProcMeminfo(const QByteArray &raw);
    static NetDevSample parseProcNetDev(const QByteArray &raw);
    static QString normalizeAmdGpuName(const QString &rawLspci);
    static QString formatRate(double bytesPerSec);
    static QString formatBytes(quint64 bytes);
    static QString formatUptime(qint64 totalSeconds);

Q_SIGNALS:
    void metricsChanged();
    void processesChanged();
    void processFilterChanged();
    void pollIntervalMsChanged();
    void compactModeChanged();
    void updateStatusChanged();

private:
    void loadStaticSystemInfo();
    void discoverSensorsOnce();
    void pollAll();
    void pollDiskMetrics();
    void pollNvidiaGpuAsync();
    void scanProcessesAsync();
    void rebuildFilteredProcessLists();

    static QVariantList normalizeHistory(const QList<double> &buf, double fixedMax);
    static void pushHistory(QList<double> &buf, double val, int maxCount = 48);

    QTimer *m_pollTimer = nullptr;
    QNetworkAccessManager *m_netManager = nullptr;
    QElapsedTimer m_netClock;

    int m_pollIntervalMs = 1000;
    bool m_compactMode = false;
    int m_tickCounter = 0;

    // Metadados descobertos 1 única vez no arranque (zero subprocess por tick!)
    QString m_systemLabel;
    QString m_cpuName;
    QString m_gpuName = QStringLiteral("GPU");
    QString m_gpuBackend = QStringLiteral("none");

    // Caminhos sysfs/hwmon cacheados uma única vez
    QString m_cpuTempPath;
    QString m_gpuBusyPath;
    QString m_gpuVramUsedPath;
    QString m_gpuVramTotalPath;
    QString m_gpuEdgeTempPath;
    QString m_gpuHotspotTempPath;
    QString m_gpuMemTempPath;
    QString m_gpuPowerPath;
    QString m_gpuFanPath;
    QString m_gpuClockPath;
    QStringList m_nvmeTempPaths;
    QString m_nvidiaSmiExe;

    // Estado de amostragem anterior
    CpuStatSample m_prevCpuStat;
    bool m_hasPrevCpuStat = false;
    quint64 m_prevNetRx = 0;
    quint64 m_prevNetTx = 0;
    quint64 m_sessionBaseRx = 0;
    quint64 m_sessionBaseTx = 0;
    bool m_hasPrevNet = false;

    // Métricas atuais
    QString m_clockText = QStringLiteral("--:--:--");
    QString m_uptimeText = QStringLiteral("--");

    double m_cpuPercent = 0.0;
    double m_cpuTempC = 0.0;
    bool m_hasCpuTemp = false;
    int m_cpuFreqMhz = 0;
    QVariantList m_cpuCorePercents;
    QList<double> m_cpuHist;

    bool m_hasGpu = false;
    double m_gpuPercent = 0.0;
    double m_gpuEdgeTempC = 0.0;
    double m_gpuHotspotTempC = 0.0;
    double m_gpuMemTempC = 0.0;
    double m_gpuVramUsedGb = 0.0;
    double m_gpuVramTotalGb = 0.0;
    bool m_hasGpuVram = false;
    double m_gpuPowerWatts = 0.0;
    bool m_hasGpuPower = false;
    int m_gpuFanRpm = 0;
    bool m_hasGpuFan = false;
    int m_gpuClockMhz = 0;
    QList<double> m_gpuHist;

    double m_ramPercent = 0.0;
    double m_ramUsedGb = 0.0;
    double m_ramTotalGb = 0.0;
    quint64 m_ramTotalBytes = 0;
    bool m_hasSwap = false;
    double m_swapPercent = 0.0;
    double m_swapUsedGb = 0.0;
    double m_swapTotalGb = 0.0;
    QList<double> m_ramHist;

    QString m_diskMount = QStringLiteral("/");
    double m_diskPercent = 0.0;
    double m_diskFreeGb = 0.0;
    double m_diskTotalGb = 0.0;
    QString m_secondaryDiskLabel;
    double m_nvmeTempC = 0.0;
    bool m_hasNvmeTemp = false;

    double m_netDownBytesPerSec = 0.0;
    double m_netUpBytesPerSec = 0.0;
    QString m_netDownText = QStringLiteral("0 B/s");
    QString m_netUpText = QStringLiteral("0 B/s");
    QString m_netTotalDownText = QStringLiteral("0 B");
    QString m_netTotalUpText = QStringLiteral("0 B");
    QList<double> m_netDownHist;
    QList<double> m_netUpHist;

    // Processos (ticks persistentes -> CPU% real sem piscar!)
    QString m_processFilter;
    QHash<qint64, quint64> m_prevProcTicks;
    quint64 m_prevProcSysTotalTicks = 0;
    QList<ProcessSnapshotItem> m_allProcesses;
    QVariantList m_topCpuProcesses;
    QVariantList m_topRamProcesses;
    int m_totalProcessCount = 0;
    bool m_procScanInFlight = false;
    bool m_nvidiaPollInFlight = false;

    // Atualização assíncrona via QNetworkAccessManager
    bool m_updateChecking = false;
    QString m_updateStatusText;
    bool m_updateAvailable = false;
    QString m_latestVersion;
};
