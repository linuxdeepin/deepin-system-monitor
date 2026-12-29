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
// 单测用 HwmonReader::sysfsRoot() 在 /tmp/sys 下构造假 sysfs 树，避免依赖真实硬件
const char *kSysfsRoot = "/tmp/sys";
#else
const char *kSysfsRoot = "/sys";
#endif

// 传感器原始读数（毫摄氏度）的有效区间。
// 0 表示该通道未接传感器/未使能（如 nct67xx 上空置的 DIMM 通道），
// 超大值是驱动未换算或异常读数（如 nct67xx 的 TSI 通道 3892313987），
// 两者都不应作为温度展示。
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

// 对满足条件的读数求平均；没有匹配项时返回 NaN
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

    // 按传感器编号排序，保证 temp2 排在 temp10 之前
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
        // 路径上可能有多层 BDF（根端口 0000:00:01.0 → 设备 0000:01:00.0），
        // 取最后一个才是该 hwmon 所属设备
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

        // 优先整体温度（amdgpu 的 edge / nvme 的 Composite），否则取第一个有效读数
        const double overall = averageWhere(readings, [](const TempReading &r) {
            return labelHasAny(r.label, { QStringLiteral("edge"), QStringLiteral("composite") });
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
    // coretemp / k10temp / cpu_thermal 是 CPU 专用温度驱动；
    // acpitz 只是 ACPI 温区（可能是主板/机箱温度），放最后兜底。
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

        // 1) 优先取整颗 CPU 的 package 温度（coretemp 的 "Package id N"）
        const double packageTemp = averageWhere(readings, [](const TempReading &r) {
            return r.label.contains(QStringLiteral("package"), Qt::CaseInsensitive);
        });
        if (!std::isnan(packageTemp))
            return packageTemp;

        // 2) AMD k10temp 没有 package 标签，Tdie 才是真实温度，Tctl 带偏移量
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

        // 3) 没有 package 总温度时，取所有核心温度的平均值（如 "Core 0" ~ "Core 7"）
        const double coreTemp = averageWhere(readings, [](const TempReading &r) {
            return labelHasAny(r.label, { QStringLiteral("core"), QStringLiteral("cpu") });
        });
        if (!std::isnan(coreTemp))
            return coreTemp;

        // 4) 没有任何标签（acpitz、部分 ARM 平台）时取全部有效读数的平均值
        const double anyTemp = averageWhere(readings, [](const TempReading &) { return true; });
        if (!std::isnan(anyTemp))
            return anyTemp;
    }
    return kNaN;
}

double HwmonReader::readMemTemperature() const
{
    const QStringList paths = hwmonPaths();

    // 1) 专用内存温度驱动（如 dram / dimm / memory）
    for (const QString &hwmonPath : paths) {
        const QString name = readSysfsFile(hwmonPath + "/name");
        if (!labelHasAny(name, { QStringLiteral("dram"), QStringLiteral("dimm"), QStringLiteral("memory") }))
            continue;

        const double temp = averageWhere(readTemps(hwmonPath), [](const TempReading &) { return true; });
        if (!std::isnan(temp))
            return temp;
    }

    // 2) 主板 SuperIO 上的内存通道（如 nct67xx 的 "Agent0 Dimm0"）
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

    // /sys/class/block/<dev> 的真实路径，用于与 hwmon 的 device 链接做包含关系判断：
    // nvme 为 .../nvme/nvme0/nvme0n1，drivetemp 为 .../0:0:0:0/block/sda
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

        // 磁盘温度优先取整体温度（nvme 的 Composite、drivetemp 的 Drive_Temp）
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
