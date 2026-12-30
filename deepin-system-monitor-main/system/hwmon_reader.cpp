// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hwmon_reader.h"
#include "ddlog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

using namespace DDLog;

namespace core {
namespace system {

namespace {

#ifdef ENABLE_AUTO_UNIT_TEST
// Unit tests build a fake sysfs tree under /tmp/sys via HwmonReader::sysfsRoot()
const char *kSysfsRoot = "/tmp/sys";
#else
const char *kSysfsRoot = "/sys";
#endif

// Valid range for raw sensor readings (millidegrees Celsius).
// 0 means the channel has no sensor / is disabled (e.g. an unused DIMM channel on nct67xx),
// huge values are unconverted or bogus readings (e.g. nct67xx TSI channel 3892313987),
// neither should be shown as a temperature.
constexpr qint64 kMinValidTempRaw = 1;
constexpr qint64 kMaxValidTempRaw = 150000; // 150 °C

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

bool isValidTempRaw(qint64 raw)
{
    return raw >= kMinValidTempRaw && raw <= kMaxValidTempRaw;
}

bool labelHasAny(const QString &label, const QStringList &keywords)
{
    for (const QString &keyword : keywords) {
        if (label.contains(keyword, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

// Average the readings matching pred; returns NaN when nothing matches
template<typename Predicate>
double averageWhere(const QList<HwmonReader::TempReading> &readings, Predicate pred)
{
    double sum = 0.0;
    int count = 0;
    for (const HwmonReader::TempReading &reading : readings) {
        if (!pred(reading))
            continue;
        sum += reading.value;
        ++count;
    }
    return count > 0 ? sum / count : kNaN;
}

} // namespace

QString HwmonReader::sysfsRoot()
{
    return QString::fromLatin1(kSysfsRoot);
}

HwmonReader::HwmonReader()
{
}

QString HwmonReader::readSysfsFile(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QTextStream(&f).readAll().trimmed();
}

QStringList HwmonReader::hwmonPaths() const
{
    const QString hwmonBase = sysfsRoot() + "/class/hwmon";
    QDir hwmonDir(hwmonBase);
    if (!hwmonDir.exists())
        return {};

    QStringList paths;
    const QStringList entries = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &entry : entries)
        paths << hwmonBase + "/" + entry;
    return paths;
}

QList<HwmonReader::TempReading> HwmonReader::readTemps(const QString &hwmonPath) const
{
    QList<TempReading> readings;
    QDir dir(hwmonPath);
    if (!dir.exists())
        return readings;

    const QRegularExpression tempInputRe(QStringLiteral("^temp(\\d+)_input$"));
    const QStringList entries = dir.entryList(QStringList() << "temp*_input", QDir::Files, QDir::Name);

    // Sort by sensor index so temp2 comes before temp10
    QList<QPair<int, QString>> candidates;
    for (const QString &tempInput : entries) {
        const QRegularExpressionMatch match = tempInputRe.match(tempInput);
        if (!match.hasMatch())
            continue;
        candidates.append({ match.captured(1).toInt(), tempInput });
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const QPair<int, QString> &a, const QPair<int, QString> &b) { return a.first < b.first; });

    for (const QPair<int, QString> &candidate : candidates) {
        const QString &tempInput = candidate.second;
        QString baseName = tempInput;
        baseName.chop(6); // remove "_input"

        if (readSysfsFile(hwmonPath + "/" + baseName + "_fault") == QLatin1String("1"))
            continue;

        bool ok = false;
        const qint64 raw = readSysfsFile(hwmonPath + "/" + tempInput).toLongLong(&ok);
        if (!ok || !isValidTempRaw(raw))
            continue;

        readings.append({ readSysfsFile(hwmonPath + "/" + baseName + "_label"), raw / 1000.0 });
    }
    return readings;
}

double HwmonReader::readHwmonTemp(const QString &hwmonPath) const
{
    const QList<TempReading> readings = readTemps(hwmonPath);
    return readings.isEmpty() ? kNaN : readings.first().value;
}

QString HwmonReader::resolvePciBdf(const QString &hwmonDeviceLink) const
{
    QFileInfo info(hwmonDeviceLink);
    QString resolved = info.canonicalFilePath();
    if (resolved.contains("/pci")) {
        // The path may contain several BDFs (root port 0000:00:01.0 -> device 0000:01:00.0),
        // the last one is the device this hwmon belongs to
        QRegularExpression bdfRe("[0-9a-f]{4}:[0-9a-f]{2}:[0-9a-f]{2}\\.[0-9a-f]");
        QRegularExpressionMatchIterator it = bdfRe.globalMatch(resolved);
        QString lastBdf;
        while (it.hasNext())
            lastBdf = it.next().captured(0);
        if (!lastBdf.isEmpty())
            return lastBdf;
        int idx = resolved.lastIndexOf('/');
        return resolved.mid(idx + 1);
    }
    return {};
}

double HwmonReader::readDeviceTemperature(const QString &pciBdf) const
{
    if (pciBdf.isEmpty())
        return kNaN;

    for (const QString &hwmonPath : hwmonPaths()) {
        const QString resolvedBdf = resolvePciBdf(hwmonPath + "/device");
        if (resolvedBdf.isEmpty() || resolvedBdf != pciBdf)
            continue;

        const QList<TempReading> readings = readTemps(hwmonPath);
        if (readings.isEmpty())
            continue;

        // Prefer the overall temperature (amdgpu edge / nvme Composite), otherwise the first valid reading
        const double overall = averageWhere(readings, [](const TempReading &r) {
            return labelHasAny(r.label, { QStringLiteral("edge"), QStringLiteral("composite"),
                                          QStringLiteral("junction"), QStringLiteral("hotspot") });
        });
        if (!std::isnan(overall))
            return overall;

        const double any = averageWhere(readings, [](const TempReading &) { return true; });
        if (!std::isnan(any))
            return any;
    }
    return kNaN;
}

double HwmonReader::readCpuTemperature() const
{
    // coretemp / k10temp / cpu_thermal are CPU-specific temperature drivers;
    // acpitz is only an ACPI zone (may be board/chassis), used as the last resort.
    static const QStringList kCpuDrivers = { QStringLiteral("coretemp"),
                                             QStringLiteral("k10temp"),
                                             QStringLiteral("cpu_thermal"),
                                             QStringLiteral("acpitz") };

    const QStringList paths = hwmonPaths();
    for (const QString &driver : kCpuDrivers) {
        QList<TempReading> readings;
        for (const QString &hwmonPath : paths) {
            if (readSysfsFile(hwmonPath + "/name") != driver)
                continue;
            readings.append(readTemps(hwmonPath));
        }
        if (readings.isEmpty())
            continue;

        // 1) Prefer the package temperature of the whole CPU (coretemp "Package id N")
        const double packageTemp = averageWhere(readings, [](const TempReading &r) {
            return r.label.contains(QStringLiteral("package"), Qt::CaseInsensitive);
        });
        if (!std::isnan(packageTemp))
            return packageTemp;

        // 2) AMD k10temp has no package label: Tdie is the real temperature, Tctl carries an offset
        const double dieTemp = averageWhere(readings, [](const TempReading &r) {
            return r.label.compare(QStringLiteral("tdie"), Qt::CaseInsensitive) == 0;
        });
        if (!std::isnan(dieTemp))
            return dieTemp;
        const double tctlTemp = averageWhere(readings, [](const TempReading &r) {
            return r.label.compare(QStringLiteral("tctl"), Qt::CaseInsensitive) == 0;
        });
        if (!std::isnan(tctlTemp))
            return tctlTemp;

        // 3) Without a package temperature, average all core temperatures (e.g. "Core 0" ~ "Core 7")
        const double coreTemp = averageWhere(readings, [](const TempReading &r) {
            return labelHasAny(r.label, { QStringLiteral("core"), QStringLiteral("cpu") });
        });
        if (!std::isnan(coreTemp))
            return coreTemp;

        // 4) Without any label (acpitz, some ARM platforms), average all valid readings
        const double anyTemp = averageWhere(readings, [](const TempReading &) { return true; });
        if (!std::isnan(anyTemp))
            return anyTemp;
    }
    return kNaN;
}

double HwmonReader::readMemTemperature() const
{
    const QStringList paths = hwmonPaths();

    // 1) Dedicated memory temperature drivers (dram / dimm / memory)
    for (const QString &hwmonPath : paths) {
        const QString name = readSysfsFile(hwmonPath + "/name");
        if (!labelHasAny(name, { QStringLiteral("dram"), QStringLiteral("dimm"), QStringLiteral("memory") }))
            continue;

        const double temp = averageWhere(readTemps(hwmonPath), [](const TempReading &) { return true; });
        if (!std::isnan(temp))
            return temp;
    }

    // 2) Memory channels on board SuperIO (e.g. nct67xx "Agent0 Dimm0")
    QList<TempReading> dimmReadings;
    for (const QString &hwmonPath : paths) {
        const QList<TempReading> readings = readTemps(hwmonPath);
        for (const TempReading &reading : readings) {
            if (labelHasAny(reading.label, { QStringLiteral("dimm"), QStringLiteral("dram"), QStringLiteral("mem") }))
                dimmReadings.append(reading);
        }
    }
    if (!dimmReadings.isEmpty())
        return averageWhere(dimmReadings, [](const TempReading &) { return true; });

    return kNaN;
}

double HwmonReader::readDiskTemperature(const QString &deviceName) const
{
    if (deviceName.isEmpty())
        return kNaN;

    // Real path of /sys/class/block/<dev>, compared against the hwmon device link:
    // nvme is .../nvme/nvme0/nvme0n1, drivetemp is .../0:0:0:0/block/sda
    const QString blockPath = QFileInfo(sysfsRoot() + "/class/block/" + deviceName).canonicalFilePath();

    for (const QString &hwmonPath : hwmonPaths()) {
        const QString resolved = QFileInfo(hwmonPath + "/device").canonicalFilePath();
        if (resolved.isEmpty())
            continue;

        const bool byPath = !blockPath.isEmpty()
                && (blockPath == resolved || blockPath.startsWith(resolved + QLatin1Char('/')));
        const bool byName = resolved.contains(deviceName, Qt::CaseInsensitive)
                || deviceName.startsWith(QFileInfo(resolved).fileName(), Qt::CaseInsensitive);
        if (!byPath && !byName)
            continue;

        const QList<TempReading> readings = readTemps(hwmonPath);
        if (readings.isEmpty())
            continue;

        // Prefer the overall disk temperature (nvme Composite, drivetemp Drive_Temp)
        const double overall = averageWhere(readings, [](const TempReading &r) {
            return labelHasAny(r.label, { QStringLiteral("composite"), QStringLiteral("drive"), QStringLiteral("disk") });
        });
        if (!std::isnan(overall))
            return overall;

        const double any = averageWhere(readings, [](const TempReading &) { return true; });
        if (!std::isnan(any))
            return any;
    }
    return kNaN;
}

double HwmonReader::readNetifTemperature(const QString &ifaceName) const
{
    if (ifaceName.isEmpty())
        return kNaN;

    const QString netPath = QFileInfo(sysfsRoot() + "/class/net/" + ifaceName).canonicalFilePath();

    for (const QString &hwmonPath : hwmonPaths()) {
        const QString resolved = QFileInfo(hwmonPath + "/device").canonicalFilePath();
        const QString name = readSysfsFile(hwmonPath + "/name");

        const bool byPath = !netPath.isEmpty() && !resolved.isEmpty()
                && netPath.startsWith(resolved + QLatin1Char('/'));
        const bool byName = (!resolved.isEmpty() && resolved.contains(ifaceName, Qt::CaseInsensitive))
                || name.contains(ifaceName, Qt::CaseInsensitive);
        if (!byPath && !byName)
            continue;

        const double temp = averageWhere(readTemps(hwmonPath), [](const TempReading &) { return true; });
        if (!std::isnan(temp))
            return temp;
    }
    return kNaN;
}

} // namespace system
} // namespace core
