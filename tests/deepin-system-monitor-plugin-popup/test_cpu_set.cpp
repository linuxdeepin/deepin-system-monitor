// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// popup 模块 CPUSet 单元测试
// 被测类：core::system::CPUSet（deepin-system-monitor-plugin-popup/system/cpu_set.cpp）
//
// 说明：popup 版 CPUSet 与主程序版同名同结构，但读取链路独立实现：
//   - read_stats()：fopen("/proc/stat") + fgets/sscanf 解析整机与分核 jiffies；
//   - read_overall_info()：两次 QProcess（cat /proc/cpuinfo、lscpu），前者按
//     processor 块解析 CPUInfo 列表，后者按 "键: 值" 填充整机信息表。
// update() 内部会走 read_stats() 的 btime 分支（依赖已 attach 的 SystemMonitorThread），
// 故用例统一用打桩把 /proc/stat 与 QProcess 输出换成受控内容，不依赖宿主环境。

#include <gtest/gtest.h>
#include <QByteArray>
#include <QFile>
#include <QList>
#include <QProcess>
#include <QString>
#include <QTemporaryDir>

#include "system/cpu_set.h"
#include "system/private/cpu_set_p.h"
#include "stub.h"

#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

using core::system::CPUSet;
using core::system::CPUUsage;
using core::system::CPUStat;

namespace {

// /proc/stat 内容重定向：open+fdopen 直穿（fopen 符号已被本打桩替换）
QString g_fakeStatPath;

FILE *stub_fopen_fake_stat(const char *path, const char *mode)
{
    Q_UNUSED(path);
    Q_UNUSED(mode);
    int fd = ::open(g_fakeStatPath.toLocal8Bit().constData(), O_RDONLY);
    return fd >= 0 ? fdopen(fd, "r") : nullptr;
}

FILE *stub_fopen_always_null(const char *path, const char *mode)
{
    Q_UNUSED(path);
    Q_UNUSED(mode);
    return nullptr;
}

// QProcess 子进程输出队列：按调用次序依次吐出 cpuinfo / lscpu 文本
QList<QByteArray> g_qprocOutputs;

void stub_qproc_start(QProcess *self, const QString &program, const QStringList &arguments,
                      QIODevice::OpenMode mode)
{
    Q_UNUSED(self);
    Q_UNUSED(program);
    Q_UNUSED(arguments);
    Q_UNUSED(mode);
}

QByteArray stub_qproc_read_stdout(QProcess *self)
{
    Q_UNUSED(self);
    if (g_qprocOutputs.isEmpty())
        return {};
    return g_qprocOutputs.takeFirst();
}

const char *const kCpuinfoText =
    "processor\t: 0\n"
    "vendor_id\t: GenuineIntel\n"
    "cpu MHz\t\t: 1200.000\n"
    "core id\t\t: 2\n"
    "model name\t: Intel(R) Core(TM) i7 CPU\n"
    "cache size\t: 8192 KB\n"
    "\n"
    "processor\t: 1\n"
    "vendor_id\t: AuthenticAMD\n"
    "core id\t\t: 3\n"
    "model name\t: AMD Ryzen\n";

const char *const kLscpuText =
    "Architecture:          x86_64\n"
    "CPU(s):                8\n"
    "Vendor ID:             GenuineIntel\n"
    "Model name:            Intel(R) Core(TM) i7\n"
    "Socket(s):             1\n"
    "Virtualization:        VT-x\n"
    "CPU MHz:               1200.000\n"
    "CPU min MHz:           800.0000\n"
    "CPU max MHz:           4000.0000\n"
    "L1d cache:             32 KiB\n"
    "L1i cache:             32 KiB\n"
    "L2 cache:              256 KiB\n"
    "L3 cache:              8192 KiB\n";

const char *const kProcStatText =
    "cpu  100 0 200 700 0 0 10 0 0 0\n"
    "cpu0 10 0 20 70 0 0 1 0 0 0\n"
    "cpu1 90 0 180 630 0 0 9 0 0 0\n";

void prepareStatFile(const QString &content, QTemporaryDir &dir, QString &outPath)
{
    outPath = dir.path() + "/stat.txt";
    QFile f(outPath);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly | QIODevice::Text));
    f.write(content.toUtf8());
    f.close();
    g_fakeStatPath = outPath;
}

}  // namespace

class PopupCpuSetTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_stub.clear();
        g_fakeStatPath.clear();
        g_qprocOutputs.clear();
        m_tester = new CPUSet();
    }

    void TearDown() override
    {
        m_stub.clear();
        delete m_tester;
        m_tester = nullptr;
        g_fakeStatPath.clear();
        g_qprocOutputs.clear();
    }

    void stubQProc(const QList<QByteArray> &outputs)
    {
        g_qprocOutputs = outputs;
        m_stub.set((void (QProcess::*)(const QString &, const QStringList &, QIODevice::OpenMode))
                   ADDR(QProcess, start), stub_qproc_start);
        m_stub.set((QByteArray (QProcess::*)())ADDR(QProcess, readAllStandardOutput),
                   stub_qproc_read_stdout);
    }

    Stub m_stub;
    CPUSet *m_tester = nullptr;
};

