// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// popup 模块 ProcessTableModel 单元测试
// 被测类：core::process::ProcessTableModel
//         （deepin-system-monitor-plugin-popup/model/process_table_model.cpp）
//
// 说明：模型内部只持有 m_procIdList / m_processList 两份内存副本，故用例以
// -fno-access-control 直接注入构造好的 Process（valid/state/name/cpu 均由测试
// 指定），对 data()/headerData()/flags()/getProcess*/removeProcess/updateProcessState
// 的各角色与分支做精确断言；updateProcessListDelay 走真实 ProcessDB 进程集
// （Application 构造已拉起 SystemMonitorThread），断言增删改三路的行数变化。

#include <gtest/gtest.h>
#include <QApplication>
#include <QSignalSpy>
#include <QString>
#include <QVariant>

#include "model/process_table_model.h"
#include "process/process_db.h"
#include "process/process_set.h"
#include "process/private/process_p.h"
#include "stubext.h"

#include <unistd.h>

using core::process::Process;
using core::process::ProcessDB;
using core::process::ProcessPriority;
// 注意：popup 的 ProcessTableModel 定义在全局命名空间（头文件内 using namespace core::process）

namespace {

// 构造一个「有效」进程对象：valid=true + 指定 state/name/cpu
Process makeProc(pid_t pid, const QString &name, char state, qreal cpu)
{
    Process p(pid);
    p.d->valid = true;
    p.d->state = state;
    p.d->name = name;
    p.d->apptype = 2;
    p.setDisplayName(name);
    p.setCpu(cpu);
    return p;
}

// 把单个进程塞进模型（同步 m_procIdList 与 m_processList）
void appendToModel(ProcessTableModel &model, const Process &p)
{
    model.m_procIdList << p.pid();
    model.m_processList << p;
}

}  // namespace

class PopupProcessTableModelTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_stub.clear();
        m_model = new ProcessTableModel();
    }

    void TearDown() override
    {
        m_stub.clear();
        delete m_model;
        m_model = nullptr;
    }

    stub_ext::StubExt m_stub;
    ProcessTableModel *m_model = nullptr;
};

// ═══════════════════ 基本模型信息 ═══════════════════

TEST_F(PopupProcessTableModelTest, RowAndColumnCount_EmptyModel_ZeroRowsAndThreeColumns)
{
    // Act + Assert：初始无行，列数为 kProcessColumnCount(3)
    EXPECT_EQ(m_model->rowCount(), 0);
    EXPECT_EQ(m_model->columnCount(), 3);
}

TEST_F(PopupProcessTableModelTest, HeaderData_DisplayAndAccessibleText_ReturnTranslatedNames)
{
    // Act
    const QVariant name = m_model->headerData(ProcessTableModel::kProcessNameColumn,
                                              Qt::Horizontal, Qt::DisplayRole);
    const QVariant cpu = m_model->headerData(ProcessTableModel::kProcessCPUColumn,
                                             Qt::Horizontal, Qt::AccessibleTextRole);
    // Assert：两列标题非空且可区分
    EXPECT_FALSE(name.toString().isEmpty());
    EXPECT_FALSE(cpu.toString().isEmpty());
    EXPECT_NE(name.toString(), cpu.toString());
}

TEST_F(PopupProcessTableModelTest, HeaderData_AlignmentAndSortOrderRoles)
{
    // Act + Assert：列头对齐为左对齐垂直居中，初始排序为降序
    const QVariant align = m_model->headerData(0, Qt::Horizontal, Qt::TextAlignmentRole);
    EXPECT_EQ(align.toInt(), int(Qt::AlignLeft | Qt::AlignVCenter));
    const QVariant sortOrder = m_model->headerData(0, Qt::Horizontal, Qt::InitialSortOrderRole);
    EXPECT_EQ(sortOrder.toInt(), int(Qt::DescendingOrder));
}

TEST_F(PopupProcessTableModelTest, Flags_InvalidAndValidIndex_Distinguishes)
{
    // Act + Assert：无效索引无标志，有效索引可选中可交互
    EXPECT_EQ(m_model->flags(QModelIndex()), Qt::NoItemFlags);
    appendToModel(*m_model, makeProc(1001, QStringLiteral("p1"), 'R', 1.0));
    EXPECT_EQ(m_model->flags(m_model->index(0, 0)), Qt::ItemIsEnabled | Qt::ItemIsSelectable);
}

// ═══════════════════ data() 各角色 ═══════════════════

TEST_F(PopupProcessTableModelTest, Data_InvalidIndexOrRow_ReturnsInvalidVariant)
{
    // Assert：无效索引
    EXPECT_FALSE(m_model->data(QModelIndex()).isValid());
    // Arrange：注入一行，但用越界行号访问
    appendToModel(*m_model, makeProc(1002, QStringLiteral("p2"), 'R', 2.0));
    // Assert：越界行返回无效 QVariant
    EXPECT_FALSE(m_model->data(m_model->index(5, 0)).isValid());
    // Assert：列号走 default 分支返回无效（PID 列在 DisplayRole 下无数据）
    EXPECT_FALSE(m_model->data(m_model->index(0, ProcessTableModel::kProcessPIDColumn)).isValid());
}

