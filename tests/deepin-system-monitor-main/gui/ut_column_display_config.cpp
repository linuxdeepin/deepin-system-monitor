// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// UT_ColumnDisplayConfig: unit tests for the V-11036 list display settings integration
//
// Coverage:
// - Toolbar: new performance monitor tab button (existence, button group order, signal)
// - PerformanceMonitorPage: detail page created on first show, released on leave,
//   display mode switching validation
// - ProcessTableView / SystemServiceTableView: two-way DSettings <-> header column
//   visibility sync
// - User mode uses the users_columns settings group (user_col_*)
// - Upgrade migration: backfill from the header snapshot when DSettings has no record,
//   without overwriting user customization
// - settings.json column defaults match the table code defaults
// - Column checkbox dangling-connection regression (deterministic assertion, no UAF
//   crash required)
// - Settings dialog translation context (QObject) must not be changed again

#include "toolbar.h"
#include "performance_monitor_page.h"
#include "comprehensive_detail_view.h"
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

// Reference table of column display defaults: the "default" in settings.json must
// match the default visibility in the table code (see the !settingsLoaded branch in
// process_table_view.cpp / system_service_table_view.cpp). Keep this table in sync
// whenever a column default changes, to prevent the two sides from drifting apart.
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

// Read the "default" value of one option from settings.json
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

// ---------------------------- Toolbar ----------------------------

TEST_F(UT_ColumnDisplayConfig, Toolbar_PerformanceTabButton_Exists)
{
    EXPECT_NE(m_toolbar, nullptr);
    auto *perfBtn = access_private_field::Toolbarm_perfMonitorBtn(*m_toolbar);
    EXPECT_NE(perfBtn, nullptr);
    EXPECT_EQ(perfBtn->objectName(), QString("PerfMonitorBtn"));
    EXPECT_TRUE(perfBtn->isCheckable());
}

// The performance tab must sit between "Process" and "Service", and share the same
// exclusive button group as the other tabs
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
    // Order within the button group: Process -> Performance -> Service -> User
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

// --------------------- PerformanceMonitorPage ---------------------

// The detail page must not be created at construction time: CPUDetailWidget builds
// per-core charts and refreshes every second, and users who never open this page
// should not pay that cost (locks a startup performance regression)
TEST_F(UT_ColumnDisplayConfig, PerformanceMonitorPage_DetailPageCreatedLazilyOnShow)
{
    // Standalone top-level window: a child widget's show() gets no ShowEvent while
    // the parent is hidden
    auto *page = new PerformanceMonitorPage(nullptr);
    ASSERT_NE(page, nullptr);
    // Let the deferred-init timer run (creating the monitor views must not create
    // the detail page)
    QTest::qWait(30);
    EXPECT_FALSE(page->isDetailPageReady());
    EXPECT_TRUE(page->findChildren<ComprehensiveDetailView *>().isEmpty());

    page->show();
    QTest::qWait(30);
    EXPECT_TRUE(page->isDetailPageReady());
    EXPECT_FALSE(page->findChildren<ComprehensiveDetailView *>().isEmpty())
            << "首次显示性能页应创建默认的综合监控详情页";

    // Leave the page and release the detail page (restore the release-when-done
    // memory policy)
    QTest::qWait(80);   // wait for the detail page switch animation to finish, so we
                        // don't delete a widget mid-animation
    page->hide();
    QTest::qWait(30);
    EXPECT_FALSE(page->isDetailPageReady());
    EXPECT_TRUE(page->findChildren<ComprehensiveDetailView *>().isEmpty());
    delete page;
}

// Display mode switching must actually apply to the left view stack, and invalid
// indexes must be ignored
TEST_F(UT_ColumnDisplayConfig, PerformanceMonitorPage_SwitchDisplayMode_AppliesIndex)
{
    ASSERT_NE(m_perfPage, nullptr);
    QTest::qWait(30);   // wait for deferred init to create the compact/expand views
    auto *views = access_private_field::PerformanceMonitorPagem_views(*m_perfPage);
    ASSERT_NE(views, nullptr);
    ASSERT_EQ(views->count(), 2);

    m_perfPage->switchDisplayMode(kDisplayModeExpand);
    EXPECT_EQ(views->currentIndex(), kDisplayModeExpand);
    m_perfPage->switchDisplayMode(kDisplayModeCompact);
    EXPECT_EQ(views->currentIndex(), kDisplayModeCompact);

    // Out-of-range indexes must not change the current page
    m_perfPage->switchDisplayMode(7);
    EXPECT_EQ(views->currentIndex(), kDisplayModeCompact);
    m_perfPage->switchDisplayMode(-1);
    EXPECT_EQ(views->currentIndex(), kDisplayModeCompact);
}