// ═══════════════════ 默认状态 getter ═══════════════════

TEST_F(PopupCpuSetTest, DefaultCtor_AllInfoGettersReturnDefaults)
{
    // Act + Assert：未 update 前整机信息表为空，各 getter 返回空/0/默认译文
    EXPECT_TRUE(m_tester->modelName().isEmpty());
    EXPECT_TRUE(m_tester->vendor().isEmpty());
    EXPECT_EQ(m_tester->cpuCount(), 0);
    EXPECT_EQ(m_tester->socketCount(), 0);
    EXPECT_EQ(m_tester->virtualization(), QStringLiteral("Not support"));
    EXPECT_TRUE(m_tester->l1dCache().isEmpty());
    EXPECT_TRUE(m_tester->l1iCache().isEmpty());
    EXPECT_TRUE(m_tester->l2Cache().isEmpty());
    EXPECT_TRUE(m_tester->l3Cache().isEmpty());
    // 默认 CPUInfo 的 core id 为 -1，coreID() 以字符串形式返回
    EXPECT_EQ(m_tester->coreId(0), QStringLiteral("-1"));
    EXPECT_EQ(m_tester->coreId(5), QStringLiteral("-1"));
}

TEST_F(PopupCpuSetTest, DefaultCtor_StatUsageAndDb_StartEmpty)
{
    // Act + Assert：默认统计/占用结构存在且为零值，分核库为空
    const CPUStat stat = m_tester->stat();
    const CPUUsage usage = m_tester->usage();
    ASSERT_NE(stat, nullptr);
    ASSERT_NE(usage, nullptr);
    EXPECT_EQ(stat->user, 0ULL);
    EXPECT_EQ(usage->total, 0ULL);
    EXPECT_TRUE(m_tester->cpuLogicName().isEmpty());
    EXPECT_EQ(m_tester->statDB("cpu0"), nullptr);
    EXPECT_EQ(m_tester->usageDB("cpu0"), nullptr);
    // 未 update 时差值为下限 1
    EXPECT_EQ(m_tester->getUsageTotalDelta(), 1ULL);
}

TEST_F(PopupCpuSetTest, CopyCtorAndAssign_SharesData)
{
    // Arrange
    QMap<QString, QString> fakeInfo;
    fakeInfo["CPU(s)"] = "4";
    fakeInfo["Socket(s)"] = "2";
    m_tester->d->m_info = fakeInfo;
    // Act
    CPUSet copy(*m_tester);
    CPUSet assigned;
    assigned = *m_tester;
    assigned = assigned;   // 自赋值分支
    // Assert：共享数据指针语义，副本读到同样的值
    EXPECT_EQ(copy.cpuCount(), 4);
    EXPECT_EQ(copy.socketCount(), 2);
    EXPECT_EQ(assigned.cpuCount(), 4);
    EXPECT_EQ(assigned.socketCount(), 2);
}

// ═══════════════════ read_stats ═══════════════════

TEST_F(PopupCpuSetTest, ReadStats_FopenFails_KeepsZeroState)
{
    // Arrange：fopen 返回空指针（/proc/stat 打开失败分支）
    m_stub.set(fopen, stub_fopen_always_null);
    // Act
    m_tester->read_stats();
    // Assert：保持零状态，不产生分核条目
    EXPECT_EQ(m_tester->stat()->user, 0ULL);
    EXPECT_EQ(m_tester->usage()->total, 0ULL);
    EXPECT_TRUE(m_tester->cpuLogicName().isEmpty());
}

TEST_F(PopupCpuSetTest, ReadStats_ValidContent_PopulatesOverallAndPerCpu)
{
    // Arrange
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    prepareStatFile(QString::fromUtf8(kProcStatText), dir, g_fakeStatPath);
    m_stub.set(fopen, stub_fopen_fake_stat);
    // Act
    m_tester->read_stats();
    // Assert：整机 stat/usage 与分核库均按行解析入表
    EXPECT_EQ(m_tester->stat()->user, 100ULL);
    EXPECT_EQ(m_tester->stat()->nice, 0ULL);
    EXPECT_EQ(m_tester->stat()->sys, 200ULL);
    EXPECT_EQ(m_tester->stat()->idle, 700ULL);
    EXPECT_EQ(m_tester->stat()->softirq, 10ULL);
    EXPECT_EQ(m_tester->usage()->total, 1010ULL);
    EXPECT_EQ(m_tester->usage()->idle, 700ULL);
    ASSERT_EQ(m_tester->cpuLogicName().size(), 2);
    ASSERT_NE(m_tester->statDB("cpu0"), nullptr);
    EXPECT_EQ(m_tester->statDB("cpu0")->user, 10ULL);
    EXPECT_EQ(m_tester->usageDB("cpu0")->total, 101ULL);
    ASSERT_NE(m_tester->statDB("cpu1"), nullptr);
    EXPECT_EQ(m_tester->usageDB("cpu1")->total, 909ULL);
}

