// Copyright (C) 2019 ~ 2020 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "monitor_expand_view.h"

#include "model/gpu_info_model.h"
#include "model/npu_info_model.h"

#include "cpu_monitor.h"
#include "memory_monitor.h"
#include "network_monitor.h"
#include "disk_monitor.h"
#include "gpu_monitor.h"
#include "npu_monitor.h"
#include "detailwidgetmanager.h"
#include "ddlog.h"

#include <DPalette>
#include <DStyle>

#include <QVBoxLayout>

using namespace DDLog;

// constructor
MonitorExpandView::MonitorExpandView(QWidget *parent)
    : DFrame(parent)
{
    qCDebug(app) << "MonitorExpandView constructor";
    // disable auto fill frame background
    setAutoFillBackground(false);
    // set background role
    setBackgroundRole(DPalette::Window);
    // frameless style
    setFrameStyle(DFrame::NoFrame);

    // cpu monitor view
    m_cpuMonitor = new CpuMonitor(this);
    // memory monitor view
    m_memoryMonitor = new MemoryMonitor(this);
    // network monitor view
    m_networkMonitor = new NetworkMonitor(this);
    // disk monitor view
    m_diskMonitor = new DiskMonitor(this);
    // gpu / npu monitor cards are created per device (see rebuildGpuCards)


    // monitor view layout
    QVBoxLayout *layout = new QVBoxLayout(this);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    layout->setMargin(0);
#else
    layout->setContentsMargins(0, 0, 0, 0);
#endif
    // Same spacing as the compact view (10) so the card gaps look identical
    // in both modes
    layout->setSpacing(10);
    layout->addStretch(1);
    layout->addWidget(m_cpuMonitor, 0, Qt::AlignHCenter);
    layout->addStretch(2);
    layout->addWidget(m_memoryMonitor, 0, Qt::AlignHCenter);
    layout->addStretch(2);
    layout->addWidget(m_networkMonitor, 0, Qt::AlignHCenter);
    layout->addStretch(2);
    layout->addWidget(m_diskMonitor, 0, Qt::AlignHCenter);
    layout->addStretch(2);
    // Containers that host one card per GPU / NPU
    m_gpuContainer = new QWidget(this);
    m_gpuContainer->setObjectName("GpuCardsContainer");
    layout->addWidget(m_gpuContainer, 0, Qt::AlignHCenter);
    layout->addStretch(2);
    m_npuContainer = new QWidget(this);
    m_npuContainer->setObjectName("NpuCardsContainer");
    layout->addWidget(m_npuContainer, 0, Qt::AlignHCenter);
    layout->addStretch(1);

    ensureContainers();
    rebuildGpuCards();
    rebuildNpuCards();

    // Rebuild the cards when the device list changes (hot plug, stub vars)
    connect(GPUInfoModel::instance(), &GPUInfoModel::modelUpdated, this, &MonitorExpandView::rebuildGpuCards);
    connect(NPUInfoModel::instance(), &NPUInfoModel::modelUpdated, this, &MonitorExpandView::rebuildNpuCards);
    // set monitor view layout
    setLayout(layout);

    // 连接dbus发来的信号
    connect(&DetailWidgetManager::getInstance(), &DetailWidgetManager::sigJumpToDetailWidget, this, [=](QString msgCode) {
        qCDebug(app) << "Received signal from DBus to show detail info:" << msgCode;
        emit signalDetailInfoByDbus(msgCode);
    });

    //点击左侧区域触发跳转
    connect(m_cpuMonitor, &CpuMonitor::clicked, &DetailWidgetManager::getInstance(), &DetailWidgetManager::jumpDetailWidget);
    connect(m_memoryMonitor, &MemoryMonitor::clicked, &DetailWidgetManager::getInstance(), &DetailWidgetManager::jumpDetailWidget);
    connect(m_networkMonitor, &NetworkMonitor::clicked, &DetailWidgetManager::getInstance(), &DetailWidgetManager::jumpDetailWidget);
    connect(m_diskMonitor, &DiskMonitor::clicked, &DetailWidgetManager::getInstance(), &DetailWidgetManager::jumpDetailWidget);
    // GPU / NPU card click connections are made per card in rebuildGpuCards / rebuildNpuCards
}

void MonitorExpandView::ensureContainers()
{
    if (m_gpuContainer->layout() == nullptr) {
        auto *gpuLayout = new QVBoxLayout(m_gpuContainer);
        gpuLayout->setContentsMargins(0, 0, 0, 0);
        gpuLayout->setSpacing(10);
    }
    if (m_npuContainer->layout() == nullptr) {
        auto *npuLayout = new QVBoxLayout(m_npuContainer);
        npuLayout->setContentsMargins(0, 0, 0, 0);
        npuLayout->setSpacing(10);
    }
}

void MonitorExpandView::rebuildGpuCards()
{
    ensureContainers();
    const int count = GPUInfoModel::instance()->deviceCount();

    if (m_gpuMonitors.size() == count)
        return;

    while (m_gpuMonitors.size() > count)
        delete m_gpuMonitors.takeLast();
    while (m_gpuMonitors.size() < count) {
        auto *card = new GpuMonitor(m_gpuMonitors.size(), m_gpuContainer);
        connect(card, &GpuMonitor::clicked,
                &DetailWidgetManager::getInstance(), &DetailWidgetManager::jumpDetailWidget);
        m_gpuContainer->layout()->addWidget(card);
        m_gpuMonitors.append(card);
    }
    m_gpuContainer->setVisible(count > 0);
}

void MonitorExpandView::rebuildNpuCards()
{
    ensureContainers();
    const int count = NPUInfoModel::instance()->deviceCount();

    if (m_npuMonitors.size() == count)
        return;

    while (m_npuMonitors.size() > count)
        delete m_npuMonitors.takeLast();
    while (m_npuMonitors.size() < count) {
        auto *card = new NpuMonitor(m_npuMonitors.size(), m_npuContainer);
        connect(card, &NpuMonitor::clicked,
                &DetailWidgetManager::getInstance(), &DetailWidgetManager::jumpDetailWidget);
        m_npuContainer->layout()->addWidget(card);
        m_npuMonitors.append(card);
    }
    m_npuContainer->setVisible(count > 0);
}
