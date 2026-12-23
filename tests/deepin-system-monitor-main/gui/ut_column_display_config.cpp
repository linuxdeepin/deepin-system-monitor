// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// UT_ColumnDisplayConfig: V-11036 列表显示联动配置单元测试
//
// 覆盖：
// - Toolbar 新增性能监控 tab 按钮（存在、按钮组顺序、信号）
// - PerformanceMonitorPage：详情页首次显示才创建、离开即释放、显示模式切换校验
// - ProcessTableView / SystemServiceTableView：DSettings ↔ 表头列可见性双向联动
// - 用户模式使用 users_columns 配置组（user_col_*）
// - 升级迁移：DSettings 无记录时以表头快照回填，不覆盖用户自定义
// - settings.json 列默认值与表格代码默认值一致
// - 列复选框悬挂连接回归（确定性断言，非依赖 UAF 崩溃）
// - 设置对话框翻译上下文（QObject）不得再被改动

#include "toolbar.h"
#include "performance_monitor_page.h"
#include "process_table_view.h"
#include "system_service_table_view.h"
#include "column_display_sync.h"
#include "system_monitor_settings.h"
#include "cpu_detail_widget.h"
#include "model/process_table_model.h"
#include "model/system_service_table_model.h"
#include "application.h"
#include "main_window.h"
#include "dialog/systemprotectionsetting.h"
#include "wm/wm_info.h"
#include "settings.h"

#include "stub.h"
#include <gtest/gtest.h>
#include "addr_pri.h"

#include <QSignalSpy>
#include <QTest>
#include <DSettings>
#include <DSettingsOption>
#include <DSettingsGroup>
#include <QLabel>
#include <QGridLayout>
#include <QTranslator>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFile>
#include <QCheckBox>
#include <DButtonBox>
#include <DStackedWidget>

ACCESS_PRIVATE_FIELD(Toolbar, DButtonBoxButton *, m_perfMonitorBtn)
ACCESS_PRIVATE_FIELD(Toolbar, DButtonBoxButton *, m_procBtn)
ACCESS_PRIVATE_FIELD(Toolbar, DButtonBoxButton *, m_svcBtn)
ACCESS_PRIVATE_FIELD(Toolbar, CustomButtonBox *, m_switchFuncTabBtnGrp)
ACCESS_PRIVATE_FIELD(MainWindow, DStackedWidget *, m_pages)
ACCESS_PRIVATE_FIELD(MainWindow, PerformanceMonitorPage *, m_perfMonitorPage)
ACCESS_PRIVATE_FIELD(PerformanceMonitorPage, DStackedWidget *, m_views)

