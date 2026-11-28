#include "system_monitor_backend.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainterPath>
#include <QProcess>
#include <QQuickWindow>
#include <QRegion>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>
#include <QUrl>
#include <QVariantMap>
#include <QtConcurrent/QtConcurrentRun>
#include <QtMath>

#include <KWindowEffects>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <dirent.h>
#include <unistd.h>

#ifndef AGILDO_MONITOR_VERSION
#define AGILDO_MONITOR_VERSION "2.0.0"
#endif

namespace {

constexpr const char *kVersionCheckUrl = "https://raw.githubusercontent.com/juglesbass/AgildoMonitor/main/version.txt";
constexpr const char *kReleasesUrl = "https://github.com/juglesbass/AgildoMonitor/releases";
constexpr const char *kHomepageUrl = "https://github.com/juglesbass/AgildoMonitor";

QString readTrimmedFile(const QString &path, qint64 maxBytes = 256)
{
    if (path.isEmpty()) {
        return {};
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.read(maxBytes)).trimmed();
}

bool readMilliCelsius(const QString &path, double &outCelsius)
{
    const QString s = readTrimmedFile(path, 64);
    if (s.isEmpty()) {
        return false;
    }
    bool ok = false;
    const qint64 raw = s.toLongLong(&ok);
    if (!ok || raw <= -50000 || raw > 250000) {
        return false;
    }
    outCelsius = static_cast<double>(raw) / 1000.0;
    return true;
}

bool readUint64File(const QString &path, quint64 &outVal)
{
    const QString s = readTrimmedFile(path, 64);
    if (s.isEmpty()) {
        return false;
    }
    bool ok = false;
    const quint64 v = s.toULongLong(&ok);
    if (!ok) {
        return false;
    }
    outVal = v;
    return true;
}

QString findHwmonInputByLabel(const QString &hwmonDir,
                              const QString &globPattern,
                              const QStringList &preferredLabels,
                              bool fallbackFirst)
{
    const QDir dir(hwmonDir);
    const QStringList inputs = dir.entryList({globPattern}, QDir::Files, QDir::Name);
    if (inputs.isEmpty()) {
        return {};
    }

    for (const QString &pref : preferredLabels) {
        for (const QString &inp : inputs) {
            QString labelName = inp;
            labelName.replace(QLatin1String("_input"), QLatin1String("_label"));
            const QString lbl = readTrimmedFile(dir.filePath(labelName), 64).toLower();
            if (!lbl.isEmpty() && lbl.contains(pref)) {
                return dir.filePath(inp);
            }
        }
    }

    return fallbackFirst ? dir.filePath(inputs.first()) : QString();
}

QString queryAmdGpuNameOnce(const QString &cardPath)
{
    const QString realDev = QFileInfo(cardPath + QStringLiteral("/device")).canonicalFilePath();
    const QString pciId = QFileInfo(realDev).fileName();
    const QString lspciExe = QStandardPaths::findExecutable(QStringLiteral("lspci"));
    if (!pciId.isEmpty() && !lspciExe.isEmpty()) {
        QProcess proc;
        proc.start(lspciExe, {QStringLiteral("-s"), pciId});
        if (proc.waitForFinished(1200) && proc.exitCode() == 0) {
            const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
            const qsizetype idx = out.indexOf(QStringLiteral(": "));
            if (idx >= 0) {
                return SystemMonitorBackend::normalizeAmdGpuName(out.mid(idx + 2).trimmed());
            }
        }
    }
    return QStringLiteral("AMD Radeon");
}

double readAverageCpuFreqMhz()
{
    const QDir cpuRoot(QStringLiteral("/sys/devices/system/cpu"));
    const QStringList cpus = cpuRoot.entryList({QStringLiteral("cpu[0-9]*")}, QDir::Dirs, QDir::Name);
    double sumKhz = 0.0;
    int count = 0;
    for (const QString &c : cpus) {
        quint64 khz = 0;
        if (readUint64File(cpuRoot.filePath(c + QStringLiteral("/cpufreq/scaling_cur_freq")), khz) && khz > 0) {
            sumKhz += static_cast<double>(khz);
            ++count;
        }
    }
    if (count > 0) {
        return (sumKhz / static_cast<double>(count)) / 1000.0;
    }
    return 0.0;
}

qint64 readSystemUptimeSeconds()
{
    const QString raw = readTrimmedFile(QStringLiteral("/proc/uptime"), 64);
    if (raw.isEmpty()) {
        return 0;
    }
    const qsizetype sp = raw.indexOf(QLatin1Char(' '));
    const QString first = (sp > 0) ? raw.left(sp) : raw;
    bool ok = false;
    const double secs = first.toDouble(&ok);
    return ok && secs >= 0.0 ? static_cast<qint64>(secs) : 0;
}

QString resolveProcessDisplayName(qint64 pid, const QString &comm)
{
    // Se comm for genérico (python, node, java, electron) ou truncado em 15 chars, extrai nome amigável do cmdline.
    const QString lower = comm.toLower();
    const bool genericInterp = lower.startsWith(QLatin1String("python"))
        || lower == QLatin1String("node")
        || lower == QLatin1String("java")
        || lower == QLatin1String("electron")
        || comm.size() >= 15;
    if (!genericInterp) {
        return comm;
    }

    QFile f(QStringLiteral("/proc/%1/cmdline").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) {
        return comm;
    }
    const QList<QByteArray> parts = f.read(1024).split('\0');
    QStringList argv;
    for (const QByteArray &p : parts) {
        if (!p.isEmpty()) {
            argv.append(QString::fromUtf8(p));
        }
    }
    if (argv.isEmpty()) {
        return comm;
    }

    const QString exeBase = QFileInfo(argv.first()).fileName();
    if (lower.startsWith(QLatin1String("python")) || lower == QLatin1String("node")) {
        for (int i = 1; i < argv.size(); ++i) {
            const QString &arg = argv.at(i);
            if (!arg.startsWith(QLatin1Char('-')) && !arg.isEmpty()) {
                const QString scriptBase = QFileInfo(arg).fileName();
                if (!scriptBase.isEmpty()) {
                    return scriptBase;
                }
            }
        }
    }
    if (!exeBase.isEmpty() && exeBase.size() <= 32) {
        return exeBase;
    }
    return comm;
}

bool isNewerVersion(const QString &remote, const QString &local)
{
    auto parseParts = [](const QString &v) {
        QString cleaned = v.trimmed();
        if (cleaned.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) {
            cleaned = cleaned.mid(1);
        }
        const QStringList segs = cleaned.split(QLatin1Char('.'), Qt::SkipEmptyParts);
        QList<int> nums;
        for (const QString &s : segs) {
            nums.append(s.toInt());
        }
        while (nums.size() < 3) {
            nums.append(0);
        }
        return nums;
    };
    const QList<int> r = parseParts(remote);
    const QList<int> l = parseParts(local);
    for (int i = 0; i < qMin(r.size(), l.size()); ++i) {
        if (r.at(i) != l.at(i)) {
            return r.at(i) > l.at(i);
        }
    }
    return false;
}

} // namespace

