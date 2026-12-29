// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hwmon_reader.h"
#include "ddlog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QRegularExpression>
#include <cmath>

using namespace DDLog;

namespace core {
namespace system {

#ifdef QT_DEBUG
static const char *kSysfsRoot = "/tmp/sys";
#else
static const char *kSysfsRoot = "/sys";
#endif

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

QString HwmonReader::resolvePciBdf(const QString &hwmonDeviceLink) const
{
    QFileInfo info(hwmonDeviceLink);
    QString resolved = info.canonicalFilePath();
    if (resolved.contains("/pci")) {
        int idx = resolved.lastIndexOf('/');
        QString last = resolved.mid(idx + 1);
        QRegularExpression bdfRe("[0-9a-f]{4}:[0-9a-f]{2}:[0-9a-f]{2}\\.[0-9a-f]");
        QRegularExpressionMatch match = bdfRe.match(resolved);
        if (match.hasMatch())
            return match.captured(0);
        return last;
    }
    return {};
}

double HwmonReader::readHwmonTemp(const QString &hwmonPath) const
{
    QDir dir(hwmonPath);
    if (!dir.exists())
        return std::numeric_limits<double>::quiet_NaN();

    QStringList entries = dir.entryList(QStringList() << "temp*_input", QDir::Files);
    for (const QString &tempInput : entries) {
        QString baseName = tempInput;
        baseName.chop(6); // remove "_input"
        QString faultFile = hwmonPath + "/" + baseName + "_fault";
        if (QFile::exists(faultFile)) {
            QString faultVal = readSysfsFile(faultFile);
            if (faultVal == "1")
                continue;
        }

        QString valStr = readSysfsFile(hwmonPath + "/" + tempInput);
        bool ok = false;
        double val = valStr.toDouble(&ok);
        if (ok && val >= -1000) {
            return val / 1000.0;
        }
    }
    return std::numeric_limits<double>::quiet_NaN();
}

double HwmonReader::readDeviceTemperature(const QString &pciBdf) const
{
    QString hwmonBase = sysfsRoot() + "/class/hwmon";
    QDir hwmonDir(hwmonBase);
    if (!hwmonDir.exists())
        return std::numeric_limits<double>::quiet_NaN();

    QStringList hwmonEntries = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &hwmonX : hwmonEntries) {
        QString hwmonPath = hwmonBase + "/" + hwmonX;
        QString deviceLink = hwmonPath + "/device";
        QFileInfo linkInfo(deviceLink);
        if (linkInfo.exists() || linkInfo.isSymLink()) {
            QString resolvedBdf = resolvePciBdf(deviceLink);
            if (!resolvedBdf.isEmpty() && resolvedBdf == pciBdf) {
                return readHwmonTemp(hwmonPath);
            }
        }
        // fallback: name matching
        QString name = readSysfsFile(hwmonPath + "/name");
        if (!name.isEmpty() && (name.contains("radeon") || name.contains("amdgpu") || name.contains("nouveau") || name.contains("npu"))) {
            // Check if device link matches
            QString resolvedBdf = resolvePciBdf(deviceLink);
            if (resolvedBdf == pciBdf)
                return readHwmonTemp(hwmonPath);
        }
    }
    return std::numeric_limits<double>::quiet_NaN();
}

double HwmonReader::readCpuTemperature() const
{
    QString hwmonBase = sysfsRoot() + "/class/hwmon";
    QDir hwmonDir(hwmonBase);
    if (!hwmonDir.exists())
        return std::numeric_limits<double>::quiet_NaN();

    QStringList hwmonEntries = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &hwmonX : hwmonEntries) {
        QString hwmonPath = hwmonBase + "/" + hwmonX;
        QString name = readSysfsFile(hwmonPath + "/name");
        if (name == "coretemp" || name == "k10temp" || name == "cpu_thermal" || name == "acpitz") {
            double temp = readHwmonTemp(hwmonPath);
            if (!std::isnan(temp))
                return temp;
        }
    }
    return std::numeric_limits<double>::quiet_NaN();
}

