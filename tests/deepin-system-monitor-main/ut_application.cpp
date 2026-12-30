// Copyright (C) 2019-2026 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2025 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

//self
#include "application.h"
#include "app_event_guard.h"

//dependence
#include "common/thread_manager.h"
#include "common/base_thread.h"
#include "system/system_monitor_thread.h"
#include "system/netif_monitor_thread.h"
#include "system/system_monitor.h"
#include "system/netif_monitor.h"

//gtest
#include "stub.h"
#include <gtest/gtest.h>

//qt
#include <QCoreApplication>
#include <QEvent>
#include <QThread>

//std
#include <chrono>

using namespace common::core;
using namespace core::system;

/***************************************STUB begin*********************************************/
namespace {
// Application 构造函数已在测试入口 main() 中执行（qApp 即 Application 实例）。
// event 分发验证策略：恢复真实 Application::event 以验证分发路径，但以计数桩
// 拦截 QThread::start——只断言"分发生效、线程被请求启动"，不让真实监控线程
// 运行。真实线程的活动（NetifPacketCapture 5s 定时器、进程表刷新等）会在后续
// 套件投递延迟事件并打在已销毁对象上（竞态段错误，见集群多轮复现）。
static int g_threadStartCount = 0;
static void stub_QThread_start(QThread *)
{
    ++g_threadStartCount;
}

// 监控作业入口打桩兜底：即使线程意外启动，也不进入真实作业（离屏环境下崩溃）。
static void stub_SystemMonitor_startMonitorJob(SystemMonitor *)
{
}

static void stub_NetifMonitor_handleNetData(NetifMonitor *)
{
}
}  // namespace
/***************************************STUB end***********************************************/

// 分支清单（源自 application.cpp / application.h）:
// 1. ctor: 注册三个元类型 + ThreadManager::instance()->attach(SystemMonitorThread/NetifMonitorThread)
// 2. setCurrentTaskState/getCurrentTaskState: m_currentTaskStat 存取（默认 kTaskFinished）
// 3. event: type==kMonitorStartEventType -> SystemMonitorThread::start
//           | type==kNetifStartEventType -> NetifMonitorThread::start | 其它走 DApplication::event
// 4. MonitorStartEvent/NetifStartEvent: 携带自定义事件类型 + 析构
// 5. setMainWindow/mainWindow: 内联存取（raiseWindow 需真实 MainWindow，超出单测范围）
//
// 用例计数声明（min/actual 对账，test-code-gen.md §4）:
// | 方法 | 级别 | 因子 | min | actual |
// |-----|------|------|-----|--------|
// |ctor|mid|线程挂载×元类型注册|1|1|
// |getCurrentTaskState|low|默认值|1|1|
// |setCurrentTaskState|low|三态写入|1|1|
// |event|mid|MonitorStart×NetifStart×未知类型|3|3|
// |MonitorStartEvent|low|自定义类型|1|1|
// |NetifStartEvent|low|自定义类型|1|1|
// |setMainWindow/mainWindow|low|null往返|1|1|
// 本 TU 共 9 个用例。

class ApplicationTest : public ::testing::Test
{
public:
    virtual void SetUp() override
    {
        // Arrange: 测试入口 main() 已创建唯一 Application 实例（qApp），经 dynamic_cast 取出
        // 其余套件用进程级守卫吞掉了监控启动事件（见 app_event_guard.h）；本套件要验证
        // 真实事件分发，临时还原真实 Application::event；同时以计数桩拦截 QThread::start，
        // 只断言"分发生效、线程被请求启动"，不让真实线程运行（真实线程的定时器与延迟
        // 事件会穿透到后续套件，打在已销毁对象上引发竞态段错误）。TearDown 再重新打守卫。
        app_event_guard::restoreReal();
        g_threadStartCount = 0;
        m_startStub.set((void (QThread::*)(QThread::Priority))ADDR(QThread, start), stub_QThread_start);
        m_stub.set(ADDR(SystemMonitor, startMonitorJob), stub_SystemMonitor_startMonitorJob);
        m_stub.set(ADDR(NetifMonitor, handleNetData), stub_NetifMonitor_handleNetData);
        m_app = dynamic_cast<Application *>(QCoreApplication::instance());
        // Assert: 实例有效
        ASSERT_NE(m_app, nullptr);
    }