SystemMonitorBackend::SystemMonitorBackend(QObject *parent)
    : QObject(parent)
{
    QSettings settings(QStringLiteral("AgildoSoft"), QStringLiteral("AgildoMonitor"));
    m_pollIntervalMs = qBound(500, settings.value(QStringLiteral("pollIntervalMs"), 1000).toInt(), 5000);
    m_compactMode = settings.value(QStringLiteral("compactMode"), false).toBool();

    loadStaticSystemInfo();
    discoverSensorsOnce();

    m_netManager = new QNetworkAccessManager(this);

    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(m_pollIntervalMs);
    connect(m_pollTimer, &QTimer::timeout, this, &SystemMonitorBackend::pollAll);

    // Amostra inicial rápida para deltas de CPU/rede estarem prontos em ~250 ms
    pollAll();
    QTimer::singleShot(280, this, &SystemMonitorBackend::pollAll);
    m_pollTimer->start();
}

SystemMonitorBackend::~SystemMonitorBackend() = default;

QString SystemMonitorBackend::appVersion() const
{
    return QStringLiteral(AGILDO_MONITOR_VERSION);
}

QVariantList SystemMonitorBackend::cpuHistory() const
{
    return normalizeHistory(m_cpuHist, 100.0);
}

QVariantList SystemMonitorBackend::gpuHistory() const
{
    return normalizeHistory(m_gpuHist, 100.0);
}

QVariantList SystemMonitorBackend::ramHistory() const
{
    return normalizeHistory(m_ramHist, 100.0);
}

QVariantList SystemMonitorBackend::netDownHistory() const
{
    return normalizeHistory(m_netDownHist, 0.0);
}

QVariantList SystemMonitorBackend::netUpHistory() const
{
    return normalizeHistory(m_netUpHist, 0.0);
}

void SystemMonitorBackend::setProcessFilter(const QString &filter)
{
    if (m_processFilter == filter) {
        return;
    }
    m_processFilter = filter;
    emit processFilterChanged();
    rebuildFilteredProcessLists();
}

void SystemMonitorBackend::setPollIntervalMs(int ms)
{
    const int clamped = qBound(500, ms, 5000);
    if (m_pollIntervalMs == clamped) {
        return;
    }
    m_pollIntervalMs = clamped;
    if (m_pollTimer) {
        m_pollTimer->setInterval(m_pollIntervalMs);
    }
    QSettings settings(QStringLiteral("AgildoSoft"), QStringLiteral("AgildoMonitor"));
    settings.setValue(QStringLiteral("pollIntervalMs"), m_pollIntervalMs);
    emit pollIntervalMsChanged();
}

void SystemMonitorBackend::setCompactMode(bool compact)
{
    if (m_compactMode == compact) {
        return;
    }
    m_compactMode = compact;
    QSettings settings(QStringLiteral("AgildoSoft"), QStringLiteral("AgildoMonitor"));
    settings.setValue(QStringLiteral("compactMode"), m_compactMode);
    emit compactModeChanged();
}

void SystemMonitorBackend::refreshNow()
{
    pollAll();
}

QVariantMap SystemMonitorBackend::terminateProcess(qint64 pid, bool forceKill)
{
    QVariantMap res;
    if (pid <= 1 || pid == static_cast<qint64>(::getpid())) {
        res.insert(QStringLiteral("ok"), false);
        res.insert(QStringLiteral("message"), QStringLiteral("PID protegido pelo sistema."));
        return res;
    }

    const int sig = forceKill ? SIGKILL : SIGTERM;
    if (::kill(static_cast<pid_t>(pid), sig) == 0) {
        res.insert(QStringLiteral("ok"), true);
        res.insert(QStringLiteral("message"),
                   forceKill ? QStringLiteral("Processo encerrado à força (SIGKILL).")
                             : QStringLiteral("Sinal de encerramento gracioso enviado (SIGTERM)."));
        QTimer::singleShot(350, this, &SystemMonitorBackend::scanProcessesAsync);
        return res;
    }

    const int err = errno;
    res.insert(QStringLiteral("ok"), false);
    if (err == EPERM) {
        res.insert(QStringLiteral("message"), QStringLiteral("Permissão negada (processo pertence a outro usuário/root)."));
    } else if (err == ESRCH) {
        res.insert(QStringLiteral("message"), QStringLiteral("O processo já foi encerrado."));
        QTimer::singleShot(150, this, &SystemMonitorBackend::scanProcessesAsync);
    } else {
        res.insert(QStringLiteral("message"), QStringLiteral("Falha ao enviar sinal (errno %1).").arg(err));
    }
    return res;
}

void SystemMonitorBackend::checkForUpdates()
{
    if (m_updateChecking || !m_netManager) {
        return;
    }
    m_updateChecking = true;
    m_updateStatusText = QStringLiteral("Verificando atualizações…");
    m_updateAvailable = false;
    emit updateStatusChanged();

    QNetworkRequest req(QUrl(QString::fromLatin1(kVersionCheckUrl)));
    req.setTransferTimeout(5000);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("AgildoMonitor/%1").arg(appVersion()));

    QNetworkReply *reply = m_netManager->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        m_updateChecking = false;
        const auto err = reply->error();
        const QString remote = QString::fromUtf8(reply->readAll()).trimmed();
        reply->deleteLater();

        if (err != QNetworkReply::NoError || remote.isEmpty()) {
            m_updateAvailable = false;
            m_updateStatusText = QStringLiteral("Não foi possível verificar atualizações (sem conexão).");
            emit updateStatusChanged();
            return;
        }

        m_latestVersion = remote;
        if (isNewerVersion(remote, appVersion())) {
            m_updateAvailable = true;
            m_updateStatusText = QStringLiteral("Nova versão disponível: v%1 (atual: v%2)").arg(remote, appVersion());
        } else {
            m_updateAvailable = false;
            m_updateStatusText = QStringLiteral("Você já está na versão mais recente (v%1).").arg(appVersion());
        }
        emit updateStatusChanged();
    });
}

void SystemMonitorBackend::dismissUpdateBanner()
{
    m_updateStatusText.clear();
    m_updateAvailable = false;
    emit updateStatusChanged();
}

