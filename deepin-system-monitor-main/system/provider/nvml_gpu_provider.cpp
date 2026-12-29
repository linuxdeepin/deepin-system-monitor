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
                return true;
            }
            dlclose(m_nvmlLib);
            m_nvmlLib = nullptr;
        }
    }
    return false;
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

    if (!m_available || !m_initialized) {
        stat.valid = false;
        return stat;
    }

    typedef int (*nvmlDeviceGetCount_t)(unsigned int *);
    typedef int (*nvmlDeviceGetHandleByIndex_t)(unsigned int, void *);
    typedef int (*nvmlDeviceGetPciInfo_v3_t)(void *, void *);
    typedef int (*nvmlDeviceGetUtilizationRates_t)(void *, void *);
    typedef int (*nvmlDeviceGetMemoryInfo_t)(void *, void *);
    typedef int (*nvmlDeviceGetTemperature_t)(void *, int, unsigned int *);
    typedef int (*nvmlDeviceGetPowerUsage_t)(void *, unsigned int *);
    typedef int (*nvmlDeviceGetClockInfo_t)(void *, int, unsigned int *);
    typedef int (*nvmlDeviceGetClock_t)(void *, int, int, unsigned int *);

    auto getCount = reinterpret_cast<nvmlDeviceGetCount_t>(dlsym(m_nvmlLib, "nvmlDeviceGetCount_v2"));
    if (!getCount)
        getCount = reinterpret_cast<nvmlDeviceGetCount_t>(dlsym(m_nvmlLib, "nvmlDeviceGetCount"));

    if (!getCount) {
        stat.valid = false;
        return stat;
    }

    unsigned int count = 0;
    if (getCount(&count) != 0) {
        stat.valid = false;
        return stat;
    }

    auto getHandle = reinterpret_cast<nvmlDeviceGetHandleByIndex_t>(dlsym(m_nvmlLib, "nvmlDeviceGetHandleByIndex_v2"));
    if (!getHandle)
        getHandle = reinterpret_cast<nvmlDeviceGetHandleByIndex_t>(dlsym(m_nvmlLib, "nvmlDeviceGetHandleByIndex"));

    auto getUtil = reinterpret_cast<nvmlDeviceGetUtilizationRates_t>(dlsym(m_nvmlLib, "nvmlDeviceGetUtilizationRates"));
    auto getMem = reinterpret_cast<nvmlDeviceGetMemoryInfo_t>(dlsym(m_nvmlLib, "nvmlDeviceGetMemoryInfo"));
    auto getTemp = reinterpret_cast<nvmlDeviceGetTemperature_t>(dlsym(m_nvmlLib, "nvmlDeviceGetTemperature"));
    auto getPower = reinterpret_cast<nvmlDeviceGetPowerUsage_t>(dlsym(m_nvmlLib, "nvmlDeviceGetPowerUsage"));
    auto getClock = reinterpret_cast<nvmlDeviceGetClockInfo_t>(dlsym(m_nvmlLib, "nvmlDeviceGetClockInfo"));

    for (unsigned int i = 0; i < count; ++i) {
        void *handle = nullptr;
        if (!getHandle || getHandle(i, &handle) != 0)
            continue;

        struct {
            char busIdLegacy[16];
            unsigned int domain;
            unsigned int bus;
            unsigned int device;
            unsigned int function;
        } pciInfo {};

        auto getPci = reinterpret_cast<nvmlDeviceGetPciInfo_v3_t>(dlsym(m_nvmlLib, "nvmlDeviceGetPciInfo_v3"));
        if (getPci) {
            getPci(handle, &pciInfo);
            QString bdf = QString("%1:%2:%3.%4")
                .arg(pciInfo.domain, 4, 16, QChar('0'))
                .arg(pciInfo.bus, 2, 16, QChar('0'))
                .arg(pciInfo.device, 2, 16, QChar('0'))
                .arg(pciInfo.function);
            if (bdf != deviceId)
                continue;
        }

        struct { unsigned int gpu; unsigned int memory; } util {};
        if (getUtil && getUtil(handle, &util) == 0) {
            stat.utilization = static_cast<int>(util.gpu);
            stat.memUsage = static_cast<int>(util.memory);
        }

        struct { unsigned long long total; unsigned long long free; unsigned long long used; } mem {};
        if (getMem && getMem(handle, &mem) == 0) {
            stat.memTotal = static_cast<qint64>(mem.total);
            stat.memUsed = static_cast<qint64>(mem.used);
            stat.memAvailable = static_cast<qint64>(mem.free);
            if (mem.total > 0)
                stat.memUsage = static_cast<int>((mem.used * 100) / mem.total);
        }

        if (getTemp) {
            unsigned int tempVal = 0;
            if (getTemp(handle, 0, &tempVal) == 0)
                stat.temperature = static_cast<double>(tempVal);
        }

        if (getPower) {
            unsigned int powerVal = 0;
            if (getPower(handle, &powerVal) == 0)
                stat.power = static_cast<qint64>(powerVal) * 1000;
        }

        if (getClock) {
            unsigned int clockVal = 0;
            if (getClock(handle, 0, &clockVal) == 0)
                stat.coreFrequency = static_cast<int>(clockVal);
            if (getClock(handle, 2, &clockVal) == 0)
                stat.memFrequency = static_cast<int>(clockVal);
        }

        stat.valid = true;
        stat.caps = capabilities(deviceId);
        break;
    }

    return stat;
}

} // namespace system
} // namespace core

REGISTER_DEVICE_PROVIDER(NvmlGpuProvider, 100);