TEST_F(PopupCpuSetTest, ReadStats_MalformedLines_SkippedWithoutCrash)
{
    // Arrange：整机行字段不足 10 个、分核行字段不足 11 个、无关键行
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    prepareStatFile(QStringLiteral("cpu x y z\n"
                                   "cpu0 x y z\n"
                                   "intr 100 0 0\n"),
                    dir, g_fakeStatPath);
    m_stub.set(fopen, stub_fopen_fake_stat);
    // Act
    m_tester->read_stats();
    // Assert：畸形行被跳过（sscanf 计数不足），统计保持零值
    EXPECT_EQ(m_tester->stat()->user, 0ULL);
    EXPECT_EQ(m_tester->usage()->total, 0ULL);
    EXPECT_TRUE(m_tester->cpuLogicName().isEmpty());
}

// ═══════════════════ read_overall_info / update ═══════════════════

TEST_F(PopupCpuSetTest, ReadOverallInfo_ParsesCpuinfoAndLscpu)
{
    // Arrange：cpuinfo 两个 processor 块 + lscpu 整机键值
    stubQProc({QByteArray(kCpuinfoText), QByteArray(kLscpuText)});
    // Act
    m_tester->read_overall_info();
    // Assert：整机信息表填充完整，分核 CPUInfo 列表两条
    EXPECT_EQ(m_tester->modelName(), QStringLiteral("Intel(R) Core(TM) i7"));
    EXPECT_EQ(m_tester->vendor(), QStringLiteral("GenuineIntel"));
    EXPECT_EQ(m_tester->cpuCount(), 8);
    EXPECT_EQ(m_tester->socketCount(), 1);
    EXPECT_EQ(m_tester->virtualization(), QStringLiteral("VT-x"));
    EXPECT_EQ(m_tester->l1dCache(), QStringLiteral("32 KiB"));
    EXPECT_EQ(m_tester->l1iCache(), QStringLiteral("32 KiB"));
    EXPECT_EQ(m_tester->l2Cache(), QStringLiteral("256 KiB"));
    EXPECT_EQ(m_tester->l3Cache(), QStringLiteral("8192 KiB"));
    EXPECT_FALSE(m_tester->curFreq().isEmpty());
    EXPECT_FALSE(m_tester->minFreq().isEmpty());
    EXPECT_FALSE(m_tester->maxFreq().isEmpty());
    ASSERT_EQ(m_tester->d->m_infos.size(), 2);
    EXPECT_EQ(m_tester->coreId(0), QStringLiteral("2"));
    EXPECT_EQ(m_tester->coreId(1), QStringLiteral("3"));
}

TEST_F(PopupCpuSetTest, ReadOverallInfo_EmptyProcessOutput_LeavesInfoEmpty)
{
    // Arrange：两个子进程均无输出
    stubQProc({QByteArray(), QByteArray()});
    // Act
    m_tester->read_overall_info();
    // Assert：信息表被清空且无分核条目
    EXPECT_EQ(m_tester->d->m_infos.size(), 0);
    EXPECT_EQ(m_tester->cpuCount(), 0);
    EXPECT_TRUE(m_tester->modelName().isEmpty());
}

TEST_F(PopupCpuSetTest, ReadOverallInfo_LscpuWithoutVirtualization_ShowsNotSupport)
{
    // Arrange：lscpu 无 Virtualization 行（预置旧值验证被清空）
    m_tester->d->m_info.insert("Virtualization", QStringLiteral("VT-x"));
    stubQProc({QByteArray(kCpuinfoText), QByteArray("CPU(s):               2\n")});
    // Act
    m_tester->read_overall_info();
    // Assert
    EXPECT_EQ(m_tester->virtualization(), QStringLiteral("Not support"));
    EXPECT_EQ(m_tester->cpuCount(), 2);
}

TEST_F(PopupCpuSetTest, Update_ValidSources_RefreshesStatsAndDelta)
{
    // Arrange：/proc/stat 走受控临时文件（不含 btime 行），子进程输出走队列
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    prepareStatFile(QString::fromUtf8(kProcStatText), dir, g_fakeStatPath);
    m_stub.set(fopen, stub_fopen_fake_stat);
    stubQProc({QByteArray(kCpuinfoText), QByteArray(kLscpuText),
               QByteArray(kCpuinfoText), QByteArray(kLscpuText)});
    // Act：连续两次 update（每次各消费一组 cpuinfo/lscpu 输出）
    m_tester->update();
    m_tester->update();
    // Assert
    EXPECT_EQ(m_tester->usage()->total, 1010ULL);
    EXPECT_EQ(m_tester->stat()->idle, 700ULL);
    EXPECT_EQ(m_tester->cpuCount(), 8);
    // 两次 update 后 current == last → 差值下限为 1
    EXPECT_EQ(m_tester->getUsageTotalDelta(), 1ULL);
}