// A DBus/tray detail jump arriving before the monitor views are created must be
// queued and replayed later, not lost and left on the CPU page
TEST_F(UT_ColumnDisplayConfig, PerformanceMonitorPage_DetailJumpQueuedBeforeViewsReady)
{
    auto *page = new PerformanceMonitorPage(nullptr);
    // Request the memory detail while the views are not created yet (the 5ms timer
    // has not fired)
    page->onDetailJumpRequested("MSG_MEM");
    EXPECT_FALSE(page->isDetailPageReady()) << "请求应先排队，不得在视图就绪前处理";
    // After the timer creates the views, the queued request is replayed
    QTest::qWait(80);
    auto *memWidget = page->findChild<QWidget *>("MemDetailViewWidget");
    EXPECT_NE(memWidget, nullptr) << "早到的详情跳转应在视图就绪后补发";
    EXPECT_TRUE(page->isDetailPageReady());
    delete page;
}

// ------------- Two-way column visibility sync (real assertions) -------------

// Checkbox (DSettings) -> header: after an option value changes, the header column
// must hide/show accordingly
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

// Header context menu -> checkbox: columnVisibilityChanged must write back to the
// corresponding option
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
    // The reverse sync (option -> header) should also stay consistent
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

    // Settings -> header
    option->setValue(true);
    EXPECT_FALSE(view->isColumnHidden(SystemServiceTableModel::kSystemServiceStartupModeColumn));

    // Header -> settings
    Q_EMIT view->columnVisibilityChanged(SystemServiceTableModel::kSystemServiceStartupModeColumn, false);
    EXPECT_FALSE(option->value().toBool());
    EXPECT_TRUE(view->isColumnHidden(SystemServiceTableModel::kSystemServiceStartupModeColumn));

    option->setValue(original);
    delete view;
}

// User mode tables must use the users_columns (user_col_*) settings group, never
// the process table's settings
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

// Upgrade migration: older versions only stored column visibility in the header
// snapshot, with no record in DSettings; the first launch after upgrade must
// backfill from the snapshot, not overwrite user customization with json defaults
TEST_F(UT_ColumnDisplayConfig, ColumnDisplay_MigrateFromHeaderSnapshot_KeepsUserChoice)
{
    QWidget wid;
    const QString markerKey = QStringLiteral("process_columns_migrated");
    auto *option = systemMonitorSettings::columnOption("setting.processes_columns.proc_col_7");
    ASSERT_NE(option, nullptr);

    const bool savedMarker = systemMonitorSettings::columnDisplayMigrated(markerKey);
    const bool savedOption = option->value().toBool();

    // Arrange: simulate a legacy user -- the Disk Read column is visible in the
    // header snapshot
    {
        ProcessTableView oldUser(&wid);
        oldUser.setColumnHidden(ProcessTableModel::kProcessDiskReadColumn, false);
    }   // saveSettings() writes the snapshot back on destruction
    // Simulate the post-upgrade state: migration marker absent, DSettings still at
    // the json default (hidden)
    systemMonitorSettings::setColumnDisplayMigrated(markerKey, false);
    option->setValue(false);

    // Act: first launch after upgrade
    ProcessTableView upgraded(&wid);

    // Assert: backfilled from the header snapshot, user customization preserved
    EXPECT_FALSE(upgraded.isColumnHidden(ProcessTableModel::kProcessDiskReadColumn))
            << "升级不得覆盖用户在表头菜单里调过的列可见性";
    EXPECT_TRUE(option->value().toBool()) << "迁移后 DSettings 应与表头快照一致";
    EXPECT_TRUE(systemMonitorSettings::columnDisplayMigrated(markerKey)) << "迁移标记应写入，避免重复迁移";

    // Restore
    systemMonitorSettings::setColumnDisplayMigrated(markerKey, savedMarker);
    option->setValue(savedOption);
}

