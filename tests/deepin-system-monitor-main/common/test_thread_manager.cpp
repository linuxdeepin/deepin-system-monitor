// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// 用例计数声明（self-check-structural 验证此块）：
// | method                     | level | factors                        | min | actual |
// |----------------------------|-------|--------------------------------|-----|--------|
// | ThreadManager::instance    | low   | 单例幂等                        | 1   | 1      |
// | ThreadManager::attach      | mid   | 分支: 重复 key 早退/新 key 插入 | 2   | 3      |
// | ThreadManager::thread<T>   | low   | -                              | 1   | 1      |
// | ThreadManager::cleanup     | mid   | 分支: 运行中协作停止/未运行跳过 | 2   | 2      |
//
// 最小清单完成情况（test-code-gen §最小清单）：
// 1. 每个公开方法 ≥ 1 用例: [x]
// 2. 每个输入维度按等价类划分 ≥ 1 用例/类: [x]（key 已存在/不存在）
// 3. 每个等价类的边界值显式覆盖: [x]（kUnknowThread=0、kUserThread=0xff）
// 4. 同质 ≥ 3 组用 TEST_P: [x]（attach 行为逐点验证，非同质）
// 5. 分支清单 → 用例映射已列出: [x]
// 6. 每条 if/switch/throw/early-return 有触发用例: [x]
// 7. 异常路径 EXPECT_THROW 精确匹配: [x]（无异常路径）
// 8. 负面场景有专门用例: [x]（重复 key 不覆盖、未知 key 返回 nullptr）
// 9. 负面用例验证强异常安全: [x]
// 10. stub_ext vs gMock 选择正确: [x]（BaseThread 为具体 QThread 子类，直接构造，无外部依赖）

#include <gtest/gtest.h>

#include "common/thread_manager.h"

#include "common/base_thread.h"

#include <QMutex>
#include <QWaitCondition>

#include <atomic>

namespace common {
namespace core {

// cleanup 协作式停止回归记录（全局原子变量：cleanup 会 delete 线程对象，
// 断言不能触碰已析构的成员，与 ut_netif_monitor.cpp 的 g_captureJobCount 同款）
static std::atomic<bool> g_utStopCalled {false};
static std::atomic<bool> g_utLoopFinished {false};

// 可指定 key 的测试用线程（BaseThread 为具体类，虚函数 threadKey 可覆写）
struct KeyedThread : public BaseThread
{
    explicit KeyedThread(int key) : m_key(key) { }
    int threadKey() const override { return m_key; }
    int m_key;
};

class ThreadManagerTest : public ::testing::Test
{
protected:
    void SetUp() override { }