namespace {

// 列显示默认值基准表：settings.json 的 default 必须与表格代码中的默认可见性一致
// （表格侧默认值见 process_table_view.cpp / system_service_table_view.cpp 的
//  !settingsLoaded 分支）。任一列调整默认值时本表同步更新，避免两处漂移。
struct ColumnDefault {
    const char *key;
    bool visible;
};

const ColumnDefault kProcessColumnDefaults[] = {
    {"setting.processes_columns.proc_col_0", true},    // CPU
    {"setting.processes_columns.proc_col_1", false},   // User
    {"setting.processes_columns.proc_col_2", true},    // Memory
    {"setting.processes_columns.proc_col_3", false},   // Share Memory
    {"setting.processes_columns.proc_col_4", false},   // Virtual Memory
    {"setting.processes_columns.proc_col_5", true},    // Upload
    {"setting.processes_columns.proc_col_6", true},    // Download
    {"setting.processes_columns.proc_col_7", false},   // Disk Read
    {"setting.processes_columns.proc_col_8", false},   // Disk Write
    {"setting.processes_columns.proc_col_9", true},    // PID
    {"setting.processes_columns.proc_col_10", false},  // Nice
    {"setting.processes_columns.proc_col_11", false},  // Priority
};

const ColumnDefault kServiceColumnDefaults[] = {
    {"setting.services_columns.svc_col_0", false},  // Load State
    {"setting.services_columns.svc_col_1", true},   // Active State
    {"setting.services_columns.svc_col_2", true},   // Sub State
    {"setting.services_columns.svc_col_3", true},   // State
    {"setting.services_columns.svc_col_4", true},   // Description
    {"setting.services_columns.svc_col_5", false},  // PID
    {"setting.services_columns.svc_col_6", false},  // Startup Mode
};

// 读取 settings.json 中某个选项的 default 值
bool jsonOptionDefault(const QJsonObject &root, const QString &optionKey, bool *out)
{
    const QStringList parts = optionKey.split('.');
    if (parts.size() != 3) {
        return false;
    }
    const QJsonArray groups = root["groups"].toArray();
    for (const auto &groupValue : groups) {
        const QJsonObject group = groupValue.toObject();
        for (const auto &subValue : group["groups"].toArray()) {
            const QJsonObject sub = subValue.toObject();
            if (sub["key"].toString() != parts[1]) {
                continue;
            }
            for (const auto &optValue : sub["options"].toArray()) {
                const QJsonObject opt = optValue.toObject();
                if (opt["key"].toString() != parts[2]) {
                    continue;
                }
                *out = opt["default"].toBool();
                return true;
            }
        }
    }
    return false;
}

}  // namespace

class UT_ColumnDisplayConfig : public ::testing::Test
{
public:
    UT_ColumnDisplayConfig() : m_toolbar(nullptr), m_perfPage(nullptr) {}

public:
    virtual void SetUp()
    {
        static QWidget wid;
        static MainWindow wm;
        static Toolbar toolbar;
        wm.m_toolbar = &toolbar;
        gApp->setMainWindow(&wm);

        m_toolbar = new Toolbar(&wid);
        m_perfPage = new PerformanceMonitorPage(&wid);
    }

    virtual void TearDown()
    {
        if (m_perfPage) {
            delete m_perfPage;
            m_perfPage = nullptr;
        }
        if (m_toolbar) {
            delete m_toolbar;
            m_toolbar = nullptr;
        }
    }

protected:
    Toolbar *m_toolbar;
    PerformanceMonitorPage *m_perfPage;
};

// ───────────────────────── Toolbar ─────────────────────────

TEST_F(UT_ColumnDisplayConfig, Toolbar_PerformanceTabButton_Exists)
{
    EXPECT_NE(m_toolbar, nullptr);
    auto *perfBtn = access_private_field::Toolbarm_perfMonitorBtn(*m_toolbar);
    EXPECT_NE(perfBtn, nullptr);
    EXPECT_EQ(perfBtn->objectName(), QString("PerfMonitorBtn"));
    EXPECT_TRUE(perfBtn->isCheckable());
}

// 性能 tab 必须位于「进程」与「服务」之间，且与其它 tab 同属一个互斥按钮组
TEST_F(UT_ColumnDisplayConfig, Toolbar_PerformanceTabButton_ButtonGroupOrder)
{
    auto *procBtn = access_private_field::Toolbarm_procBtn(*m_toolbar);
    auto *svcBtn = access_private_field::Toolbarm_svcBtn(*m_toolbar);
    auto *perfBtn = access_private_field::Toolbarm_perfMonitorBtn(*m_toolbar);
    auto *group = access_private_field::Toolbarm_switchFuncTabBtnGrp(*m_toolbar);
    ASSERT_NE(group, nullptr);
    ASSERT_NE(procBtn, nullptr);
    ASSERT_NE(svcBtn, nullptr);
    ASSERT_NE(perfBtn, nullptr);

    EXPECT_EQ(perfBtn->parentWidget(), group);
    // 按钮组内顺序：进程 → 性能 → 服务 → 用户
    const QList<QAbstractButton *> buttons = group->buttonList();
    const int procIdx = buttons.indexOf(procBtn);
    const int perfIdx = buttons.indexOf(perfBtn);
    const int svcIdx = buttons.indexOf(svcBtn);
    ASSERT_GE(procIdx, 0);
    ASSERT_GE(perfIdx, 0);
    ASSERT_GE(svcIdx, 0);
    EXPECT_LT(procIdx, perfIdx) << "性能 tab 应在进程 tab 右侧";
    EXPECT_LT(perfIdx, svcIdx) << "性能 tab 应在服务 tab 左侧";
}

