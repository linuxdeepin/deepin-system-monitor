// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sysfs_gpu_provider.h"
#include "system/hwmon_reader.h"
#include "ddlog.h"

#include <QDir>
#include <QFile>
#include <QTextStream>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

using namespace DDLog;

namespace core {
namespace system {

#ifdef ENABLE_AUTO_UNIT_TEST
static const char *kSysfsRoot = "/tmp/sys";
#else
static const char *kSysfsRoot = "/sys";
#endif

namespace {

// 旧版 radeon 驱动不提供 mem_info_vram_*，显存容量只能通过 DRM_IOCTL_RADEON_GEM_INFO 查询。
// 结构与 ioctl 号取自内核 uapi（drm/radeon_drm.h），此处本地定义，避免新增 libdrm 编译依赖。
struct RadeonGemInfo {
    quint64 gartSize;
    quint64 vramSize;
    quint64 vramVisible;
};

constexpr int kDrmIoctlBase = 'd';
constexpr int kDrmCommandBase = 0x40;
constexpr int kRadeonGemInfo = 0x1c;
constexpr unsigned long kIoctlRadeonGemInfo =
        _IOWR(kDrmIoctlBase, kDrmCommandBase + kRadeonGemInfo, struct RadeonGemInfo);

} // namespace

QString SysfsGpuProvider::sysfsRoot()
{
    return QString::fromLatin1(kSysfsRoot);
}

SysfsGpuProvider::SysfsGpuProvider()
    : m_hwmonReader(new HwmonReader())
{
    probeDevices();
}

SysfsGpuProvider::~SysfsGpuProvider()
{
    delete m_hwmonReader;
}

void SysfsGpuProvider::probeDevices()
{
    m_devices.clear();
    QString pciPath = sysfsRoot() + "/bus/pci/devices";
    QDir pciDir(pciPath);
    if (!pciDir.exists()) {
        m_available = false;
        return;
    }
    QStringList bdfs = pciDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &bdf : bdfs) {
        QString drmPath = pciPath + "/" + bdf + "/drm";
        QDir drmDir(drmPath);
        if (drmDir.exists()) {
            QStringList drmEntries = drmDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString &entry : drmEntries) {
                if (entry.startsWith("card") && !entry.contains("-")) {
                    m_devices.append(bdf);
                    break;
                }
            }
        }
        if (!m_devices.contains(bdf)) {
            QString classFile = pciPath + "/" + bdf + "/class";
            QFile f(classFile);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QString cls = QTextStream(&f).readAll().trimmed();
                f.close();
                if (cls.startsWith("0x03")) {
                    m_devices.append(bdf);
                }
            }
        }
    }
    m_available = !m_devices.isEmpty();
}

bool SysfsGpuProvider::isAvailable()
{
    return m_available;
}

QStringList SysfsGpuProvider::discoverDevices()
{
    probeDevices();
    return m_devices;
}

bool SysfsGpuProvider::match(const QString &deviceId)
{
    return m_devices.contains(deviceId);
}

MetricCaps SysfsGpuProvider::capabilities(const QString &deviceId)
{
    // 能力集直接由采集结果推导，保证与 collect() 展示的字段一致
    return collect(deviceId).caps;
}

QString SysfsGpuProvider::findDrmCardPath(const QString &deviceId) const
{
    QString drmPath = sysfsRoot() + "/bus/pci/devices/" + deviceId + "/drm";
    QDir drmDir(drmPath);
    if (!drmDir.exists())
        return {};
    QStringList entries = drmDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        if (entry.startsWith("card") && !entry.contains("-"))
            return drmPath + "/" + entry;
    }
    return {};
}

QString SysfsGpuProvider::readSysfsFile(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QTextStream(&f).readAll().trimmed();
}

qint64 SysfsGpuProvider::readSysfsInt(const QString &path) const
{
    QString val = readSysfsFile(path);
    bool ok = false;
    qint64 result = val.toLongLong(&ok);
    return ok ? result : DeviceStat::NaN_INT64;
}

qint64 SysfsGpuProvider::readRadeonVramSize(const QString &deviceId) const
{
    // 仅当设备没有 mem_info_vram_total 时才需要，amdgpu 走 sysfs 即可
    const QString drmPath = sysfsRoot() + "/bus/pci/devices/" + deviceId + "/drm";
    QDir drmDir(drmPath);
    if (!drmDir.exists())
        return DeviceStat::NaN_INT64;

    // 用 render node：/dev/dri/cardN 需要 DRM master 权限，普通用户拿不到
    const QStringList entries = drmDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        if (!entry.startsWith("renderD"))
            continue;
        const QByteArray devPath = QStringLiteral("/dev/dri/").append(entry).toLocal8Bit();
        const int fd = ::open(devPath.constData(), O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;

        RadeonGemInfo info {};
        const int ret = ::ioctl(fd, kIoctlRadeonGemInfo, &info);
        ::close(fd);
        if (ret == 0 && info.vramSize > 0)
            return static_cast<qint64>(info.vramSize);
    }
    return DeviceStat::NaN_INT64;
}