TEST_F(PopupProcessTableModelTest, Data_DisplayRole_NameAndCpuColumns)
{
    // Arrange
    appendToModel(*m_model, makeProc(1003, QStringLiteral("alpha"), 'R', 12.5));
    // Act
    const QVariant name = m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                                        Qt::DisplayRole);
    const QVariant cpu = m_model->data(m_model->index(0, ProcessTableModel::kProcessCPUColumn),
                                       Qt::DisplayRole);
    // Assert：名称列取 displayName，CPU 列按 1 位小数并带 %
    EXPECT_EQ(name.toString(), QStringLiteral("alpha"));
    EXPECT_EQ(cpu.toString(), QStringLiteral("12.5%"));
}

TEST_F(PopupProcessTableModelTest, Data_DisplayRole_ZombieProcess_PrependsNoResponseTag)
{
    // Arrange：僵尸态 'Z'
    appendToModel(*m_model, makeProc(1004, QStringLiteral("zomb"), 'Z', 0.0));
    // Act
    const QVariant name = m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                                        Qt::AccessibleTextRole);
    // Assert：显示文案带 "(No response)" 前缀
    EXPECT_TRUE(name.toString().contains(QStringLiteral("No response")));
    EXPECT_TRUE(name.toString().contains(QStringLiteral("zomb")));
}

TEST_F(PopupProcessTableModelTest, Data_DisplayRole_StoppedProcess_PrependsSuspendTag)
{
    // Arrange：暂停态 'T'
    appendToModel(*m_model, makeProc(1005, QStringLiteral("stopped"), 'T', 0.0));
    // Act
    const QVariant name = m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                                        Qt::DisplayRole);
    // Assert：显示文案带 "(Suspend)" 前缀
    EXPECT_TRUE(name.toString().contains(QStringLiteral("Suspend")));
    EXPECT_TRUE(name.toString().contains(QStringLiteral("stopped")));
}

TEST_F(PopupProcessTableModelTest, Data_UserRoles_ExposeRawNameCpuAndPid)
{
    // Arrange
    appendToModel(*m_model, makeProc(1006, QStringLiteral("beta"), 'R', 33.25));
    // Act + Assert：UserRole 返回原始 name/cpu；UserRole+4 返回 pid 字符串
    EXPECT_EQ(m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                            Qt::UserRole).toString(),
              QStringLiteral("beta"));
    EXPECT_DOUBLE_EQ(m_model->data(m_model->index(0, ProcessTableModel::kProcessCPUColumn),
                                   Qt::UserRole).toDouble(),
                     33.25);
    EXPECT_EQ(m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                            Qt::UserRole + 4).toString(),
              QStringLiteral("1006"));
    // UserRole+1 与未定义角色走 default 分支，返回无效 QVariant
    EXPECT_FALSE(m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                               Qt::UserRole + 1).isValid());
    // 未定义的 UserRole+3 返回 appType
    EXPECT_TRUE(m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                              Qt::UserRole + 3).isValid());
}

TEST_F(PopupProcessTableModelTest, Data_DecorationRole_ReturnsProcessIconVariant)
{
    // Arrange
    appendToModel(*m_model, makeProc(1007, QStringLiteral("gamma"), 'R', 1.0));
    // Act：名称列返回 QIcon，其他列走 default 返回无效
    const QVariant icon = m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                                        Qt::DecorationRole);
    const QVariant other = m_model->data(m_model->index(0, ProcessTableModel::kProcessCPUColumn),
                                         Qt::DecorationRole);
    // Assert
    EXPECT_EQ(icon.canConvert<QIcon>(), true);
    EXPECT_FALSE(other.isValid());
}

TEST_F(PopupProcessTableModelTest, Data_TextAlignmentRole_AndWarningColorForSpecialStates)
{
    // Arrange
    appendToModel(*m_model, makeProc(1008, QStringLiteral("delta"), 'T', 0.0));
    // Act
    const QVariant nameAlign = m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                                             Qt::TextAlignmentRole);
    const QVariant cpuAlign = m_model->data(m_model->index(0, ProcessTableModel::kProcessCPUColumn),
                                            Qt::TextAlignmentRole);
    const QVariant pidAlign = m_model->data(m_model->index(0, ProcessTableModel::kProcessPIDColumn),
                                            Qt::TextAlignmentRole);
    // Assert：名称左对齐、CPU 右对齐、其余列无对齐值
    EXPECT_EQ(nameAlign.toInt(), int(Qt::AlignLeft | Qt::AlignVCenter));
    EXPECT_EQ(cpuAlign.toInt(), int(Qt::AlignRight | Qt::AlignVCenter));
    EXPECT_FALSE(pidAlign.isValid());
    // Assert：暂停态名称列返回 TextWarning 配色；CPU 列无配色
    const QVariant warnColor = m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                                             Qt::UserRole + 2);
    EXPECT_TRUE(warnColor.isValid());
    EXPECT_FALSE(m_model->data(m_model->index(0, ProcessTableModel::kProcessCPUColumn),
                               Qt::UserRole + 2).isValid());
}