TEST_F(UT_ColumnDisplayConfig, Toolbar_PerformanceTabButton_SignalEmitted)
{
    auto *perfBtn = access_private_field::Toolbarm_perfMonitorBtn(*m_toolbar);
    ASSERT_NE(perfBtn, nullptr);
    QSignalSpy spy(m_toolbar, &Toolbar::perfMonitorTabButtonClicked);
    perfBtn->setChecked(true);
    EXPECT_GE(spy.count(), 1);
}

// ─────────────────── PerformanceMonitorPage ───────────────────

// 详情页不得在构造期创建：CPUDetailWidget 按核创建图表并每秒刷新，
// 从不打开本页的用户不应承担该开销（启动期性能回归的锁）
TEST_F(UT_ColumnDisplayConfig, PerformanceMonitorPage_DetailPageCreatedLazilyOnShow)
{
    // 独立顶层窗口：子控件的 show() 在父级隐藏时不会派发 ShowEvent
    auto *page = new PerformanceMonitorPage(nullptr);
    ASSERT_NE(page, nullptr);
    // 让延迟初始化定时器跑完（监控视图创建不应连带创建详情页）
    QTest::qWait(30);
    EXPECT_FALSE(page->isDetailPageReady());
    EXPECT_TRUE(page->findChildren<CPUDetailWidget *>().isEmpty());

    page->show();
    QTest::qWait(30);
    EXPECT_TRUE(page->isDetailPageReady());
    EXPECT_FALSE(page->findChildren<CPUDetailWidget *>().isEmpty())
            << "首次显示性能页应创建默认的 CPU 详情页";

    // 离开本页释放详情页（恢复「用完即释放」的内存策略）
    QTest::qWait(80);   // 等详情页切换动画结束，避免删除动画中的 widget
    page->hide();
    QTest::qWait(30);
    EXPECT_FALSE(page->isDetailPageReady());
    EXPECT_TRUE(page->findChildren<CPUDetailWidget *>().isEmpty());
    delete page;
}

// 显示模式切换必须真正作用到左侧视图栈，且非法索引被忽略
TEST_F(UT_ColumnDisplayConfig, PerformanceMonitorPage_SwitchDisplayMode_AppliesIndex)
{
    ASSERT_NE(m_perfPage, nullptr);
    QTest::qWait(30);   // 等延迟初始化创建 compact/expand 两个视图
    auto *views = access_private_field::PerformanceMonitorPagem_views(*m_perfPage);
    ASSERT_NE(views, nullptr);
    ASSERT_EQ(views->count(), 2);

    m_perfPage->switchDisplayMode(kDisplayModeExpand);
    EXPECT_EQ(views->currentIndex(), kDisplayModeExpand);
    m_perfPage->switchDisplayMode(kDisplayModeCompact);
    EXPECT_EQ(views->currentIndex(), kDisplayModeCompact);

    // 越界索引不应改变当前页
    m_perfPage->switchDisplayMode(7);
    EXPECT_EQ(views->currentIndex(), kDisplayModeCompact);
    m_perfPage->switchDisplayMode(-1);
    EXPECT_EQ(views->currentIndex(), kDisplayModeCompact);
}