void SystemMonitorBackend::openReleasesPage() const
{
    QDesktopServices::openUrl(QUrl(QString::fromLatin1(kReleasesUrl)));
}

void SystemMonitorBackend::openProjectHomepage() const
{
    QDesktopServices::openUrl(QUrl(QString::fromLatin1(kHomepageUrl)));
}

void SystemMonitorBackend::applyWindowBlur(QQuickWindow *window, bool enable, int radius) const
{
    if (!window) {
        return;
    }
    if (!enable) {
        KWindowEffects::enableBlurBehind(window, false);
        return;
    }
    const int w = window->width();
    const int h = window->height();
    if (w < 16 || h < 16) {
        return;
    }
    if (radius <= 0) {
        KWindowEffects::enableBlurBehind(window, true);
        return;
    }
    const int r = qBound(0, radius, qMin(w, h) / 2);
    QPainterPath path;
    path.addRoundedRect(QRectF(0, 0, w, h), r, r);
    const QRegion region(path.toFillPolygon().toPolygon());
    KWindowEffects::enableBlurBehind(window, true, region);
}

// ────────────────────────── Parsers puros (testáveis) ──────────────────────────

CpuStatSample SystemMonitorBackend::parseProcStat(const QByteArray &raw)
{
    CpuStatSample out;
    const QList<QByteArray> lines = raw.split('\n');
    for (const QByteArray &line : lines) {
        if (!line.startsWith("cpu")) {
            if (out.valid) {
                break;
            }
            continue;
        }
        const QList<QByteArray> tokens = line.simplified().split(' ');
        if (tokens.size() < 5) {
            continue;
        }
        const QByteArray &tag = tokens.at(0);
        const bool isAggregate = (tag == "cpu");
        const bool isCore = (tag.size() > 3 && tag.at(3) >= '0' && tag.at(3) <= '9');
        if (!isAggregate && !isCore) {
            continue;
        }

        quint64 total = 0;
        quint64 idle = 0;
        for (int i = 1; i < tokens.size(); ++i) {
            bool ok = false;
            const quint64 v = tokens.at(i).toULongLong(&ok);
            if (!ok) {
                continue;
            }
            total += v;
            if (i == 4 || i == 5) { // idle + iowait
                idle += v;
            }
        }
        if (isAggregate) {
            out.aggregate = {total, idle};
            out.valid = (total > 0);
        } else {
            out.perCore.append({total, idle});
        }
    }
    return out;
}

MemInfoSample SystemMonitorBackend::parseProcMeminfo(const QByteArray &raw)
{
    MemInfoSample out;
    quint64 memTotalKb = 0;
    quint64 memAvailKb = 0;
    quint64 memFreeKb = 0;
    quint64 buffersKb = 0;
    quint64 cachedKb = 0;
    quint64 swapTotalKb = 0;
    quint64 swapFreeKb = 0;

    const QList<QByteArray> lines = raw.split('\n');
    for (const QByteArray &line : lines) {
        auto readKb = [&line](const char *prefix, quint64 &target) {
            if (line.startsWith(prefix)) {
                const QList<QByteArray> parts = line.mid(static_cast<qsizetype>(qstrlen(prefix))).trimmed().split(' ');
                for (const QByteArray &p : parts) {
                    if (!p.isEmpty()) {
                        bool ok = false;
                        const quint64 v = p.toULongLong(&ok);
                        if (ok) {
                            target = v;
                        }
                        break;
                    }
                }
            }
        };
        readKb("MemTotal:", memTotalKb);
        readKb("MemAvailable:", memAvailKb);
        readKb("MemFree:", memFreeKb);
        readKb("Buffers:", buffersKb);
        readKb("Cached:", cachedKb);
        readKb("SwapTotal:", swapTotalKb);
        readKb("SwapFree:", swapFreeKb);
    }

    if (memTotalKb == 0) {
        return out;
    }

    const quint64 availKb = (memAvailKb > 0) ? memAvailKb : (memFreeKb + buffersKb + cachedKb);
    const quint64 usedKb = (memTotalKb > availKb) ? (memTotalKb - availKb) : 0;
    constexpr double kKbPerGiB = 1024.0 * 1024.0;

    out.valid = true;
    out.percent = qBound(0.0, (static_cast<double>(usedKb) * 100.0) / static_cast<double>(memTotalKb), 100.0);
    out.usedGb = static_cast<double>(usedKb) / kKbPerGiB;
    out.totalGb = static_cast<double>(memTotalKb) / kKbPerGiB;

    if (swapTotalKb > 0) {
        const quint64 swapUsedKb = (swapTotalKb > swapFreeKb) ? (swapTotalKb - swapFreeKb) : 0;
        out.hasSwap = true;
        out.swapTotalGb = static_cast<double>(swapTotalKb) / kKbPerGiB;
        out.swapUsedGb = static_cast<double>(swapUsedKb) / kKbPerGiB;
        out.swapPercent = qBound(0.0, (static_cast<double>(swapUsedKb) * 100.0) / static_cast<double>(swapTotalKb), 100.0);
    }

    return out;
}

NetDevSample SystemMonitorBackend::parseProcNetDev(const QByteArray &raw)
{
    NetDevSample out;
    quint64 rxSum = 0;
    quint64 txSum = 0;
    bool any = false;

    const QList<QByteArray> lines = raw.split('\n');
    for (const QByteArray &line : lines) {
        const qsizetype colon = line.indexOf(':');
        if (colon < 0) {
            continue;
        }
        const QByteArray iface = line.left(colon).trimmed();
        if (iface.isEmpty() || iface == "lo"
            || iface.startsWith("docker")
            || iface.startsWith("veth")
            || iface.startsWith("br-")
            || iface.startsWith("virbr")) {
            continue;
        }
        const QList<QByteArray> cols = line.mid(colon + 1).simplified().split(' ');
        if (cols.size() < 10) {
            continue;
        }
        bool okRx = false;
        bool okTx = false;
        const quint64 rx = cols.at(0).toULongLong(&okRx);
        const quint64 tx = cols.at(8).toULongLong(&okTx);
        if (okRx && okTx) {
            rxSum += rx;
            txSum += tx;
            any = true;
        }
    }

    out.valid = any;
    out.rxBytes = rxSum;
    out.txBytes = txSum;
    return out;
}