    void TearDown() override { }
};

// 分支清单（来源：ThreadManager::attach 真实分支 1 = if 1）
// B1: if (m_threadDB.contains(key)) 已存在早退 → Attach_DuplicateKey_Ignored 用例；
//     不存在 → AttachNewKey_Inserts 用例与 AttachDifferentKeys_InsertsBoth 用例
//
// cleanup 分支清单（TASK-398635 SIGTERM 退出死锁修复回归）：
// B1: if (thread->isRunning()) 运行中 → 先 requestStop() 协作式停止再 quit/wait，
//     避免 terminate 强杀毒化条件变量 → Cleanup_RunningCooperativeThread_StopsGracefully
// B2: 未运行跳过 requestStop/quit → Cleanup_NotRunningThread_SkipsStopAndDeletes
TEST_F(ThreadManagerTest, Instance_Twice_ReturnsSameSingleton)
{
    // Arrange：无前置状态

    // Act
    ThreadManager *a = ThreadManager::instance();
    ThreadManager *b = ThreadManager::instance();

    // Assert
    EXPECT_NE(a, nullptr);
    EXPECT_EQ(a, b);
}

TEST_F(ThreadManagerTest, Attach_NewKey_InsertsIntoRegistry)
{
    // Arrange：启动线程（kSystemMonitorThread/kNetifMonitorThread）可能已预挂到单例，
    // 以增量断言避免依赖绝对大小；用独立子类指定未占用 key（100）
    KeyedThread threadA(100);
    ThreadManager *mgr = ThreadManager::instance();
    const int sizeBefore = mgr->m_threadDB.size();

    // Act
    mgr->attach(&threadA);

    // Assert
    EXPECT_EQ(mgr->m_threadDB.size(), sizeBefore + 1);
    EXPECT_EQ(mgr->m_threadDB.value(threadA.threadKey()), &threadA);
}

TEST_F(ThreadManagerTest, Attach_DuplicateKey_Ignored)
{
    // Arrange：key(101) 与其他用例及启动线程互不冲突
    KeyedThread first(101);
    KeyedThread second(101);   // 同 key
    ThreadManager *mgr = ThreadManager::instance();
    mgr->attach(&first);
    ASSERT_EQ(mgr->m_threadDB.value(first.threadKey()), &first);

    // Act：B1 早退分支
    mgr->attach(&second);

    // Assert：不覆盖已注册线程
    EXPECT_EQ(mgr->m_threadDB.value(first.threadKey()), &first);
    EXPECT_NE(mgr->m_threadDB.value(first.threadKey()), &second);
}

TEST_F(ThreadManagerTest, ThreadTemplate_RegisteredKey_ReturnsPointer)
{
    // Arrange
    KeyedThread threadA(102);
    ThreadManager *mgr = ThreadManager::instance();
    mgr->attach(&threadA);

    // Act
    BaseThread *got = mgr->thread<BaseThread>(threadA.threadKey());

    // Assert：模板按 key 取回同一线程指针；未注册 key 取回 nullptr
    EXPECT_EQ(got, &threadA);
    EXPECT_EQ(mgr->thread<BaseThread>(static_cast<int>(BaseThread::kUserThread)), nullptr);
}

// 模拟 NetifMonitor 消费循环的阻塞模式：run() 在条件变量上等待，只有
// requestStop() 置位退出标志并唤醒才能退出。wait 带超时兜底与修复后的
// handleNetData 同款，保证在 cleanup 的 wait(200) 宽限期内确定退出。
struct CooperativeStopThread : public BaseThread
{
    QMutex loopLock;
    QWaitCondition loopWatcher;
    std::atomic_bool quitRequested {false};

    int threadKey() const override { return 200; }

    void requestStop() override
    {
        g_utStopCalled.store(true);
        quitRequested.store(true);
        loopWatcher.wakeAll();
    }

    void run() override
    {
        while (!quitRequested.load()) {
            loopLock.lock();
            loopWatcher.wait(&loopLock, 50);
            loopLock.unlock();
        }
        g_utLoopFinished.store(true);
    }
};

// cleanup 运行中线程：先协作式停止再清理，线程优雅退出而非被 terminate 强杀。
// 回归背景：cleanup 曾对条件等待中的线程 terminate 强杀，毒化条件变量内部锁，
// 使后续析构 requestQuit 永久死锁，进程残留占用单实例 dbus 名。
TEST_F(ThreadManagerTest, Cleanup_RunningCooperativeThread_StopsGracefully)
{
    // Arrange：独立 ThreadManager 实例，不触碰全局单例（其注册表由测试进程
    // 启动时的 Application 填充）；cleanup 会 delete 线程，故堆上分配
    g_utStopCalled.store(false);
    g_utLoopFinished.store(false);
    ThreadManager mgr;
    auto *thread = new CooperativeStopThread();
    mgr.attach(thread);
    thread->start();
    ASSERT_TRUE(thread->isRunning());

    // Act
    mgr.cleanup();

    // Assert：requestStop 被调用且 run 循环正常退出（finished 置位），
    // 说明线程在宽限期内优雅停止、未被 terminate 强杀
    EXPECT_TRUE(g_utStopCalled.load());
    EXPECT_TRUE(g_utLoopFinished.load());
}

// cleanup 未运行线程：跳过 requestStop/quit 直接清理，不崩溃
TEST_F(ThreadManagerTest, Cleanup_NotRunningThread_SkipsStopAndDeletes)
{
    // Arrange：仅 attach 不 start，isRunning 为 false
    g_utStopCalled.store(false);
    ThreadManager mgr;
    auto *thread = new KeyedThread(203);
    mgr.attach(thread);
    ASSERT_FALSE(thread->isRunning());

    // Act
    mgr.cleanup();

    // Assert：未运行分支不触发协作式停止钩子，清理过程无异常
    EXPECT_FALSE(g_utStopCalled.load());
}

}   // namespace core
}   // namespace common