// DBus/托盘详情跳转早于监控视图创建时必须排队补发，而不是丢失后落到 CPU 页
TEST_F(UT_ColumnDisplayConfig, PerformanceMonitorPage_DetailJumpQueuedBeforeViewsReady)
{
    auto *page = new PerformanceMonitorPage(nullptr);
    // 视图尚未创建（5ms 定时器未触发）时请求内存详情
    page->onDetailJumpRequested("MSG_MEM");
    EXPECT_FALSE(page->isDetailPageReady()) << "请求应先排队，不得在视图就绪前处理";
    // 定时器创建视图后补发排队请求
    QTest::qWait(80);
    auto *memWidget = page->findChild<QWidget *>("MemDetailViewWidget");
    EXPECT_NE(memWidget, nullptr) << "早到的详情跳转应在视图就绪后补发";
    EXPECT_TRUE(page->isDetailPageReady());
    delete page;
}

// ─────────────── 列可见性双向联动（真实断言） ───────────────

// 复选框（DSettings）→ 表头：修改 option 值后表头列必须同步隐藏/显示
TEST_F(UT_ColumnDisplayConfig, ProcessTableView_SettingsToHeader_SyncsColumnVisibility)
{
    QWidget wid;
    auto *view = new ProcessTableView(&wid);
    ASSERT_NE(view, nullptr);

    auto *option = systemMonitorSettings::columnOption("setting.processes_columns.proc_col_7");
    ASSERT_NE(option, nullptr);
    const bool original = option->value().toBool();

    option->setValue(true);
    EXPECT_FALSE(view->isColumnHidden(ProcessTableModel::kProcessDiskReadColumn))
            << "勾选列显示后表头应显示该列";
    option->setValue(false);
    EXPECT_TRUE(view->isColumnHidden(ProcessTableModel::kProcessDiskReadColumn))
            << "取消勾选后表头应隐藏该列";

    option->setValue(original);
    delete view;
}

// 表头右键菜单 → 复选框：columnVisibilityChanged 必须写回对应的 option
TEST_F(UT_ColumnDisplayConfig, ProcessTableView_HeaderActionToSettings_SyncsOptionValue)
{
    QWidget wid;
    auto *view = new ProcessTableView(&wid);
    ASSERT_NE(view, nullptr);

    auto *option = systemMonitorSettings::columnOption("setting.processes_columns.proc_col_0");
    ASSERT_NE(option, nullptr);
    const bool original = option->value().toBool();

    Q_EMIT view->columnVisibilityChanged(ProcessTableModel::kProcessCPUColumn, !original);
    EXPECT_EQ(option->value().toBool(), !original)
            << "表头右键切换列可见性后应写回列表显示配置";
    // 反向同步（option → header）也应保持一致
    EXPECT_EQ(view->isColumnHidden(ProcessTableModel::kProcessCPUColumn), original);

    option->setValue(original);
    delete view;
}

TEST_F(UT_ColumnDisplayConfig, SystemServiceTableView_BothDirections_SyncsColumnVisibility)
{
    QWidget wid;
    auto *view = new SystemServiceTableView(&wid);
    ASSERT_NE(view, nullptr);

    auto *option = systemMonitorSettings::columnOption("setting.services_columns.svc_col_6");
    ASSERT_NE(option, nullptr);
    const bool original = option->value().toBool();

    // 设置 → 表头
    option->setValue(true);
    EXPECT_FALSE(view->isColumnHidden(SystemServiceTableModel::kSystemServiceStartupModeColumn));

    // 表头 → 设置
    Q_EMIT view->columnVisibilityChanged(SystemServiceTableModel::kSystemServiceStartupModeColumn, false);
    EXPECT_FALSE(option->value().toBool());
    EXPECT_TRUE(view->isColumnHidden(SystemServiceTableModel::kSystemServiceStartupModeColumn));

    option->setValue(original);
    delete view;
}

