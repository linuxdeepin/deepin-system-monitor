// Copyright (C) 2019-2026 ~ 2020 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef MONITOR_COMPACT_VIEW_H
#define MONITOR_COMPACT_VIEW_H

#include <DFrame>
#include <QVBoxLayout>
#include <QWidget>

DWIDGET_USE_NAMESPACE

class CompactComprehensiveMonitor;
class CompactCpuMonitor;
class CompactMemoryMonitor;
class CompactNetworkMonitor;
class CompactDiskMonitor;
class CompactGpuMonitor;
class CompactNpuMonitor;

/**
 * @brief Compact view frame
 */
class MonitorCompactView : public DFrame
{
    Q_OBJECT

public:
    /**
     * @brief Compact view frame constructor
     * @param parent Parent object
     */
    explicit MonitorCompactView(QWidget *parent = nullptr);
    /**
     * @brief Default destructor
     */
    ~MonitorCompactView() = default;

signals:
    void signalDetailInfoByDbus(QString);

private:
    // Compact comprehensive view instance
    CompactComprehensiveMonitor *m_compMonitor {};
    // Compact cpu view instance
    CompactCpuMonitor *m_cpuMonitor {};
    // Compact memory view instance
    CompactMemoryMonitor *m_memoryMonitor {};
    // Compact network view instance
    CompactNetworkMonitor *m_networkMonitor {};
    // Compact disk view instance
    CompactDiskMonitor *m_diskMonitor {};
    // One card per GPU / NPU device, rebuilt when the device list changes
    QList<CompactGpuMonitor *> m_gpuMonitors;
    QList<CompactNpuMonitor *> m_npuMonitors;
    QWidget *m_gpuContainer = nullptr;
    QWidget *m_npuContainer = nullptr;

    void rebuildGpuCards();
    void rebuildNpuCards();
    void ensureContainers();
};

#endif  // MONITOR_COMPACT_VIEW_H