void SysfsGpuProvider::readHwmonMetrics(const QString &deviceId, DeviceStat &stat) const
{
    QDir hwmonDir(sysfsRoot() + "/bus/pci/devices/" + deviceId + "/hwmon");
    if (!hwmonDir.exists())
        return;

    const QStringList entries = hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        const QString base = hwmonDir.absolutePath() + "/" + entry;

        // freq1_input：核心频率（Hz），radeon / amdgpu / i915 通用
        if (DeviceStat::isNaN(stat.coreFrequency)) {
            const qint64 freq = readSysfsInt(base + "/freq1_input");
            if (!DeviceStat::isNaN(freq) && freq > 0)
                stat.coreFrequency = static_cast<int>(freq / 1000000);
        }

        // freq2_input：显存频率（Hz），仅部分驱动提供（amdgpu）
        if (DeviceStat::isNaN(stat.memFrequency)) {
            const qint64 freq = readSysfsInt(base + "/freq2_input");
            if (!DeviceStat::isNaN(freq) && freq > 0)
                stat.memFrequency = static_cast<int>(freq / 1000000);
        }

        // power1_average：功耗（微瓦），部分驱动只有 power1_input
        if (DeviceStat::isNaN(stat.power)) {
            qint64 power = readSysfsInt(base + "/power1_average");
            if (DeviceStat::isNaN(power))
                power = readSysfsInt(base + "/power1_input");
            if (!DeviceStat::isNaN(power) && power >= 0)
                stat.power = power;
        }
    }
}

MetricCaps SysfsGpuProvider::deriveCaps(const DeviceStat &stat)
{
    MetricCaps caps;

    // 温度由 hwmon 提供，采集时无传感器也只是缺值，声明为可用能力
    caps |= CapTemperature;
    if (!DeviceStat::isNaN(stat.utilization))
        caps |= CapUtilization;
    if (!DeviceStat::isNaN(stat.memUsed))
        caps |= CapMemUsed;
    if (!DeviceStat::isNaN(stat.memTotal))
        caps |= CapMemTotal;
    if (!DeviceStat::isNaN(stat.memUsage))
        caps |= CapMemUsage;
    if (!DeviceStat::isNaN(stat.memAvailable))
        caps |= CapMemAvailable;
    if (!DeviceStat::isNaN(stat.coreFrequency))
        caps |= CapCoreFreq;
    if (!DeviceStat::isNaN(stat.memFrequency))
        caps |= CapMemFreq;
    if (!DeviceStat::isNaN(stat.power))
        caps |= CapPower;
    // 只有真读到链路信息才声明，否则 UI 会拼出 " × "
    if (!stat.linkSpeed.isEmpty() && !stat.linkWidth.isEmpty())
        caps |= CapPcieLink;

    return caps;
}

DeviceStat SysfsGpuProvider::collect(const QString &deviceId)
{
    DeviceStat stat;
    stat.deviceId = deviceId;

    QString pciBase = sysfsRoot() + "/bus/pci/devices/" + deviceId;

    stat.linkSpeed = readSysfsFile(pciBase + "/current_link_speed");
    stat.linkWidth = readSysfsFile(pciBase + "/current_link_width");

    double temp = m_hwmonReader->readDeviceTemperature(deviceId);
    if (!std::isnan(temp))
        stat.temperature = temp;

    // Read DRM-based GPU metrics (amdgpu / i915)
    QString cardPath = findDrmCardPath(deviceId);
    if (!cardPath.isEmpty()) {
        // amdgpu: gpu_busy_percent
        qint64 busyVal = readSysfsInt(cardPath + "/gpu_busy_percent");
        if (busyVal != DeviceStat::NaN_INT64 && busyVal >= 0 && busyVal <= 100)
            stat.utilization = static_cast<int>(busyVal);

        // amdgpu: VRAM memory info
        qint64 vramUsed = readSysfsInt(cardPath + "/device/mem_info_vram_used");
        qint64 vramTotal = readSysfsInt(cardPath + "/device/mem_info_vram_total");
        if (vramUsed != DeviceStat::NaN_INT64 && vramUsed >= 0)
            stat.memUsed = vramUsed;
        if (vramTotal != DeviceStat::NaN_INT64 && vramTotal > 0)
            stat.memTotal = vramTotal;

        // i915: gt_cur_freq_mhz
        qint64 freqVal = readSysfsInt(cardPath + "/gt_cur_freq_mhz");
        if (freqVal != DeviceStat::NaN_INT64 && freqVal > 0)
            stat.coreFrequency = static_cast<int>(freqVal);
    }

    // 旧版 radeon 驱动：显存总量只能通过 DRM ioctl 取
    if (DeviceStat::isNaN(stat.memTotal)) {
        const qint64 vramSize = readRadeonVramSize(deviceId);
        if (!DeviceStat::isNaN(vramSize) && vramSize > 0)
            stat.memTotal = vramSize;
    }

    // 频率 / 功耗：hwmon（radeon、amdgpu 都提供 freq1_input，amdgpu 额外提供 power1_average）
    readHwmonMetrics(deviceId, stat);

    if (!DeviceStat::isNaN(stat.memUsed) && !DeviceStat::isNaN(stat.memTotal) && stat.memTotal > 0) {
        stat.memUsage = static_cast<int>((stat.memUsed * 100) / stat.memTotal);
        stat.memAvailable = stat.memTotal - stat.memUsed;
    }

    stat.caps = deriveCaps(stat);
    stat.valid = true;

    return stat;
}

} // namespace system
} // namespace core