TEST_F(PopupProcessTableModelTest, Data_InvalidProcess_RowsReturnInvalidVariant)
{
    // Arrange：注入一个 valid=false 的进程（默认构造）
    m_model->m_procIdList << 1009;
    m_model->m_processList << Process(1009);
    // Act + Assert：isValid() 为假时任何角色都返回无效 QVariant
    EXPECT_FALSE(m_model->data(m_model->index(0, ProcessTableModel::kProcessNameColumn),
                               Qt::DisplayRole).isValid());
}

// ═══════════════════ 按 pid 查询与修改 ═══════════════════

TEST_F(PopupProcessTableModelTest, GetProcessAndState_MissingPid_ReturnDefaults)
{
    // Act + Assert：pid 不在模型内时返回默认 Process / 状态 0
    EXPECT_FALSE(m_model->getProcess(4242).isValid());
    EXPECT_EQ(m_model->getProcessState(4242), 0);
    EXPECT_EQ(m_model->getProcessPriority(4242), core::process::kInvalidPriority);
}

TEST_F(PopupProcessTableModelTest, RemoveProcess_ExistingRow_RemovesFromModel)
{
    // Arrange
    appendToModel(*m_model, makeProc(1010, QStringLiteral("e"), 'R', 1.0));
    appendToModel(*m_model, makeProc(1011, QStringLiteral("f"), 'R', 1.0));
    ASSERT_EQ(m_model->rowCount(), 2);
    // Act：删除第 0 行对应的 pid；再删一个不存在的 pid（无操作）
    m_model->removeProcess(1010);
    m_model->removeProcess(9999);
    // Assert：仅剩 1 行且为 pid 1011
    EXPECT_EQ(m_model->rowCount(), 1);
    EXPECT_EQ(m_model->m_procIdList.at(0), 1011);
}

TEST_F(PopupProcessTableModelTest, UpdateProcessState_ExistingRow_UpdatesStateAndEmitsDataChanged)
{
    // Arrange
    appendToModel(*m_model, makeProc(1012, QStringLiteral("g"), 'R', 1.0));
    QSignalSpy spy(m_model, &QAbstractItemModel::dataChanged);
    // Act：更新已存在 pid 的状态，再更新不存在的 pid
    m_model->updateProcessState(1012, 'Z');
    m_model->updateProcessState(9999, 'Z');
    // Assert：状态已写入进程副本，dataChanged 仅触发一次
    EXPECT_EQ(m_model->m_processList.at(0).state(), 'Z');
    EXPECT_EQ(spy.count(), 1);
}

TEST_F(PopupProcessTableModelTest, GetProcessState_ExistingPid_DelegatesToRealProcessSet)
{
    // Arrange：模型记录了本进程 pid；ProcessDB 进程集为真实单例
    const pid_t self = ::getpid();
    appendToModel(*m_model, makeProc(self, QStringLiteral("self"), 'R', 0.0));
    // Act：模型按 pid 委托进程集取真实进程副本，再读取其状态/优先级
    const Process real = ProcessDB::instance()->processSet()->getProcessById(self);
    const char state = m_model->getProcessState(self);
    const Process proc = m_model->getProcess(self);
    const ProcessPriority prio = m_model->getProcessPriority(self);
    // Assert：三项均与进程集中该 pid 的真实记录严格一致
    EXPECT_EQ(state, real.state());
    EXPECT_EQ(proc.pid(), real.pid());
    EXPECT_EQ(prio, core::process::getProcessPriorityStub(real.priority()));
}

TEST_F(PopupProcessTableModelTest, UpdateProcessListDelay_RealProcessSet_InsertsRowsAndEmitsUpdated)
{
    // Arrange：注入一个脏 pid，刷新时应被移除（覆盖 remove 分支）
    const pid_t ghost = 999999;
    appendToModel(*m_model, makeProc(ghost, QStringLiteral("ghost"), 'R', 0.0));
    auto *spyModel = new QSignalSpy(m_model, &ProcessTableModel::modelUpdated);
    // Act：第一次刷新（插入真实进程 + 移除脏 pid），第二次刷新（走 update 分支）
    m_model->updateProcessListDelay();
    m_model->updateProcessListDelay();
    // Assert：模型行数与进程集一致，脏 pid 已移除，modelUpdated 触发两次
    const int expected = ProcessDB::instance()->processSet()->getPIDList().size();
    EXPECT_EQ(m_model->rowCount(), expected);
    EXPECT_FALSE(m_model->m_procIdList.contains(ghost));
    EXPECT_EQ(spyModel->count(), 2);
    delete spyModel;
}

TEST_F(PopupProcessTableModelTest, UpdateProcessList_SchedulesDelayedRefresh)
{
    // Arrange
    appendToModel(*m_model, makeProc(999998, QStringLiteral("ghost2"), 'R', 0.0));
    // Act：调度异步刷新并跑事件循环等待定时器
    m_model->updateProcessList();
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    // Assert：异步回调执行后脏 pid 被移除
    EXPECT_FALSE(m_model->m_procIdList.contains(999998));
}