// 用户模式表格必须使用 users_columns（user_col_*）配置组，不能写进程表的配置
TEST_F(UT_ColumnDisplayConfig, ProcessTableView_UserMode_UsesUserColumnOptions)
{
    QWidget wid;
    auto *procOption = systemMonitorSettings::columnOption("setting.processes_columns.proc_col_1");
    ASSERT_NE(procOption, nullptr);
    const bool procOriginal = procOption->value().toBool();

    auto *view = new ProcessTableView(&wid, QString("ut_user_mode"));
    ASSERT_NE(view, nullptr);

    auto *userOption = systemMonitorSettings::columnOption("setting.users_columns.user_col_1");
    ASSERT_NE(userOption, nullptr);
    const bool userOriginal = userOption->value().toBool();

    Q_EMIT view->columnVisibilityChanged(ProcessTableModel::kProcessUserColumn, !userOriginal);
    EXPECT_EQ(userOption->value().toBool(), !userOriginal)
            << "用户模式应写入 user_col_* 配置";
    EXPECT_EQ(procOption->value().toBool(), procOriginal)
            << "用户模式不得污染进程表的 proc_col_* 配置";

    userOption->setValue(userOriginal);
    delete view;
}

// 升级迁移：历史版本只把列可见性存在表头快照里，DSettings 中无记录；
// 首次启动必须以快照为准回填，不得用 json 默认值覆盖用户自定义
TEST_F(UT_ColumnDisplayConfig, ColumnDisplay_MigrateFromHeaderSnapshot_KeepsUserChoice)
{
    QWidget wid;
    const QString markerKey = QStringLiteral("process_columns_migrated");
    auto *option = systemMonitorSettings::columnOption("setting.processes_columns.proc_col_7");
    ASSERT_NE(option, nullptr);

    const bool savedMarker = systemMonitorSettings::columnDisplayMigrated(markerKey);
    const bool savedOption = option->value().toBool();

    // Arrange：模拟老用户——表头快照里「磁盘读取」列是显示的
    {
        ProcessTableView oldUser(&wid);
        oldUser.setColumnHidden(ProcessTableModel::kProcessDiskReadColumn, false);
    }   // 析构时 saveSettings() 把快照写回
    // 模拟升级后状态：迁移标记不存在、DSettings 停在 json 默认值（隐藏）
    systemMonitorSettings::setColumnDisplayMigrated(markerKey, false);
    option->setValue(false);

    // Act：升级后首次启动
    ProcessTableView upgraded(&wid);

    // Assert：以表头快照为准回填，用户自定义不被覆盖
    EXPECT_FALSE(upgraded.isColumnHidden(ProcessTableModel::kProcessDiskReadColumn))
            << "升级不得覆盖用户在表头菜单里调过的列可见性";
    EXPECT_TRUE(option->value().toBool()) << "迁移后 DSettings 应与表头快照一致";
    EXPECT_TRUE(systemMonitorSettings::columnDisplayMigrated(markerKey)) << "迁移标记应写入，避免重复迁移";

    // Restore
    systemMonitorSettings::setColumnDisplayMigrated(markerKey, savedMarker);
    option->setValue(savedOption);
}

// ───────────── settings.json 默认值与代码默认值一致 ─────────────

TEST_F(UT_ColumnDisplayConfig, SettingsJson_ColumnDefaults_MatchTableDefaults)
{
    QFile file(":/resources/settings.json");
    ASSERT_TRUE(file.open(QIODevice::ReadOnly | QIODevice::Text)) << "Cannot open settings.json";
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    ASSERT_TRUE(doc.isObject());
    const QJsonObject root = doc.object();

    auto check = [&root](const ColumnDefault *defaults, int count) {
        for (int i = 0; i < count; ++i) {
            bool value = !defaults[i].visible;
            ASSERT_TRUE(jsonOptionDefault(root, defaults[i].key, &value))
                    << "settings.json 缺少列选项: " << defaults[i].key;
            EXPECT_EQ(value, defaults[i].visible)
                    << "settings.json 默认值与表格默认可见性不一致: " << defaults[i].key;
        }
    };
    check(kProcessColumnDefaults, int(std::size(kProcessColumnDefaults)));
    check(kServiceColumnDefaults, int(std::size(kServiceColumnDefaults)));
}

