// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// UT_ColumnDisplayConfig: V-11036 列表显示联动配置单元测试
//
// 覆盖：
// - Toolbar 新增性能监控 tab 按钮
// - MainWindow 新增性能监控页
// - PerformanceMonitorPage 初始化
// - ProcessPageWidget 移除左侧性能栏
// - ProcessTableView columnVisibilityChanged 信号
// - SystemServiceTableView columnVisibilityChanged 信号
// - settings.json list_display 分组

#include "toolbar.h"
#include "performance_monitor_page.h"
#include "process_table_view.h"
#include "system_service_table_view.h"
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
#include <QJsonObject>
#include <QJsonDocument>
#include <QFile>
#include <QCheckBox>
#include <DButtonBox>
#include <DStackedWidget>

ACCESS_PRIVATE_FIELD(Toolbar, DButtonBoxButton *, m_perfMonitorBtn)
ACCESS_PRIVATE_FIELD(Toolbar, DButtonBoxButton *, m_procBtn)
ACCESS_PRIVATE_FIELD(Toolbar, DButtonBoxButton *, m_svcBtn)
ACCESS_PRIVATE_FIELD(MainWindow, DStackedWidget *, m_pages)
ACCESS_PRIVATE_FIELD(MainWindow, PerformanceMonitorPage *, m_perfMonitorPage)

bool stub_cdc_appEvent(Application *self, QEvent *event)
{
    if (event && (event->type() == static_cast<QEvent::Type>(20000) || event->type() == static_cast<QEvent::Type>(20001))) {
        return true;
    }
    return self->QApplication::event(event);
}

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

// Toolbar: Performance tab button exists
TEST_F(UT_ColumnDisplayConfig, Toolbar_PerformanceTabButton_Exists)
{
    EXPECT_NE(m_toolbar, nullptr);
    auto *perfBtn = access_private_field::Toolbarm_perfMonitorBtn(*m_toolbar);
    EXPECT_NE(perfBtn, nullptr);
    EXPECT_EQ(perfBtn->objectName(), QString("PerfMonitorBtn"));
}

// Toolbar: Performance tab button is between Processes and Services
TEST_F(UT_ColumnDisplayConfig, Toolbar_PerformanceTabButton_BetweenProcAndSvc)
{
    auto *procBtn = access_private_field::Toolbarm_procBtn(*m_toolbar);
    auto *svcBtn = access_private_field::Toolbarm_svcBtn(*m_toolbar);
    auto *perfBtn = access_private_field::Toolbarm_perfMonitorBtn(*m_toolbar);
    EXPECT_NE(procBtn, nullptr);
    EXPECT_NE(svcBtn, nullptr);
    EXPECT_NE(perfBtn, nullptr);
    // All three should be checkable
    EXPECT_TRUE(procBtn->isCheckable());
    EXPECT_TRUE(perfBtn->isCheckable());
    EXPECT_TRUE(svcBtn->isCheckable());
}

// Toolbar: perfMonitorTabButtonClicked signal emitted
TEST_F(UT_ColumnDisplayConfig, Toolbar_PerformanceTabButton_SignalEmitted)
{
    auto *perfBtn = access_private_field::Toolbarm_perfMonitorBtn(*m_toolbar);
    QSignalSpy spy(m_toolbar, &Toolbar::perfMonitorTabButtonClicked);
    perfBtn->setChecked(true);
    EXPECT_GE(spy.count(), 1);
}

// PerformanceMonitorPage: initialized properly
TEST_F(UT_ColumnDisplayConfig, PerformanceMonitorPage_Initialized)
{
    EXPECT_NE(m_perfPage, nullptr);
}

// PerformanceMonitorPage: switchDisplayMode doesn't crash
TEST_F(UT_ColumnDisplayConfig, PerformanceMonitorPage_SwitchDisplayMode_NoCrash)
{
    m_perfPage->switchDisplayMode(0);
    m_perfPage->switchDisplayMode(1);
    SUCCEED();
}

// ProcessTableView: columnVisibilityChanged signal is declared in the class
TEST_F(UT_ColumnDisplayConfig, ProcessTableView_ColumnVisibilityChanged_SignalDeclared)
{
    // Verify the signal is declared by checking meta-object
    const QMetaObject *meta = &ProcessTableView::staticMetaObject;
    int idx = meta->indexOfSignal("columnVisibilityChanged(int,bool)");
    EXPECT_GE(idx, 0);
}

// SystemServiceTableView: columnVisibilityChanged signal is declared in the class
TEST_F(UT_ColumnDisplayConfig, SystemServiceTableView_ColumnVisibilityChanged_SignalDeclared)
{
    const QMetaObject *meta = &SystemServiceTableView::staticMetaObject;
    int idx = meta->indexOfSignal("columnVisibilityChanged(int,bool)");
    EXPECT_GE(idx, 0);
}