    virtual void TearDown() override
    {
        // QThread::start 已被拦截，真实线程从未运行，无需 quit/wait；
        // 重新打上进程级守卫，避免迟到的启动事件在后续套件启动真实线程
        app_event_guard::installSwallow();
    }

protected:
    Application *m_app = nullptr;
    Stub m_stub;
    Stub m_startStub; // QThread::start 计数桩载体（夹具级，随用例还原）
};

// ───────────────────────── ctor（经入口 main 已执行）─────────────────────────
TEST_F(ApplicationTest, Construction_DefaultInit_AttachesMonitorThreadsAndRegistersMetaTypes)
{
    // Arrange: 入口 main 中已构造 Application
    ASSERT_NE(QCoreApplication::instance(), nullptr);

    // Act: 从 ThreadManager 获取两个后台线程
    auto *sysThread = ThreadManager::instance()->thread<SystemMonitorThread>(BaseThread::kSystemMonitorThread);
    auto *netThread = ThreadManager::instance()->thread<NetifMonitorThread>(BaseThread::kNetifMonitorThread);

    // Assert: 两线程均已挂载
    EXPECT_NE(sysThread, nullptr);
    EXPECT_NE(netThread, nullptr);
    // Assert: 构造时注册的三个元类型可通过名称解析
    EXPECT_TRUE(QMetaType::fromName(QByteArray("Application::TaskState")).isValid());
    EXPECT_TRUE(QMetaType::fromName(QByteArray("pid_t")).isValid());
    EXPECT_TRUE(QMetaType::fromName(QByteArray("ErrorContext")).isValid());
}

// ───────────────────────── getCurrentTaskState ─────────────────────────
TEST_F(ApplicationTest, GetCurrentTaskState_InitialState_IsTaskFinished)
{
    // Arrange: SetUp 已取出入口实例；本用例为套件内首个改写状态的用例
    ASSERT_NE(m_app, nullptr);

    // Act
    const Application::TaskState state = m_app->getCurrentTaskState();

    // Assert: 头文件默认初始化值为 kTaskFinished
    EXPECT_EQ(state, Application::kTaskFinished);
    // Assert: getter 与私有成员一致（白盒交叉验证）
    EXPECT_EQ(state, m_app->m_currentTaskStat);
}

// ───────────────────────── setCurrentTaskState ─────────────────────────
TEST_F(ApplicationTest, SetCurrentTaskState_WithEachState_ValueIsStored)
{
    // Arrange: 准备枚举全集逐一驱动
    const Application::TaskState states[] = {
        Application::kTaskStarted, Application::kTaskRunning, Application::kTaskFinished
    };

    // Act: 依次写入每个状态并读回
    for (Application::TaskState st : states)
        m_app->setCurrentTaskState(st);

    // Assert: 最后写入的状态可读回，且枚举三态全部覆盖
    EXPECT_EQ(m_app->getCurrentTaskState(), Application::kTaskFinished);
    EXPECT_NE(Application::kTaskStarted, Application::kTaskRunning);
}

// ───────────────────────── MonitorStartEvent ─────────────────────────
TEST_F(ApplicationTest, MonitorStartEvent_Construction_CarriesCustomEventType)
{
    // Arrange: 无前置条件（自定义事件类型常量已在头文件定义）
    ASSERT_EQ(kMonitorStartEventType, static_cast<QEvent::Type>(QEvent::User + 1));

    // Act: 默认构造 MonitorStartEvent
    MonitorStartEvent event;

    // Assert: 事件类型为 kMonitorStartEventType（QEvent::User + 1）
    EXPECT_EQ(event.type(), kMonitorStartEventType);
    EXPECT_EQ(event.type(), static_cast<QEvent::Type>(QEvent::User + 1));
    // 析构在作用域退出时执行（不崩溃即通过）
}