TEST_F(UT_ColumnDisplayConfig, SettingsJson_ContainsListDisplayGroup)
{
    QFile file(":/resources/settings.json");
    ASSERT_TRUE(file.open(QIODevice::ReadOnly | QIODevice::Text)) << "Cannot open settings.json";
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    ASSERT_TRUE(doc.isObject());
    const QJsonObject root = doc.object();
    ASSERT_TRUE(root.contains("groups"));
    const QJsonArray groups = root["groups"].toArray();
    ASSERT_GE(groups.size(), 1);

    const QJsonObject firstGroup = groups[0].toObject();
    ASSERT_TRUE(firstGroup.contains("groups"));
    const QJsonArray subGroups = firstGroup["groups"].toArray();

    bool foundProcesses = false;
    bool foundServices = false;
    bool foundUsers = false;
    for (const auto &sg : subGroups) {
        const QJsonObject sgObj = sg.toObject();
        const QString key = sgObj["key"].toString();
        if (!sgObj.contains("options")) {
            continue;
        }
        const QJsonArray options = sgObj["options"].toArray();
        if (key == "processes_columns") {
            foundProcesses = true;
            EXPECT_EQ(options.size(), 12);
        } else if (key == "services_columns") {
            foundServices = true;
            EXPECT_EQ(options.size(), 7);
        } else if (key == "users_columns") {
            foundUsers = true;
            EXPECT_EQ(options.size(), 12);
        }
    }
    EXPECT_TRUE(foundProcesses);
    EXPECT_TRUE(foundServices);
    EXPECT_TRUE(foundUsers);
}

// ───────────────────── 设置卡片构建 ─────────────────────

// 列表显示卡片布局：三个列子分组共用一张设置卡片，由首个列选项
// （proc_col_0）的 handle 统一构建——3 个分组标题 QLabel 居左、
// 31 个复选框按每行 4 个排布（12/7/12 项）
TEST_F(UT_ColumnDisplayConfig, ColumnDisplayHandle_CardLayout_GridAndTitles)
{
    auto *option = systemMonitorSettings::columnOption("setting.processes_columns.proc_col_0");
    ASSERT_NE(option, nullptr);

    auto handle = SystemProtectionSetting::createColumnDisplayCheckHandle(option);
    QWidget *card = handle.second ? handle.second : handle.first;
    ASSERT_NE(card, nullptr);

    // 31 个复选框全部由承载 widget 构建（objectName 保持联动约定）
    EXPECT_EQ(card->findChildren<QCheckBox *>().size(), 31);
    ASSERT_NE(card->findChild<QCheckBox *>(
            "ColumnDisplayCheck_setting.processes_columns.proc_col_0"), nullptr);
    ASSERT_NE(card->findChild<QCheckBox *>(
            "ColumnDisplayCheck_setting.services_columns.svc_col_0"), nullptr);
    ASSERT_NE(card->findChild<QCheckBox *>(
            "ColumnDisplayCheck_setting.users_columns.user_col_0"), nullptr);

    // 三个分组标题：QLabel、非空、居左对齐
    const QList<QLabel *> titles = card->findChildren<QLabel *>();
    ASSERT_EQ(titles.size(), 3);
    for (QLabel *t : titles) {
        EXPECT_FALSE(t->text().isEmpty());
        EXPECT_TRUE(t->alignment() & Qt::AlignLeft);
    }

    // 网格：12/7/12 项按每行 4 个排布
    const QList<QGridLayout *> grids = card->findChildren<QGridLayout *>();
    ASSERT_EQ(grids.size(), 3);
    EXPECT_EQ(grids[0]->rowCount(), 3);
    EXPECT_EQ(grids[0]->columnCount(), 4);
    EXPECT_EQ(grids[1]->rowCount(), 2);
    EXPECT_EQ(grids[1]->columnCount(), 4);
    EXPECT_EQ(grids[2]->rowCount(), 3);
    EXPECT_EQ(grids[2]->columnCount(), 4);

    delete card;
}