// ---------- settings.json defaults match code defaults ----------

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

// ------------------- Settings card building -------------------

// List display card layout: the three column sub-groups share one settings card,
// built by the handle of the first column option (proc_col_0) -- 3 left-aligned
// group title QLabels and 31 checkboxes laid out 4 per row (12/7/12 items)
TEST_F(UT_ColumnDisplayConfig, ColumnDisplayHandle_CardLayout_GridAndTitles)
{
    auto *option = systemMonitorSettings::columnOption("setting.processes_columns.proc_col_0");
    ASSERT_NE(option, nullptr);

    auto handle = SystemProtectionSetting::createColumnDisplayCheckHandle(option);
    QWidget *card = handle.second ? handle.second : handle.first;
    ASSERT_NE(card, nullptr);

    // All 31 checkboxes are built by the carrier widget (objectName keeps the sync
    // convention)
    EXPECT_EQ(card->findChildren<QCheckBox *>().size(), 31);
    ASSERT_NE(card->findChild<QCheckBox *>(
            "ColumnDisplayCheck_setting.processes_columns.proc_col_0"), nullptr);
    ASSERT_NE(card->findChild<QCheckBox *>(
            "ColumnDisplayCheck_setting.services_columns.svc_col_0"), nullptr);
    ASSERT_NE(card->findChild<QCheckBox *>(
            "ColumnDisplayCheck_setting.users_columns.user_col_0"), nullptr);

    // Three group titles: QLabel, non-empty, left-aligned
    const QList<QLabel *> titles = card->findChildren<QLabel *>();
    ASSERT_EQ(titles.size(), 3);
    for (QLabel *t : titles) {
        EXPECT_FALSE(t->text().isEmpty());
        EXPECT_TRUE(t->alignment() & Qt::AlignLeft);
    }

    // Grids: 12/7/12 items laid out 4 per row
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

// Non-carrier options must not build a card (json marks them hidden, DTK won't
// render them)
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

// Dangling-connection regression (deterministic): the option -> checkbox
// connection must use the checkbox as its receiver context. Before the fix the
// connection lived on the option (no receiver context), so after the settings
// dialog closed the stale connection was never dropped, and any source emitting
// valueChanged dereferenced the destroyed checkbox (the SIGSEGV path of PMS
// STORY-42989). This does not rely on whether the UAF crashes: disconnect precisely
// with the checkbox as receiver, then verify the checkbox no longer reacts to
// option changes.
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

    // Only when the checkbox is the receiver can the connection be disconnected
    // precisely via the checkbox: this is what makes destroy-equals-disconnect work
    EXPECT_TRUE(QObject::disconnect(option, SIGNAL(valueChanged(QVariant)), checkBox, nullptr))
            << "option → 复选框的连接必须以复选框为 receiver，否则销毁后会残留悬挂 lambda";

    // After disconnecting, the checkbox must no longer follow option changes
    const bool before = checkBox->isChecked();
    option->setValue(!before);
    EXPECT_EQ(checkBox->isChecked(), before);

    option->setValue(original);
    delete card;
}

// ------------------------ i18n context ------------------------

// Settings dialog texts are translated in the QObject context: the existing
// translation entries for 78 languages all live there. Switching back to a custom
// context (previously "Settings.Dialog") would drop the whole settings dialog back
// to English.
TEST_F(UT_ColumnDisplayConfig, SettingsDialog_UsesQObjectTranslationContext)
{
    const QString qmDir = QCoreApplication::applicationDirPath();
    QTranslator translator;
    if (!translator.load(QLocale(QLocale::Chinese), "deepin-system-monitor", "_", qmDir)) {
        GTEST_SKIP() << "zh_CN qm not available in build dir, skip";
    }
    QCoreApplication::installTranslator(&translator);

    // Existing texts: must still be translated (ensures historical translations are
    // intact)
    EXPECT_EQ(QObject::tr("System Protection"), QStringLiteral("系统防护"));
    EXPECT_EQ(QObject::tr("Notifications"), QStringLiteral("消息通知"));
    // New texts: list display group and section titles
    EXPECT_EQ(QObject::tr("List Display"), QStringLiteral("列表显示"));
    EXPECT_EQ(QObject::tr("Process columns"), QStringLiteral("程序进程显示列"));

    QCoreApplication::removeTranslator(&translator);
}