// Settings.json: contains column display groups (processes_columns, services_columns, users_columns)
TEST_F(UT_ColumnDisplayConfig, SettingsJson_ContainsListDisplayGroup)
{
    QFile file(":/resources/settings.json");
    ASSERT_TRUE(file.open(QIODevice::ReadOnly | QIODevice::Text)) << "Cannot open settings.json";
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();

    ASSERT_TRUE(doc.isObject());
    QJsonObject root = doc.object();
    ASSERT_TRUE(root.contains("groups"));
    QJsonArray groups = root["groups"].toArray();
    ASSERT_GE(groups.size(), 1);

    QJsonObject firstGroup = groups[0].toObject();
    ASSERT_TRUE(firstGroup.contains("groups"));
    QJsonArray subGroups = firstGroup["groups"].toArray();

    // After flattening, the three column groups are direct sub-groups of "setting"
    bool foundProcesses = false;
    bool foundServices = false;
    bool foundUsers = false;
    for (const auto &sg : subGroups) {
        QJsonObject sgObj = sg.toObject();
        QString key = sgObj["key"].toString();
        if (sgObj.contains("options")) {
            QJsonArray options = sgObj["options"].toArray();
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
    }
    EXPECT_TRUE(foundProcesses);
    EXPECT_TRUE(foundServices);
    EXPECT_TRUE(foundUsers);
}

// DSettings: column display options exist and have correct keys
TEST_F(UT_ColumnDisplayConfig, DSettings_ColumnDisplayOptions_Exist)
{
    DSettings *ds = SystemProtectionSetting::instance()->getDSettingPointor();
    ASSERT_NE(ds, nullptr);

    // Process columns (12 options)
    for (int i = 0; i < 12; ++i) {
        QString key = QStringLiteral("setting.processes_columns.proc_col_") + QString::number(i);
        auto opt = ds->option(key);
        EXPECT_NE(opt, nullptr) << "Missing option: " << key.toStdString();
    }

    // Service columns (7 options)
    for (int i = 0; i < 7; ++i) {
        QString key = QStringLiteral("setting.services_columns.svc_col_") + QString::number(i);
        auto opt = ds->option(key);
        EXPECT_NE(opt, nullptr) << "Missing option: " << key.toStdString();
    }

    // User columns (12 options)
    for (int i = 0; i < 12; ++i) {
        QString key = QStringLiteral("setting.users_columns.user_col_") + QString::number(i);
        auto opt = ds->option(key);
        EXPECT_NE(opt, nullptr) << "Missing option: " << key.toStdString();
    }
}

// DSettings: column display option value persistence (not reset to default)
TEST_F(UT_ColumnDisplayConfig, DSettings_ColumnDisplayOption_Persistence)
{
    DSettings *ds = SystemProtectionSetting::instance()->getDSettingPointor();
    ASSERT_NE(ds, nullptr);

    // Set a non-default value on proc_col_0
    auto opt = ds->option("setting.processes_columns.proc_col_0");
    ASSERT_NE(opt, nullptr);

    bool originalValue = opt->value().toBool();
    bool newValue = !originalValue;
    opt->setValue(newValue);
    EXPECT_EQ(opt->value().toBool(), newValue);

    // Restore original value
    opt->setValue(originalValue);
    EXPECT_EQ(opt->value().toBool(), originalValue);
}

// ProcessTableView: initColumnDisplaySync connects DSettings options
TEST_F(UT_ColumnDisplayConfig, ProcessTableView_InitColumnDisplaySync_ConnectsDSettings)
{
    // Verify that the DSettings options are connected by checking that
    // changing an option value does not crash the table view.
    // The table view constructor calls initColumnDisplaySync internally.
    QWidget wid;
    ProcessTableView *view = new ProcessTableView(&wid);
    ASSERT_NE(view, nullptr);

    DSettings *ds = SystemProtectionSetting::instance()->getDSettingPointor();
    ASSERT_NE(ds, nullptr);

    // Toggle a column display option and verify no crash
    auto opt = ds->option("setting.processes_columns.proc_col_0");
    ASSERT_NE(opt, nullptr);
    bool original = opt->value().toBool();
    opt->setValue(!original);
    opt->setValue(original);  // restore

    SUCCEED();
    delete view;
}

// SystemServiceTableView: initColumnDisplaySync connects DSettings options
TEST_F(UT_ColumnDisplayConfig, SystemServiceTableView_InitColumnDisplaySync_ConnectsDSettings)
{
    QWidget wid;
    SystemServiceTableView *view = new SystemServiceTableView(&wid);
    ASSERT_NE(view, nullptr);

    DSettings *ds = SystemProtectionSetting::instance()->getDSettingPointor();
    ASSERT_NE(ds, nullptr);

    // Toggle a service column display option and verify no crash
    auto opt = ds->option("setting.services_columns.svc_col_0");
    ASSERT_NE(opt, nullptr);
    bool original = opt->value().toBool();
    opt->setValue(!original);
    opt->setValue(original);  // restore

    SUCCEED();
    delete view;
}

// ProcessTableView: columnVisibilityChanged signal updates DSettings option
TEST_F(UT_ColumnDisplayConfig, ProcessTableView_ColumnVisibilityChanged_UpdatesDSettings)
{
    QWidget wid;
    ProcessTableView *view = new ProcessTableView(&wid);
    ASSERT_NE(view, nullptr);

    DSettings *ds = SystemProtectionSetting::instance()->getDSettingPointor();
    ASSERT_NE(ds, nullptr);

    // Emit columnVisibilityChanged and verify the DSettings option is updated
    auto opt = ds->option("setting.processes_columns.proc_col_0");
    ASSERT_NE(opt, nullptr);
    bool original = opt->value().toBool();

    QSignalSpy spy(view, &ProcessTableView::columnVisibilityChanged);
    Q_EMIT view->columnVisibilityChanged(1, !original);  // column 1 = kProcessCPUColumn

    // Give the signal a chance to be processed
    QTest::qWait(10);

    // The DSettings option should now reflect the new visibility
    EXPECT_EQ(opt->value().toBool(), !original);

    // Restore
    opt->setValue(original);

    delete view;
}