// 非承载选项不应再构建卡片（json 已标 hide，DTK 不会渲染）
TEST_F(UT_ColumnDisplayConfig, ColumnDisplayHandle_NonCarrierOption_ReturnsEmpty)
{
    auto *option = systemMonitorSettings::columnOption("setting.processes_columns.proc_col_1");
    ASSERT_NE(option, nullptr);
    auto handle = SystemProtectionSetting::createColumnDisplayCheckHandle(option);
    EXPECT_EQ(handle.first, nullptr);
    EXPECT_EQ(handle.second, nullptr);
    if (handle.second) {
        delete handle.second;
    }
}

// 悬挂连接回归（确定性）：option → 复选框的连接必须以复选框为 receiver 上下文。
// 修复前连接挂在 option 上（无 receiver 上下文），关闭设置对话框后旧连接
// 不断开，任意源触发 valueChanged 即解引用已销毁的复选框（PMS STORY-42989
// 的 SIGSEGV 路径）。这里不依赖 UAF 是否崩溃：直接以复选框为 receiver 精确
// 断开连接，并验证断开后复选框不再响应 option 变化。
TEST_F(UT_ColumnDisplayConfig, ColumnDisplayHandle_CheckboxIsConnectionReceiver)
{
    auto *option = systemMonitorSettings::columnOption("setting.processes_columns.proc_col_0");
    ASSERT_NE(option, nullptr);
    const bool original = option->value().toBool();

    auto handle = SystemProtectionSetting::createColumnDisplayCheckHandle(option);
    QWidget *card = handle.second ? handle.second : handle.first;
    ASSERT_NE(card, nullptr);
    auto *checkBox = card->findChild<QCheckBox *>(
            "ColumnDisplayCheck_setting.processes_columns.proc_col_0");
    ASSERT_NE(checkBox, nullptr);

    // receiver 为复选框时才能以复选框精确断开：这是「销毁即断开」的前提
    EXPECT_TRUE(QObject::disconnect(option, SIGNAL(valueChanged(QVariant)), checkBox, nullptr))
            << "option → 复选框的连接必须以复选框为 receiver，否则销毁后会残留悬挂 lambda";

    // 断开后复选框不应再跟随 option 变化
    const bool before = checkBox->isChecked();
    option->setValue(!before);
    EXPECT_EQ(checkBox->isChecked(), before);

    option->setValue(original);
    delete card;
}

// ───────────────────── i18n 上下文 ─────────────────────

// 设置对话框文案使用 QObject 上下文翻译：既有 78 种语言的翻译条目都在该上下文下。
// 若再次改成自定义上下文（曾用 "Settings.Dialog"），整块设置对话框会退回英文。
TEST_F(UT_ColumnDisplayConfig, SettingsDialog_UsesQObjectTranslationContext)
{
    const QString qmDir = QCoreApplication::applicationDirPath();
    QTranslator translator;
    if (!translator.load(QLocale(QLocale::Chinese), "deepin-system-monitor", "_", qmDir)) {
        GTEST_SKIP() << "zh_CN qm not available in build dir, skip";
    }
    QCoreApplication::installTranslator(&translator);

    // 既有文案：必须仍有译文（保证未破坏历史翻译）
    EXPECT_EQ(QObject::tr("System Protection"), QStringLiteral("系统防护"));
    EXPECT_EQ(QObject::tr("Notifications"), QStringLiteral("消息通知"));
    // 新增文案：列表显示分组与小节标题
    EXPECT_EQ(QObject::tr("List Display"), QStringLiteral("列表显示"));
    EXPECT_EQ(QObject::tr("Process columns"), QStringLiteral("程序进程显示列"));

    QCoreApplication::removeTranslator(&translator);
}