double HwmonReader::readMemTemperature() const
{
    QString hwmonBase = sysfsRoot() + "/class/hwmon";
    QDir hwmonDir(hwmonBase);
    if (!hwmonDir.exists())
        return std::numeric_limits<double>::quiet_NaN();

    QStringList hwmonEntries = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &hwmonX : hwmonEntries) {
        QString hwmonPath = hwmonBase + "/" + hwmonX;
        QString name = readSysfsFile(hwmonPath + "/name");
        if (name == "dram" || name.contains("dimm") || name.contains("memory")) {
            double temp = readHwmonTemp(hwmonPath);
            if (!std::isnan(temp))
                return temp;
        }
        // Check temp labels for dram
        QDir dir(hwmonPath);
        QStringList labelFiles = dir.entryList(QStringList() << "temp*_label", QDir::Files);
        for (const QString &labelFile : labelFiles) {
            QString label = readSysfsFile(hwmonPath + "/" + labelFile);
            if (label.contains("dram", Qt::CaseInsensitive) || label.contains("mem", Qt::CaseInsensitive)) {
                QString baseName = labelFile;
                baseName.chop(6); // remove "_label"
                QString faultFile = hwmonPath + "/" + baseName + "_fault";
                if (QFile::exists(faultFile)) {
                    QString faultVal = readSysfsFile(faultFile);
                    if (faultVal == "1")
                        continue;
                }
                QString valStr = readSysfsFile(hwmonPath + "/" + baseName + "_input");
                bool ok = false;
                double val = valStr.toDouble(&ok);
                if (ok)
                    return val / 1000.0;
            }
        }
    }
    return std::numeric_limits<double>::quiet_NaN();
}


double HwmonReader::readDiskTemperature(const QString &deviceName) const
{
    QString hwmonBase = sysfsRoot() + "/class/hwmon";
    QDir hwmonDir(hwmonBase);
    if (!hwmonDir.exists())
        return std::numeric_limits<double>::quiet_NaN();

    QStringList hwmonEntries = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &hwmonX : hwmonEntries) {
        QString hwmonPath = hwmonBase + "/" + hwmonX;
        QString name = readSysfsFile(hwmonPath + "/name");
        // drivetemp, nvme, or temp-based hwmon for disk devices
        if (name == "drivetemp" || name == "nvme" || name.contains("temp")) {
            QString deviceLink = hwmonPath + "/device";
            QFileInfo linkInfo(deviceLink);
            if (linkInfo.exists() || linkInfo.isSymLink()) {
                QString resolved = linkInfo.canonicalFilePath();
                // Check if the device link contains the disk device name
                if (resolved.contains(deviceName, Qt::CaseInsensitive) ||
                    resolved.contains(QRegularExpression(deviceName + "[0-9]*$", QRegularExpression::CaseInsensitiveOption))) {
                    return readHwmonTemp(hwmonPath);
                }
            }
            // Fallback: check temp_label for disk name
            QDir dir(hwmonPath);
            QStringList labelFiles = dir.entryList(QStringList() << "temp*_label", QDir::Files);
            for (const QString &labelFile : labelFiles) {
                QString label = readSysfsFile(hwmonPath + "/" + labelFile);
                if (label.contains("disk", Qt::CaseInsensitive) ||
                    label.contains("drive", Qt::CaseInsensitive)) {
                    QString baseName = labelFile;
                    baseName.chop(6);
                    QString valStr = readSysfsFile(hwmonPath + "/" + baseName + "_input");
                    bool ok = false;
                    double val = valStr.toDouble(&ok);
                    if (ok && val >= -1000)
                        return val / 1000.0;
                }
            }
        }
    }
    return std::numeric_limits<double>::quiet_NaN();
}

double HwmonReader::readNetifTemperature(const QString &ifaceName) const
{
    QString hwmonBase = sysfsRoot() + "/class/hwmon";
    QDir hwmonDir(hwmonBase);
    if (!hwmonDir.exists())
        return std::numeric_limits<double>::quiet_NaN();

    QStringList hwmonEntries = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &hwmonX : hwmonEntries) {
        QString hwmonPath = hwmonBase + "/" + hwmonX;
        QString deviceLink = hwmonPath + "/device";
        QFileInfo linkInfo(deviceLink);
        if (linkInfo.exists() || linkInfo.isSymLink()) {
            QString resolved = linkInfo.canonicalFilePath();
            if (resolved.contains(ifaceName, Qt::CaseInsensitive)) {
                return readHwmonTemp(hwmonPath);
            }
        }
        // Fallback: check name field
        QString name = readSysfsFile(hwmonPath + "/name");
        if (name.contains(ifaceName, Qt::CaseInsensitive)) {
            return readHwmonTemp(hwmonPath);
        }
    }
    return std::numeric_limits<double>::quiet_NaN();
}

} // namespace system
} // namespace core
