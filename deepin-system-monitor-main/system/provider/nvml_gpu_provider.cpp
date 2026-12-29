// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "nvml_gpu_provider.h"
#include "provider_factory.h"
#include "sysfs_gpu_provider.h"
#include "ddlog.h"

#include <dlfcn.h>

using namespace DDLog;

namespace core {
namespace system {

// ---- NVML type layouts (from the NVIDIA headers; local so NVML stays optional) ----

namespace {

struct NvmlPciInfo {
    unsigned int domain;
    unsigned int bus;
    unsigned int device;
    unsigned int pciDeviceId;
    unsigned int pciSubSystemId;
    unsigned int function;
};

struct NvmlUtilization {
    unsigned int gpu;
    unsigned int memory;
};

struct NvmlMemory {
    unsigned long long total;
    unsigned long long free;
    unsigned long long used;
};

// nvmlClockId_t / nvmlClockType_t
constexpr int kClockGraphics = 0;
constexpr int kClockSm = 1;
constexpr int kClockMemory = 2;
// nvmlTemperatureSensors_t
constexpr int kTemperatureGpu = 0;

// nvmlDeviceGetName writes at most NVML_DEVICE_NAME_BUFFER_SIZE (64) characters
constexpr int kDeviceNameSize = 64;

} // namespace

NvmlGpuProvider::NvmlGpuProvider()
    : m_sysfsProvider(new SysfsGpuProvider())
{
    m_available = tryLoadNvml();
}

NvmlGpuProvider::~NvmlGpuProvider()
{
    unloadNvml();
    delete m_sysfsProvider;
}

bool NvmlGpuProvider::tryLoadNvml()
{
    const char *sonames[] = {"libnvidia-ml.so.1", "libnvidia-ml.so", nullptr};
    for (int i = 0; sonames[i]; ++i) {
        m_nvmlLib = dlopen(sonames[i], RTLD_LAZY | RTLD_LOCAL);
        if (m_nvmlLib) {
            typedef int (*nvmlInit_t)(void);
            auto nvmlInit = reinterpret_cast<nvmlInit_t>(dlsym(m_nvmlLib, "nvmlInit_v2"));
            if (!nvmlInit)
                nvmlInit = reinterpret_cast<nvmlInit_t>(dlsym(m_nvmlLib, "nvmlInit"));
            if (nvmlInit && nvmlInit() == 0) {
                m_initialized = true;
                break;
            }
            dlclose(m_nvmlLib);
            m_nvmlLib = nullptr;
        }
    }
    if (!m_initialized)
        return false;

    // Resolve all symbols once so collect() does not dlsym on every sample
    getCount = reinterpret_cast<GetCountFn>(dlsym(m_nvmlLib, "nvmlDeviceGetCount_v2"));
    if (!getCount)
        getCount = reinterpret_cast<GetCountFn>(dlsym(m_nvmlLib, "nvmlDeviceGetCount"));
    getHandle = reinterpret_cast<GetHandleFn>(dlsym(m_nvmlLib, "nvmlDeviceGetHandleByIndex_v2"));
    if (!getHandle)
        getHandle = reinterpret_cast<GetHandleFn>(dlsym(m_nvmlLib, "nvmlDeviceGetHandleByIndex"));
    getPciInfo = reinterpret_cast<GetPciInfoFn>(dlsym(m_nvmlLib, "nvmlDeviceGetPciInfo_v3"));
    if (!getPciInfo)
        getPciInfo = reinterpret_cast<GetPciInfoFn>(dlsym(m_nvmlLib, "nvmlDeviceGetPciInfo_v2"));
    if (!getPciInfo)
        getPciInfo = reinterpret_cast<GetPciInfoFn>(dlsym(m_nvmlLib, "nvmlDeviceGetPciInfo"));
    getName = reinterpret_cast<GetNameFn>(dlsym(m_nvmlLib, "nvmlDeviceGetName"));
    getUtil = reinterpret_cast<GetUtilFn>(dlsym(m_nvmlLib, "nvmlDeviceGetUtilizationRates"));
    getMem = reinterpret_cast<GetMemFn>(dlsym(m_nvmlLib, "nvmlDeviceGetMemoryInfo"));
    getTemp = reinterpret_cast<GetTempFn>(dlsym(m_nvmlLib, "nvmlDeviceGetTemperature"));
    getPower = reinterpret_cast<GetPowerFn>(dlsym(m_nvmlLib, "nvmlDeviceGetPowerUsage"));
    getClockInfo = reinterpret_cast<GetClockFn>(dlsym(m_nvmlLib, "nvmlDeviceGetClockInfo"));
    getLinkGen = reinterpret_cast<GetUintFn>(dlsym(m_nvmlLib, "nvmlDeviceGetCurrPcieLinkGeneration"));
    getLinkWidth = reinterpret_cast<GetUintFn>(dlsym(m_nvmlLib, "nvmlDeviceGetCurrPcieLinkWidth"));

    if (!getCount || !getHandle)
        return false;
    return true;
}

void NvmlGpuProvider::unloadNvml()
{
    if (m_initialized && m_nvmlLib) {
        typedef int (*nvmlShutdown_t)(void);
        auto shutdown = reinterpret_cast<nvmlShutdown_t>(dlsym(m_nvmlLib, "nvmlShutdown"));
        if (shutdown)
            shutdown();
        m_initialized = false;
    }
    if (m_nvmlLib) {
        dlclose(m_nvmlLib);
        m_nvmlLib = nullptr;
    }
}

bool NvmlGpuProvider::isAvailable()
{
    return m_available;
}

QStringList NvmlGpuProvider::discoverDevices()
{
    m_devices = m_sysfsProvider->discoverDevices();
    return m_devices;
}

bool NvmlGpuProvider::match(const QString &deviceId)
{
    return m_available && m_devices.contains(deviceId);
}

MetricCaps NvmlGpuProvider::capabilities(const QString &deviceId)
{
    Q_UNUSED(deviceId)
    MetricCaps caps;
    if (!m_available)
        return caps;
    caps |= CapUtilization;
    caps |= CapMemUsage;
    caps |= CapMemTotal;
    caps |= CapMemUsed;
    caps |= CapMemAvailable;
    caps |= CapCoreFreq;
    caps |= CapMemFreq;
    caps |= CapPower;
    caps |= CapPcieLink;
    return caps;
}

DeviceStat NvmlGpuProvider::collect(const QString &deviceId)
{
    DeviceStat stat;
    stat.deviceId = deviceId;

    if (!m_available || !m_initialized || !getCount || !getHandle) {
        stat.valid = false;
        return stat;
    }

    unsigned int count = 0;
    if (getCount(&count) != 0) {
        stat.valid = false;
        return stat;
    }

    for (unsigned int i = 0; i < count; ++i) {
        void *handle = nullptr;
        if (getHandle(i, &handle) != 0)
            continue;

        // Match the sysfs BDF against the NVML PCI info (domain:bus:device.function)
        if (getPciInfo) {
            NvmlPciInfo pciInfo {};
            if (getPciInfo(handle, &pciInfo) == 0) {
                const QString bdf = QStringLiteral("%1:%2:%3.%4")
                        .arg(pciInfo.domain, 4, 16, QChar('0'))
                        .arg(pciInfo.bus, 2, 16, QChar('0'))
                        .arg(pciInfo.device, 2, 16, QChar('0'))
                        .arg(pciInfo.function);
                if (bdf != deviceId)
                    continue;
            }
        }

        // Marketing name from the driver beats the pci.ids placeholder
        if (getName) {
            char name[kDeviceNameSize] = {};
            if (getName(handle, name, kDeviceNameSize) == 0 && name[0] != '\0')
                stat.productName = QString::fromUtf8(name);
        }

        if (getUtil) {
            NvmlUtilization util {};
            if (getUtil(handle, &util) == 0) {
                stat.utilization = static_cast<int>(util.gpu);
                stat.memUsage = static_cast<int>(util.memory);
            }
        }

        if (getMem) {
            NvmlMemory mem {};
            if (getMem(handle, &mem) == 0) {
                stat.memTotal = static_cast<qint64>(mem.total);
                stat.memUsed = static_cast<qint64>(mem.used);
                stat.memAvailable = static_cast<qint64>(mem.free);
                if (mem.total > 0)
                    stat.memUsage = static_cast<int>((mem.used * 100) / mem.total);
            }
        }

        if (getTemp) {
            unsigned int tempVal = 0;
            if (getTemp(handle, kTemperatureGpu, &tempVal) == 0)
                stat.temperature = static_cast<double>(tempVal);
        }

        if (getPower) {
            unsigned int powerVal = 0;
            if (getPower(handle, &powerVal) == 0)
                // NVML reports milliwatt, the stat holds microwatt
                stat.power = static_cast<qint64>(powerVal) * 1000;
        }

        if (getClockInfo) {
            unsigned int clockVal = 0;
            // Graphics clock can idle near 0 on some boards; take the max of graphics and SM
            if (getClockInfo(handle, kClockGraphics, &clockVal) == 0)
                stat.coreFrequency = static_cast<int>(clockVal);
            if (getClockInfo(handle, kClockSm, &clockVal) == 0)
                stat.coreFrequency = qMax(stat.coreFrequency, static_cast<int>(clockVal));
            if (getClockInfo(handle, kClockMemory, &clockVal) == 0)
                stat.memFrequency = static_cast<int>(clockVal);
        }

        // Current PCIe link; fall back to the sysfs values when the query is unsupported
        unsigned int gen = 0, width = 0;
        if (getLinkGen && getLinkGen(handle, &gen) == 0 && getLinkWidth && getLinkWidth(handle, &width) == 0
            && gen > 0 && width > 0) {
            stat.linkSpeed = QStringLiteral("Gen%1").arg(gen);
            stat.linkWidth = QString::number(width);
        }

        stat.valid = true;
        stat.caps |= CapUtilization | CapMemUsage | CapMemTotal | CapMemUsed | CapMemAvailable
                | CapCoreFreq | CapMemFreq | CapPower;
        if (getTemp)
            stat.caps |= CapTemperature;
        if (getLinkGen && getLinkWidth)
            stat.caps |= CapPcieLink;
        break;
    }

    return stat;
}

} // namespace system
} // namespace core

REGISTER_DEVICE_PROVIDER(NvmlGpuProvider, 100);
