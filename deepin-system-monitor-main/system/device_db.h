// Copyright (C) 2019-2026 ~ 2020 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DEVICE_DB_H
#define DEVICE_DB_H

namespace core {
namespace system {

class BlockDeviceInfoDB;
class NetifInfoDB;
class MemInfo;
class CPUSet;
class SystemMonitor;
class DiskIOInfo;
class NetInfo;
class GPUInfo;
class NPUInfo;
class HwmonReader;

/**
 * @brief The DeviceDB class
 */
class DeviceDB
{
public:
    explicit DeviceDB();
    virtual ~DeviceDB();

    static DeviceDB *instance();

    CPUSet *cpuSet();
    MemInfo *memInfo();
    NetifInfoDB *netifInfoDB();
    BlockDeviceInfoDB *blockDeviceInfoDB();
    DiskIOInfo *diskIoInfo();
    NetInfo *netInfo();
    GPUInfo *gpuInfo();
    NPUInfo *npuInfo();
    HwmonReader *hwmonReader();

    void update();

private:
    void registerProviders();
    CPUSet *m_cpuSet;
    MemInfo *m_memInfo;
    NetifInfoDB *m_netifInfoDB;
    BlockDeviceInfoDB *m_blkDevInfoDB;
    DiskIOInfo *m_diskIoInfo;
    NetInfo *m_netInfo;
    GPUInfo *m_gpuInfo;
    NPUInfo *m_npuInfo;
    HwmonReader *m_hwmonReader;
};

} // namespace system
} // namespace core

#endif // DEVICE_DB_H