QString SystemMonitorBackend::normalizeAmdGpuName(const QString &rawLspci)
{
    static const QRegularExpression rxRe(
        QStringLiteral(R"(\[Radeon\s+(RX\s+\d+[^\]/]*))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto m1 = rxRe.match(rawLspci);
    if (m1.hasMatch()) {
        return QStringLiteral("AMD ") + m1.captured(1).trimmed();
    }

    static const QRegularExpression radRe(
        QStringLiteral(R"(\[Radeon\s+([^\]]+)\])"),
        QRegularExpression::CaseInsensitiveOption);
    const auto m2 = radRe.match(rawLspci);
    if (m2.hasMatch()) {
        const QString model = m2.captured(1).section(QLatin1Char('/'), 0, 0).trimmed();
        return QStringLiteral("AMD ") + model;
    }

    QString cleaned = rawLspci;
    cleaned.replace(QStringLiteral("Advanced Micro Devices, Inc. [AMD/ATI]"), QStringLiteral("AMD"));
    static const QRegularExpression revRe(QStringLiteral(R"(\s*\(rev\s+[^)]+\))"));
    cleaned.remove(revRe);
    cleaned = cleaned.simplified();
    return cleaned.isEmpty() ? QStringLiteral("AMD Radeon") : cleaned;
}

QString SystemMonitorBackend::formatRate(double bytesPerSec)
{
    if (!std::isfinite(bytesPerSec) || bytesPerSec < 1.0) {
        return QStringLiteral("0 B/s");
    }
    if (bytesPerSec < 1024.0) {
        return QStringLiteral("%1 B/s").arg(qRound(bytesPerSec));
    }
    const double kb = bytesPerSec / 1024.0;
    if (kb < 1024.0) {
        return QStringLiteral("%1 KB/s").arg(QString::number(kb, 'f', kb < 100.0 ? 1 : 0));
    }
    const double mb = kb / 1024.0;
    if (mb < 1024.0) {
        return QStringLiteral("%1 MB/s").arg(QString::number(mb, 'f', mb < 100.0 ? 1 : 0));
    }
    const double gb = mb / 1024.0;
    return QStringLiteral("%1 GB/s").arg(QString::number(gb, 'f', 2));
}

QString SystemMonitorBackend::formatBytes(quint64 bytes)
{
    static constexpr const char *kUnits[] = {"B", "KB", "MB", "GB", "TB"};
    double v = static_cast<double>(bytes);
    int idx = 0;
    while (v >= 1024.0 && idx < 4) {
        v /= 1024.0;
        ++idx;
    }
    return QStringLiteral("%1 %2").arg(QString::number(v, 'f', idx == 0 ? 0 : 1), QLatin1String(kUnits[idx]));
}

QString SystemMonitorBackend::formatUptime(qint64 totalSeconds)
{
    if (totalSeconds < 0) {
        totalSeconds = 0;
    }
    const qint64 days = totalSeconds / 86400;
    const qint64 rem = totalSeconds % 86400;
    const qint64 hours = rem / 3600;
    const qint64 mins = (rem % 3600) / 60;
    const qint64 secs = rem % 60;

    if (days > 0) {
        return QStringLiteral("%1d %2h %3m")
            .arg(days)
            .arg(hours, 2, 10, QLatin1Char('0'))
            .arg(mins, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2:%3")
        .arg(hours, 2, 10, QLatin1Char('0'))
        .arg(mins, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
}

// ────────────────────────── Descoberta 1x no arranque ──────────────────────────

void SystemMonitorBackend::loadStaticSystemInfo()
{
    QString distro = QSysInfo::prettyProductName();
    if (distro.isEmpty()) {
        distro = QStringLiteral("Linux");
    }
    const QString kernel = QSysInfo::kernelVersion().section(QLatin1Char('-'), 0, 0);
    m_systemLabel = QStringLiteral("%1 • Kernel %2").arg(distro, kernel);

    QFile cpuFile(QStringLiteral("/proc/cpuinfo"));
    if (cpuFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QList<QByteArray> lines = cpuFile.read(16384).split('\n');
        for (const QByteArray &line : lines) {
            if (line.startsWith("model name")) {
                const qsizetype colon = line.indexOf(':');
                if (colon >= 0) {
                    QString name = QString::fromUtf8(line.mid(colon + 1)).trimmed();
                    name.remove(QStringLiteral("(R)"));
                    name.remove(QStringLiteral("(TM)"));
                    name.remove(QStringLiteral("Processor"));
                    name.remove(QStringLiteral("CPU"));
                    m_cpuName = name.simplified();
                    break;
                }
            }
        }
    }
    if (m_cpuName.isEmpty()) {
        m_cpuName = QStringLiteral("Processador");
    }
}

void SystemMonitorBackend::discoverSensorsOnce()
{
    // 1. CPU & NVMe via /sys/class/hwmon (com prioridade explícita de rótulo Tctl/Tdie/Package)
    const QDir hwRoot(QStringLiteral("/sys/class/hwmon"));
    const QStringList hwmons = hwRoot.entryList({QStringLiteral("hwmon*")}, QDir::Dirs, QDir::Name);
    int bestCpuPrio = -1;
    QString fallbackGpuHwmon;
    int bestGpuPrio = -1;

    for (const QString &entry : hwmons) {
        const QString dirPath = hwRoot.filePath(entry);
        const QString name = readTrimmedFile(dirPath + QStringLiteral("/name"), 64).toLower();

        int cpuPrio = -1;
        if (name == QLatin1String("k10temp") || name == QLatin1String("zenpower") || name == QLatin1String("coretemp")) {
            cpuPrio = 4;
        } else if (name.contains(QLatin1String("cpu")) || name == QLatin1String("thinkpad")) {
            cpuPrio = 2;
        } else if (name == QLatin1String("acpitz")) {
            cpuPrio = 1;
        }
        if (cpuPrio > bestCpuPrio) {
            const QString inp = findHwmonInputByLabel(
                dirPath, QStringLiteral("temp*_input"),
                {QStringLiteral("tctl"), QStringLiteral("tdie"), QStringLiteral("package"), QStringLiteral("cpu")},
                true);
            if (!inp.isEmpty()) {
                m_cpuTempPath = inp;
                bestCpuPrio = cpuPrio;
            }
        }

        if (name == QLatin1String("nvme")) {
            const QString nv = findHwmonInputByLabel(
                dirPath, QStringLiteral("temp*_input"), {QStringLiteral("composite")}, true);
            if (!nv.isEmpty()) {
                m_nvmeTempPaths.append(nv);
            }
        }

        int gpuPrio = -1;
        if (name == QLatin1String("amdgpu") || name == QLatin1String("radeon")) {
            gpuPrio = 4;
        } else if (name == QLatin1String("nouveau") || name == QLatin1String("nvidia")) {
            gpuPrio = 3;
        } else if (name == QLatin1String("i915") || name == QLatin1String("xe")) {
            gpuPrio = 2;
        }
        if (gpuPrio > bestGpuPrio) {
            fallbackGpuHwmon = dirPath;
            bestGpuPrio = gpuPrio;
        }
    }

    // 2. GPU AMD/Intel nativa via DRM sysfs (zero fork/exec por segundo!)
    const QDir drmRoot(QStringLiteral("/sys/class/drm"));
    const QStringList cards = drmRoot.entryList({QStringLiteral("card[0-9]")}, QDir::Dirs, QDir::Name);
    for (const QString &card : cards) {
        const QString cardPath = drmRoot.filePath(card);
        const QString devPath = cardPath + QStringLiteral("/device");
        const QString vendor = readTrimmedFile(devPath + QStringLiteral("/vendor"), 32).toLower();
        const QString busy = devPath + QStringLiteral("/gpu_busy_percent");
        const QString vUsed = devPath + QStringLiteral("/mem_info_vram_used");
        const QString vTotal = devPath + QStringLiteral("/mem_info_vram_total");

        if (vendor == QLatin1String("0x1002") && QFileInfo::exists(busy)) {
            m_gpuBackend = QStringLiteral("amd");
            m_hasGpu = true;
            m_gpuName = queryAmdGpuNameOnce(cardPath);
            m_gpuBusyPath = busy;
            if (QFileInfo::exists(vUsed) && QFileInfo::exists(vTotal)) {
                m_gpuVramUsedPath = vUsed;
                m_gpuVramTotalPath = vTotal;
            }

            QString hwDir;
            const QDir devHwRoot(devPath + QStringLiteral("/hwmon"));
            const QStringList devHws = devHwRoot.entryList({QStringLiteral("hwmon*")}, QDir::Dirs, QDir::Name);
            if (!devHws.isEmpty()) {
                hwDir = devHwRoot.filePath(devHws.first());
            } else {
                hwDir = fallbackGpuHwmon;
            }
            if (!hwDir.isEmpty()) {
                m_gpuEdgeTempPath = findHwmonInputByLabel(
                    hwDir, QStringLiteral("temp*_input"), {QStringLiteral("edge"), QStringLiteral("gpu")}, true);
                m_gpuHotspotTempPath = findHwmonInputByLabel(
                    hwDir, QStringLiteral("temp*_input"), {QStringLiteral("junction"), QStringLiteral("hotspot")}, false);
                m_gpuMemTempPath = findHwmonInputByLabel(
                    hwDir, QStringLiteral("temp*_input"), {QStringLiteral("mem")}, false);
                if (QFileInfo::exists(hwDir + QStringLiteral("/power1_average"))) {
                    m_gpuPowerPath = hwDir + QStringLiteral("/power1_average");
                } else if (QFileInfo::exists(hwDir + QStringLiteral("/power1_input"))) {
                    m_gpuPowerPath = hwDir + QStringLiteral("/power1_input");
                }
                if (QFileInfo::exists(hwDir + QStringLiteral("/fan1_input"))) {
                    m_gpuFanPath = hwDir + QStringLiteral("/fan1_input");
                }
                m_gpuClockPath = findHwmonInputByLabel(
                    hwDir, QStringLiteral("freq*_input"), {QStringLiteral("sclk")}, true);
            }
            return;
        }
    }

    // 3. Fallback NVIDIA (sondado 1 única vez no arranque)
    const QString nvExe = QStandardPaths::findExecutable(QStringLiteral("nvidia-smi"));
    if (!nvExe.isEmpty()) {
        QProcess probe;
        probe.start(nvExe, {QStringLiteral("--query-gpu=name"), QStringLiteral("--format=csv,noheader")});
        if (probe.waitForFinished(1500) && probe.exitCode() == 0) {
            const QString nvName = QString::fromUtf8(probe.readAllStandardOutput()).trimmed().section(QLatin1Char('\n'), 0, 0).trimmed();
            if (!nvName.isEmpty()) {
                m_gpuBackend = QStringLiteral("nvidia");
                m_nvidiaSmiExe = nvExe;
                m_gpuName = nvName;
                m_hasGpu = true;
                return;
            }
        }
    }

    // 4. Fallback Intel / genérico se hwmon detectado
    if (!fallbackGpuHwmon.isEmpty()) {
        m_gpuBackend = QStringLiteral("hwmon");
        m_hasGpu = true;
        m_gpuName = QStringLiteral("GPU Integrada");
        m_gpuEdgeTempPath = findHwmonInputByLabel(
            fallbackGpuHwmon, QStringLiteral("temp*_input"), {QStringLiteral("edge"), QStringLiteral("gpu")}, true);
    }
}

// ────────────────────────── Amostragem em tempo real ──────────────────────────

void SystemMonitorBackend::pollAll()
{
    m_clockText = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    m_uptimeText = formatUptime(readSystemUptimeSeconds());

    // 1. CPU: uso global + por núcleo + temperatura + frequência média
    {
        QFile statFile(QStringLiteral("/proc/stat"));
        if (statFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const CpuStatSample cur = parseProcStat(statFile.read(16384));
            if (cur.valid) {
                if (m_hasPrevCpuStat && cur.aggregate.total > m_prevCpuStat.aggregate.total) {
                    const quint64 dTotal = cur.aggregate.total - m_prevCpuStat.aggregate.total;
                    const quint64 dIdle = (cur.aggregate.idle >= m_prevCpuStat.aggregate.idle)
                        ? (cur.aggregate.idle - m_prevCpuStat.aggregate.idle) : 0;
                    m_cpuPercent = qBound(0.0, (static_cast<double>(dTotal - qMin(dTotal, dIdle)) * 100.0) / static_cast<double>(dTotal), 100.0);

                    QVariantList cores;
                    const int n = qMin(cur.perCore.size(), m_prevCpuStat.perCore.size());
                    cores.reserve(n);
                    for (int i = 0; i < n; ++i) {
                        const auto &cNow = cur.perCore.at(i);
                        const auto &cPrev = m_prevCpuStat.perCore.at(i);
                        double pct = 0.0;
                        if (cNow.total > cPrev.total) {
                            const quint64 dt = cNow.total - cPrev.total;
                            const quint64 di = (cNow.idle >= cPrev.idle) ? (cNow.idle - cPrev.idle) : 0;
                            pct = qBound(0.0, (static_cast<double>(dt - qMin(dt, di)) * 100.0) / static_cast<double>(dt), 100.0);
                        }
                        cores.append(std::round(pct * 10.0) / 10.0);
                    }
                    m_cpuCorePercents = cores;
                }
                m_prevCpuStat = cur;
                m_hasPrevCpuStat = true;
            }
        }
        double cTemp = 0.0;
        m_hasCpuTemp = readMilliCelsius(m_cpuTempPath, cTemp);
        if (m_hasCpuTemp) {
            m_cpuTempC = cTemp;
        }
        m_cpuFreqMhz = qRound(readAverageCpuFreqMhz());
        pushHistory(m_cpuHist, m_cpuPercent);
    }

    // 2. GPU: leitura instantânea via sysfs/hwmon (AMD/Intel) ou nvidia-smi assíncrono (NVIDIA)
    if (m_gpuBackend == QLatin1String("amd")) {
        quint64 busy = 0;
        if (readUint64File(m_gpuBusyPath, busy)) {
            m_gpuPercent = qBound(0.0, static_cast<double>(busy), 100.0);
        }
        double tEdge = 0.0;
        if (readMilliCelsius(m_gpuEdgeTempPath, tEdge)) {
            m_gpuEdgeTempC = tEdge;
        }
        double tHot = 0.0;
        if (readMilliCelsius(m_gpuHotspotTempPath, tHot)) {
            m_gpuHotspotTempC = tHot;
        }
        double tMem = 0.0;
        if (readMilliCelsius(m_gpuMemTempPath, tMem)) {
            m_gpuMemTempC = tMem;
        }
        quint64 vUsed = 0;
        quint64 vTotal = 0;
        if (readUint64File(m_gpuVramUsedPath, vUsed) && readUint64File(m_gpuVramTotalPath, vTotal) && vTotal > 0) {
            constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
            m_hasGpuVram = true;
            m_gpuVramUsedGb = static_cast<double>(vUsed) / kGiB;
            m_gpuVramTotalGb = static_cast<double>(vTotal) / kGiB;
        }
        quint64 microWatts = 0;
        if (readUint64File(m_gpuPowerPath, microWatts)) {
            m_hasGpuPower = true;
            m_gpuPowerWatts = static_cast<double>(microWatts) / 1000000.0;
        }
        quint64 fanRpm = 0;
        if (readUint64File(m_gpuFanPath, fanRpm)) {
            m_hasGpuFan = true;
            m_gpuFanRpm = static_cast<int>(fanRpm);
        }
        quint64 clockHz = 0;
        if (readUint64File(m_gpuClockPath, clockHz) && clockHz > 0) {
            m_gpuClockMhz = static_cast<int>(clockHz / 1000000ull);
        }
        pushHistory(m_gpuHist, m_gpuPercent);
    } else if (m_gpuBackend == QLatin1String("nvidia")) {
        pollNvidiaGpuAsync();
    } else if (m_gpuBackend == QLatin1String("hwmon")) {
        double tEdge = 0.0;
        if (readMilliCelsius(m_gpuEdgeTempPath, tEdge)) {
            m_gpuEdgeTempC = tEdge;
        }
        pushHistory(m_gpuHist, m_gpuPercent);
    }

    // 3. RAM + Swap (/proc/meminfo)
    {
        QFile memFile(QStringLiteral("/proc/meminfo"));
        if (memFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const MemInfoSample m = parseProcMeminfo(memFile.read(4096));
            if (m.valid) {
                m_ramPercent = m.percent;
                m_ramUsedGb = m.usedGb;
                m_ramTotalGb = m.totalGb;
                m_ramTotalBytes = static_cast<quint64>(m.totalGb * 1024.0 * 1024.0 * 1024.0);
                m_hasSwap = m.hasSwap;
                m_swapPercent = m.swapPercent;
                m_swapUsedGb = m.swapUsedGb;
                m_swapTotalGb = m.swapTotalGb;
                pushHistory(m_ramHist, m_ramPercent);
            }
        }
    }

    // 4. Disco + NVMe (a cada 3 ticks ou no primeiro tick para economizar syscalls statfs)
    if (!m_compactMode && (m_tickCounter % 3 == 0 || m_tickCounter <= 1)) {
        pollDiskMetrics();
    }

    // 5. Rede (/proc/net/dev) usando dt monotônico exato em nanossegundos + proteção contra reset
    if (!m_compactMode) {
        QFile netFile(QStringLiteral("/proc/net/dev"));
        if (netFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const NetDevSample n = parseProcNetDev(netFile.read(8192));
            if (n.valid) {
                if (m_hasPrevNet && m_netClock.isValid()) {
                    const double dtSec = static_cast<double>(m_netClock.nsecsElapsed()) / 1e9;
                    if (dtSec > 0.05) {
                        const double rxRate = (n.rxBytes >= m_prevNetRx)
                            ? static_cast<double>(n.rxBytes - m_prevNetRx) / dtSec : 0.0;
                        const double txRate = (n.txBytes >= m_prevNetTx)
                            ? static_cast<double>(n.txBytes - m_prevNetTx) / dtSec : 0.0;
                        m_netDownBytesPerSec = rxRate;
                        m_netUpBytesPerSec = txRate;
                        m_netDownText = formatRate(rxRate);
                        m_netUpText = formatRate(txRate);
                        pushHistory(m_netDownHist, rxRate);
                        pushHistory(m_netUpHist, txRate);
                    }
                    if (n.rxBytes >= m_sessionBaseRx) {
                        m_netTotalDownText = formatBytes(n.rxBytes - m_sessionBaseRx);
                    }
                    if (n.txBytes >= m_sessionBaseTx) {
                        m_netTotalUpText = formatBytes(n.txBytes - m_sessionBaseTx);
                    }
                } else {
                    m_sessionBaseRx = n.rxBytes;
                    m_sessionBaseTx = n.txBytes;
                }
                m_prevNetRx = n.rxBytes;
                m_prevNetTx = n.txBytes;
                m_netClock.restart();
                m_hasPrevNet = true;
            }
        }
    }

    // 6. Processos (em segundo plano fora da GUI thread, mantendo ticks persistentes para CPU real)
    if (!m_compactMode) {
        scanProcessesAsync();
    }

    ++m_tickCounter;
    emit metricsChanged();
}

void SystemMonitorBackend::pollDiskMetrics()
{
    QList<QStorageInfo> targets;
    const QStorageInfo rootVol(QStringLiteral("/"));
    if (rootVol.isValid() && rootVol.isReady() && rootVol.bytesTotal() > 0) {
        targets.append(rootVol);
    }
    const QStorageInfo homeVol(QDir::homePath());
    if (homeVol.isValid() && homeVol.isReady() && homeVol.bytesTotal() > 0
        && (targets.isEmpty() || homeVol.rootPath() != targets.first().rootPath())) {
        targets.append(homeVol);
    }

    if (!targets.isEmpty()) {
        std::sort(targets.begin(), targets.end(), [](const QStorageInfo &a, const QStorageInfo &b) {
            const double pa = 1.0 - (static_cast<double>(a.bytesAvailable()) / static_cast<double>(a.bytesTotal()));
            const double pb = 1.0 - (static_cast<double>(b.bytesAvailable()) / static_cast<double>(b.bytesTotal()));
            return pa > pb;
        });

        constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
        const QStorageInfo &mainVol = targets.first();
        m_diskMount = mainVol.rootPath();
        m_diskTotalGb = static_cast<double>(mainVol.bytesTotal()) / kGiB;
        m_diskFreeGb = static_cast<double>(mainVol.bytesAvailable()) / kGiB;
        m_diskPercent = qBound(0.0, ((m_diskTotalGb - m_diskFreeGb) * 100.0) / qMax(0.1, m_diskTotalGb), 100.0);

        if (targets.size() > 1) {
            const QStorageInfo &sec = targets.at(1);
            const double secPct = qBound(0.0, (1.0 - (static_cast<double>(sec.bytesAvailable()) / static_cast<double>(sec.bytesTotal()))) * 100.0, 100.0);
            m_secondaryDiskLabel = QStringLiteral("%1: %2%").arg(sec.rootPath()).arg(qRound(secPct));
        } else {
            m_secondaryDiskLabel.clear();
        }
    }

    double maxNvme = 0.0;
    bool foundNvme = false;
    for (const QString &p : std::as_const(m_nvmeTempPaths)) {
        double t = 0.0;
        if (readMilliCelsius(p, t) && t > 0.0 && t < 120.0) {
            maxNvme = foundNvme ? qMax(maxNvme, t) : t;
            foundNvme = true;
        }
    }
    m_hasNvmeTemp = foundNvme;
    if (foundNvme) {
        m_nvmeTempC = maxNvme;
    }
}

void SystemMonitorBackend::pollNvidiaGpuAsync()
{
    if (m_nvidiaPollInFlight || m_nvidiaSmiExe.isEmpty()) {
        return;
    }
    m_nvidiaPollInFlight = true;
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus status) {
        m_nvidiaPollInFlight = false;
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        proc->deleteLater();
        if (status != QProcess::NormalExit || exitCode != 0 || out.isEmpty()) {
            return;
        }
        const QString firstLine = out.section(QLatin1Char('\n'), 0, 0);
        const QStringList cols = firstLine.split(QLatin1Char(','));
        if (cols.size() < 7) {
            return;
        }
        m_gpuName = cols.at(0).trimmed();
        m_gpuPercent = qBound(0.0, cols.at(1).trimmed().toDouble(), 100.0);
        m_gpuEdgeTempC = cols.at(2).trimmed().toDouble();
        const double vUsedMb = cols.at(3).trimmed().toDouble();
        const double vTotalMb = cols.at(4).trimmed().toDouble();
        if (vTotalMb > 0.0) {
            m_hasGpuVram = true;
            m_gpuVramUsedGb = vUsedMb / 1024.0;
            m_gpuVramTotalGb = vTotalMb / 1024.0;
        }
        bool okW = false;
        const double watts = cols.at(5).trimmed().toDouble(&okW);
        if (okW && watts >= 0.0) {
            m_hasGpuPower = true;
            m_gpuPowerWatts = watts;
        }
        bool okClk = false;
        const int clk = cols.at(6).trimmed().toInt(&okClk);
        if (okClk && clk > 0) {
            m_gpuClockMhz = clk;
        }
        pushHistory(m_gpuHist, m_gpuPercent);
        emit metricsChanged();
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError) {
        m_nvidiaPollInFlight = false;
        proc->deleteLater();
    });
    proc->start(m_nvidiaSmiExe, {
        QStringLiteral("--query-gpu=name,utilization.gpu,temperature.gpu,memory.used,memory.total,power.draw,clocks.gr"),
        QStringLiteral("--format=csv,noheader,nounits")
    });
}

void SystemMonitorBackend::scanProcessesAsync()
{
    if (m_procScanInFlight) {
        return;
    }
    m_procScanInFlight = true;

    const QHash<qint64, quint64> prevTicks = m_prevProcTicks;
    const quint64 prevSysTotal = m_prevProcSysTotalTicks;
    const quint64 ramTotalBytes = m_ramTotalBytes;
    QPointer<SystemMonitorBackend> guard = this;

    (void)QtConcurrent::run([guard, prevTicks, prevSysTotal, ramTotalBytes]() {
        quint64 sysTotal = 0;
        {
            QFile sf(QStringLiteral("/proc/stat"));
            if (sf.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const CpuStatSample cs = SystemMonitorBackend::parseProcStat(sf.read(512));
                if (cs.valid) {
                    sysTotal = cs.aggregate.total;
                }
            }
        }
        const quint64 dSys = (prevSysTotal > 0 && sysTotal > prevSysTotal) ? (sysTotal - prevSysTotal) : 0;
        const long pageBytes = ::sysconf(_SC_PAGESIZE);
        const double pageToMb = (pageBytes > 0)
            ? (static_cast<double>(pageBytes) / (1024.0 * 1024.0))
            : (4096.0 / (1024.0 * 1024.0));
        const double totalMemMb = (ramTotalBytes > 0)
            ? (static_cast<double>(ramTotalBytes) / (1024.0 * 1024.0))
            : 1.0;

        QHash<qint64, quint64> nextTicks;
        QList<ProcessSnapshotItem> items;
        int procCount = 0;

        DIR *dir = ::opendir("/proc");
        if (dir) {
            struct dirent *ent = nullptr;
            while ((ent = ::readdir(dir)) != nullptr) {
                if (ent->d_name[0] < '1' || ent->d_name[0] > '9') {
                    continue;
                }
                bool okPid = false;
                const qint64 pid = QByteArray(ent->d_name).toLongLong(&okPid);
                if (!okPid) {
                    continue;
                }
                ++procCount;

                QFile statF(QStringLiteral("/proc/%1/stat").arg(pid));
                if (!statF.open(QIODevice::ReadOnly)) {
                    continue;
                }
                const QByteArray raw = statF.read(512);
                const qsizetype lp = raw.indexOf('(');
                const qsizetype rp = raw.lastIndexOf(')');
                if (lp < 0 || rp <= lp + 1) {
                    continue;
                }
                const QString comm = QString::fromUtf8(raw.mid(lp + 1, rp - lp - 1));
                const QList<QByteArray> fields = raw.mid(rp + 2).split(' ');
                if (fields.size() < 22) {
                    continue;
                }
                const quint64 utime = fields.at(11).toULongLong();
                const quint64 stime = fields.at(12).toULongLong();
                const qint64 rssPages = fields.at(21).toLongLong();
                const quint64 procTicks = utime + stime;
                nextTicks.insert(pid, procTicks);

                double cpuPct = 0.0;
                if (dSys > 0) {
                    const auto it = prevTicks.constFind(pid);
                    if (it != prevTicks.constEnd() && procTicks >= it.value()) {
                        cpuPct = qBound(0.0, (static_cast<double>(procTicks - it.value()) * 100.0) / static_cast<double>(dSys), 100.0);
                    }
                }

                // Memória privada real via /proc/<pid>/statm (resident - shared)
                qint64 privPages = qMax<qint64>(0, rssPages);
                QFile statmF(QStringLiteral("/proc/%1/statm").arg(pid));
                if (statmF.open(QIODevice::ReadOnly)) {
                    const QList<QByteArray> sm = statmF.read(128).trimmed().split(' ');
                    if (sm.size() >= 3) {
                        const qint64 resP = sm.at(1).toLongLong();
                        const qint64 shrP = sm.at(2).toLongLong();
                        if (resP >= shrP) {
                            privPages = resP - shrP;
                        }
                    }
                }

                const double memMb = static_cast<double>(privPages) * pageToMb;
                const double memPct = qBound(0.0, (memMb * 100.0) / totalMemMb, 100.0);
                if (cpuPct < 0.05 && memMb < 4.0) {
                    continue;
                }

                ProcessSnapshotItem row;
                row.pid = pid;
                row.name = resolveProcessDisplayName(pid, comm);
                row.cpuPercent = std::round(cpuPct * 10.0) / 10.0;
                row.memMb = std::round(memMb * 10.0) / 10.0;
                row.memPercent = std::round(memPct * 10.0) / 10.0;
                items.append(std::move(row));
            }
            ::closedir(dir);
        }

        if (!guard) {
            return;
        }
        QMetaObject::invokeMethod(
            guard.data(),
            [guard, nextTicks = std::move(nextTicks), sysTotal, items = std::move(items), procCount]() mutable {
                SystemMonitorBackend *self = guard.data();
                if (!self) {
                    return;
                }
                self->m_procScanInFlight = false;
                self->m_prevProcTicks = std::move(nextTicks);
                self->m_prevProcSysTotalTicks = sysTotal;
                self->m_allProcesses = std::move(items);
                self->m_totalProcessCount = procCount;
                self->rebuildFilteredProcessLists();
            },
            Qt::QueuedConnection);
    });
}

void SystemMonitorBackend::rebuildFilteredProcessLists()
{
    const QString query = m_processFilter.trimmed().toLower();
    QList<const ProcessSnapshotItem *> matching;
    matching.reserve(m_allProcesses.size());
    for (const ProcessSnapshotItem &p : std::as_const(m_allProcesses)) {
        if (query.isEmpty() || p.name.toLower().contains(query) || QString::number(p.pid).contains(query)) {
            matching.append(&p);
        }
    }

    auto toVariantRow = [](const ProcessSnapshotItem *p) {
        QVariantMap m;
        m.insert(QStringLiteral("pid"), p->pid);
        m.insert(QStringLiteral("name"), p->name);
        m.insert(QStringLiteral("cpuPercent"), p->cpuPercent);
        m.insert(QStringLiteral("memPercent"), p->memPercent);
        m.insert(QStringLiteral("memMb"), p->memMb);
        m.insert(QStringLiteral("cpuText"), QStringLiteral("%1%").arg(QString::number(p->cpuPercent, 'f', 1)));
        m.insert(QStringLiteral("memText"),
                 p->memMb >= 1024.0
                     ? QStringLiteral("%1 GB").arg(QString::number(p->memMb / 1024.0, 'f', 2))
                     : QStringLiteral("%1 MB").arg(qRound(p->memMb)));
        return m;
    };

    constexpr int kMaxRows = 12;

    QList<const ProcessSnapshotItem *> byCpu = matching;
    std::partial_sort(byCpu.begin(), byCpu.begin() + qMin<qsizetype>(kMaxRows, byCpu.size()), byCpu.end(),
                      [](const ProcessSnapshotItem *a, const ProcessSnapshotItem *b) {
                          if (!qFuzzyCompare(a->cpuPercent + 1.0, b->cpuPercent + 1.0)) {
                              return a->cpuPercent > b->cpuPercent;
                          }
                          return a->memMb > b->memMb;
                      });
    QVariantList cpuOut;
    const qsizetype nCpu = qMin<qsizetype>(kMaxRows, byCpu.size());
    cpuOut.reserve(nCpu);
    for (qsizetype i = 0; i < nCpu; ++i) {
        cpuOut.append(toVariantRow(byCpu.at(i)));
    }

    QList<const ProcessSnapshotItem *> byRam = matching;
    std::partial_sort(byRam.begin(), byRam.begin() + qMin<qsizetype>(kMaxRows, byRam.size()), byRam.end(),
                      [](const ProcessSnapshotItem *a, const ProcessSnapshotItem *b) {
                          if (!qFuzzyCompare(a->memMb + 1.0, b->memMb + 1.0)) {
                              return a->memMb > b->memMb;
                          }
                          return a->cpuPercent > b->cpuPercent;
                      });
    QVariantList ramOut;
    const qsizetype nRam = qMin<qsizetype>(kMaxRows, byRam.size());
    ramOut.reserve(nRam);
    for (qsizetype i = 0; i < nRam; ++i) {
        ramOut.append(toVariantRow(byRam.at(i)));
    }

    m_topCpuProcesses = std::move(cpuOut);
    m_topRamProcesses = std::move(ramOut);
    emit processesChanged();
}

QVariantList SystemMonitorBackend::normalizeHistory(const QList<double> &buf, double fixedMax)
{
    QVariantList out;
    if (buf.isEmpty()) {
        return out;
    }
    double maxVal = fixedMax;
    if (maxVal <= 0.0) {
        maxVal = 1.0;
        for (double v : buf) {
            if (v > maxVal) {
                maxVal = v;
            }
        }
        maxVal *= 1.12;
    }
    out.reserve(buf.size());
    for (double v : buf) {
        out.append(qBound(0.02, v / maxVal, 1.0));
    }
    return out;
}

void SystemMonitorBackend::pushHistory(QList<double> &buf, double val, int maxCount)
{
    if (buf.size() >= maxCount) {
        buf.removeFirst();
    }
    buf.append(val);
}