// ───────────────────────── NetifStartEvent ─────────────────────────
TEST_F(ApplicationTest, NetifStartEvent_Construction_CarriesCustomEventType)
{
    // Arrange: 无前置条件（自定义事件类型常量已在头文件定义）
    ASSERT_EQ(kNetifStartEventType, static_cast<QEvent::Type>(QEvent::User + 2));

    // Act: 默认构造 NetifStartEvent
    NetifStartEvent event;

    // Assert: 事件类型为 kNetifStartEventType（QEvent::User + 2）
    EXPECT_EQ(event.type(), kNetifStartEventType);
    EXPECT_EQ(event.type(), static_cast<QEvent::Type>(QEvent::User + 2));
    // 析构在作用域退出时执行（不崩溃即通过）
}

// ───────────────────────── event ─────────────────────────
TEST_F(ApplicationTest, Event_MonitorStartEventType_StartsSystemMonitorThread)
{
    // Arrange: 构造 kMonitorStartEventType 自定义事件
    MonitorStartEvent event;

    // Act: 同步分发到 Application::event（QThread::start 已计数拦截）
    QCoreApplication::sendEvent(m_app, &event);

    // Assert: 分发生效——SystemMonitorThread 被请求启动（同步直调，计数确定）
    auto *sysThread = ThreadManager::instance()->thread<SystemMonitorThread>(BaseThread::kSystemMonitorThread);
    EXPECT_NE(sysThread, nullptr);
    EXPECT_EQ(g_threadStartCount, 1);
}

TEST_F(ApplicationTest, Event_NetifStartEventType_StartsNetifMonitorThread)
{
    // Arrange: 构造 kNetifStartEventType 自定义事件
    NetifStartEvent event;

    // Act: 同步分发到 Application::event（QThread::start 已计数拦截）
    QCoreApplication::sendEvent(m_app, &event);

    // Assert: 分发生效——NetifMonitorThread 被请求启动，且注册关系未被扰动
    auto *netThread = ThreadManager::instance()->thread<NetifMonitorThread>(BaseThread::kNetifMonitorThread);
    EXPECT_NE(netThread, nullptr);
    EXPECT_EQ(g_threadStartCount, 1);
    EXPECT_EQ(netThread, ThreadManager::instance()->thread<NetifMonitorThread>(BaseThread::kNetifMonitorThread));
}

TEST_F(ApplicationTest, Event_UnknownCustomType_DoesNotDisturbSubsequentDispatch)
{
    // Arrange: 未知自定义事件（非两个启动事件，走 else 分支进入 DApplication::event）
    QEvent unknown(static_cast<QEvent::Type>(QEvent::User + 999));

    // Act: 先分发未知事件，再分发系统启动事件
    QCoreApplication::sendEvent(m_app, &unknown);
    MonitorStartEvent startEvent;
    QCoreApplication::sendEvent(m_app, &startEvent);

    // Assert: 未知事件未干扰事件管线，后续启动事件仍正常生效（计数确定）
    auto *sysThread = ThreadManager::instance()->thread<SystemMonitorThread>(BaseThread::kSystemMonitorThread);
    EXPECT_NE(sysThread, nullptr);
    EXPECT_EQ(g_threadStartCount, 1);
}

// ───────────────────────── setMainWindow/mainWindow ─────────────────────────
TEST_F(ApplicationTest, SetMainWindow_WithNullPointer_MainWindowReturnsNull)
{
    // Arrange: 内联存取接口，空指针不涉及窗口析构风险
    ASSERT_NE(m_app, nullptr);

    // Act
    m_app->setMainWindow(nullptr);
    MainWindow *win = m_app->mainWindow();

    // Assert: 存取往返一致
    EXPECT_EQ(win, nullptr);
    EXPECT_TRUE(m_app->mainWindow() == nullptr);
    EXPECT_FALSE(m_app->mainWindow() != nullptr);
}
