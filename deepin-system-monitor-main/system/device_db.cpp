// Copyright (C) 2019-2026 ~ 2020 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "device_db.h"
#include "ddlog.h"

#include "cpu_set.h"
#include "mem.h"
#include "block_device_info_db.h"
#include "netif_info_db.h"
#include "diskio_info.h"
#include "net_info.h"
#include "gpu_info.h"
#include "npu_info.h"
#include "hwmon_reader.h"
#include "provider/data_provider_registry.h"
#include "provider/sysfs_gpu_provider.h"
#include "provider/sysfs_npu_provider.h"
#include "provider/nvml_gpu_provider.h"
#include "provider/pci_enumerate_provider.h"
#include "common/thread_manager.h"
#include "system/system_monitor.h"
#include "system/system_monitor_thread.h"

#include <QSharedData>
#include <QReadLocker>
#include <QWriteLocker>

using namespace DDLog;

namespace core {
namespace system {

DeviceDB::DeviceDB()
{
    qCDebug(app) << "DeviceDB constructor: Initializing all device info objects...";
    m_cpuSet = new CPUSet();
    m_memInfo = new MemInfo();
    m_netifInfoDB = new NetifInfoDB();
    m_blkDevInfoDB = new BlockDeviceInfoDB();
    m_diskIoInfo = new DiskIOInfo();
    m_netInfo = new NetInfo();
    m_gpuInfo = new GPUInfo();
    m_npuInfo = new NPUInfo();
    m_hwmonReader = new HwmonReader();
    registerProviders();
    qCDebug(app) << "DeviceDB construction finished.";
}

DeviceDB::~DeviceDB()
{
    // qCDebug(app) << "DeviceDB destructor: Cleaning up all device info objects...";
    if (m_diskIoInfo) {
        // qCDebug(app) << "DeviceDB destructor: Deleting DiskIOInfo.";
        delete m_diskIoInfo;
        m_diskIoInfo  = nullptr;
    }
    if (m_memInfo) {
        // qCDebug(app) << "DeviceDB destructor: Deleting MemInfo.";
        delete m_memInfo;
        m_memInfo  = nullptr;
    }
    if (m_cpuSet) {
        // qCDebug(app) << "DeviceDB destructor: Deleting CPUSet.";
        delete m_cpuSet;
        m_cpuSet  = nullptr;
    }
    if (m_blkDevInfoDB) {
        // qCDebug(app) << "DeviceDB destructor: Deleting BlockDeviceInfoDB.";
        delete m_blkDevInfoDB;
        m_blkDevInfoDB  = nullptr;
    }
    if (m_netifInfoDB) {
        // qCDebug(app) << "DeviceDB destructor: Deleting NetifInfoDB.";
        delete m_netifInfoDB;
        m_netifInfoDB  = nullptr;
    }
    if (m_netInfo) {
        // qCDebug(app) << "DeviceDB destructor: Deleting NetInfo.";
        delete m_netInfo;
        m_netInfo  = nullptr;
    }
    if (m_gpuInfo) {
        delete m_gpuInfo;
        m_gpuInfo = nullptr;
    }
    if (m_npuInfo) {
        delete m_npuInfo;
        m_npuInfo = nullptr;
    }
    if (m_hwmonReader) {
        delete m_hwmonReader;
        m_hwmonReader = nullptr;
    }
    // qCDebug(app) << "DeviceDB destruction finished.";
}

void DeviceDB::update()
{
    qCDebug(app) << "DeviceDB update: Triggering update on all device info objects...";
    m_cpuSet->update();
    m_memInfo->readMemInfo();
    m_netifInfoDB->update();
    m_blkDevInfoDB->update();
    m_diskIoInfo->update();
    m_netInfo->resdNetInfo();
    m_gpuInfo->update();
    m_npuInfo->update();
    qCDebug(app) << "DeviceDB update finished.";
}

DeviceDB *DeviceDB::instance()
{
    // qCDebug(app) << "DeviceDB instance: Getting instance...";
    auto *monitor = ThreadManager::instance()->thread<SystemMonitorThread>(BaseThread::kSystemMonitorThread)->systemMonitorInstance();
    return monitor->deviceDB();
}

BlockDeviceInfoDB *DeviceDB::blockDeviceInfoDB()
{
    // qCDebug(app) << "DeviceDB: Getting BlockDeviceInfoDB.";
    return m_blkDevInfoDB;
}

NetifInfoDB *DeviceDB::netifInfoDB()
{
    // qCDebug(app) << "DeviceDB: Getting NetifInfoDB.";
    return m_netifInfoDB;
}

MemInfo *DeviceDB::memInfo()
{
    // qCDebug(app) << "DeviceDB: Getting MemInfo.";
    return m_memInfo;
}

CPUSet *DeviceDB::cpuSet()
{
    // qCDebug(app) << "DeviceDB: Getting CPUSet.";
    return m_cpuSet;
}

DiskIOInfo *DeviceDB::diskIoInfo()
{
    // qCDebug(app) << "DeviceDB: Getting DiskIOInfo.";
    return m_diskIoInfo;
}

NetInfo *DeviceDB::netInfo()
{
    // qCDebug(app) << "DeviceDB: Getting NetInfo.";
    return m_netInfo;
}

GPUInfo *DeviceDB::gpuInfo()
{
    return m_gpuInfo;
}

NPUInfo *DeviceDB::npuInfo()
{
    return m_npuInfo;
}

HwmonReader *DeviceDB::hwmonReader()
{
    return m_hwmonReader;
}

void DeviceDB::registerProviders()
{
    auto *registry = DataProviderRegistry::instance();
    registry->registerProvider(new SysfsNpuProvider(), 50);
    registry->registerProvider(new SysfsGpuProvider(), 50);
    registry->registerProvider(new NvmlGpuProvider(), 100);
    registry->registerProvider(new PciEnumerateProvider(GPU), 10);
    registry->registerProvider(new PciEnumerateProvider(NPU), 10);
}

} // namespace system
} // namespace core
