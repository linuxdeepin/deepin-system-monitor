// Copyright (C) 2019 ~ 2020 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "netif_monitor_thread.h"
#include "netif_monitor.h"
#include "ddlog.h"

using namespace DDLog;

namespace core {
namespace system {

NetifMonitorThread::NetifMonitorThread(QObject *parent)
    : BaseThread(parent)
    , m_netifMonitor(new NetifMonitor)
{
    qCDebug(app) << "NetifMonitorThread constructor";
    m_netifMonitor->moveToThread(&m_netIfmoniterThread);
    connect(&m_netIfmoniterThread, &QThread::started, m_netifMonitor, &NetifMonitor::startNetmonitorJob);
    m_netIfmoniterThread.start();
    qCDebug(app) << "NetifMonitorThread: m_netIfmoniterThread started";
}

NetifMonitorThread::~NetifMonitorThread()
{
    // qCDebug(app) << "NetifMonitorThread destructor";
    if (m_netifMonitor) {
        m_netifMonitor->requestQuit();
    }

    if (m_netIfmoniterThread.isRunning()) {
        m_netIfmoniterThread.quit();
        if (!m_netIfmoniterThread.wait(200)) {
            m_netIfmoniterThread.terminate();
            m_netIfmoniterThread.wait(100);
        }
    }

    delete m_netifMonitor;
    m_netifMonitor = nullptr;

    if (isRunning()) {
        quit();
        wait(200);
    }
}

NetifMonitor *NetifMonitorThread::netifJobInstance() const
{
    return m_netifMonitor;
}

void NetifMonitorThread::requestStop()
{
    // 在 ThreadManager::cleanup 诉诸 terminate() 之前，先通知工作循环退出：
    // run() 中的 handleNetData() 阻塞在 m_pktqWatcher 条件等待上，只有
    // requestQuit() 能唤醒它并让其退出，否则 cleanup 的 wait 超时后 terminate()
    // 强杀会毒化条件变量，随后析构中的 requestQuit() 将永久死锁。
    if (m_netifMonitor) {
        m_netifMonitor->requestQuit();
    }
}

void NetifMonitorThread::run()
{
    qCDebug(app) << "NetifMonitorThread::run() started, calling handleNetData()";
    m_netifMonitor->handleNetData();
    qCDebug(app) << "NetifMonitorThread::run() finished";
}

} // namespace system
} // namespace core
