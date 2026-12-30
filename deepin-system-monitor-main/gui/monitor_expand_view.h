// Copyright (C) 2019 ~ 2020 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef MONITOR_EXPAND_VIEW_H
#define MONITOR_EXPAND_VIEW_H

#include <DFrame>

DWIDGET_USE_NAMESPACE

class CpuMonitor;
class MemoryMonitor;
class NetworkMonitor;
class DiskMonitor;
class GpuMonitor;
class NpuMonitor;

/**
 * @brief Expand monitor view frame
 */
class MonitorExpandView : public DFrame
{
    Q_OBJECT

public:
    /**
     * @brief Default constructor
     * @param parent Parent object
     */
    explicit MonitorExpandView(QWidget *parent = nullptr);
    // Default destructor
    ~MonitorExpandView() = default;

signals:
    void signalDetailInfoByDbus(QString);


private:
    // Cpu monitor view
    CpuMonitor *m_cpuMonitor {};
    // Memory monitor view
    MemoryMonitor *m_memoryMonitor {};
    // Network monitor view
    NetworkMonitor *m_networkMonitor {};
    // Disk monitor view
    DiskMonitor *m_diskMonitor {};
    // One card per GPU / NPU device, rebuilt when the device list changes
    QList<GpuMonitor *> m_gpuMonitors;
    QList<NpuMonitor *> m_npuMonitors;

    void rebuildGpuCards();
    void rebuildNpuCards();
    void ensureContainers();
    QWidget *m_gpuContainer = nullptr;
    QWidget *m_npuContainer = nullptr;
};

#endif  // MONITOR_EXPAND_VIEW_H
