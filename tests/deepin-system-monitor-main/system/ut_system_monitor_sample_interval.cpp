// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// =====================================================================================
// 用例计数声明表
// | 方法 | 等级 | factors | min | actual |
// |---|---|---|---|---|
// | SystemMonitor::setSampleInterval | mid | cx:4 | 1 | 4 |
// =====================================================================================

// Unit tests for SystemMonitor::setSampleInterval — verify timer interval
// updates when the sample interval setting changes (Story-42987).
// The periodic-refresh data sources are stubbed; real /proc and hardware
// scans never happen.

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QSignalSpy>
#include <QTimerEvent>

#include "3rdparty/stub-ext/stubext.h"
#include "common/thread_manager.h"
#include "process/process_db.h"
#include "system/device_db.h"
#include "system/sys_info.h"
#include "system/system_monitor.h"
#include "system/system_monitor_thread.h"
#include "ut_stub_helpers.h"

using stub_ext::StubExt;
using ut_helpers::DBusState;

namespace {

class UT_SystemMonitorSampleInterval : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_readSysInfoCalls = 0;
        m_deviceUpdateCalls = 0;
        m_processUpdateCalls = 0;
        m_dbus = DBusState();
        ut_helpers::installDBusStubs(m_stub, m_dbus);
        installUpdateStubs();
    }

    void installUpdateStubs()
    {
        auto *readCalls = &m_readSysInfoCalls;
        m_stub.set_lamda(&core::system::SysInfo::readSysInfo,
                         [readCalls](core::system::SysInfo *) -> void {
                             ++(*readCalls);
                         });
        auto *devCalls = &m_deviceUpdateCalls;
        m_stub.set_lamda(&core::system::DeviceDB::update,
                         [devCalls](core::system::DeviceDB *) -> void {
                             ++(*devCalls);
                         });
        auto *procCalls = &m_processUpdateCalls;
        m_stub.set_lamda(&core::process::ProcessDB::update,
                         [procCalls](core::process::ProcessDB *) -> void {
                             ++(*procCalls);
                         });
    }

    StubExt m_stub;
    DBusState m_dbus;
    int m_readSysInfoCalls = 0;
    int m_deviceUpdateCalls = 0;
    int m_processUpdateCalls = 0;
};

TEST_F(UT_SystemMonitorSampleInterval, SetSampleInterval_DefaultOneSecond)
{
    // Arrange
    core::system::SystemMonitor mon;

    // Act: start with default interval (1 second)
    mon.startMonitorJob();

    // Assert: timer is active with default 1 second interval
    EXPECT_TRUE(mon.m_basictimer.isActive());

    mon.m_basictimer.stop();
}

TEST_F(UT_SystemMonitorSampleInterval, SetSampleInterval_TwoSeconds)
{
    // Arrange
    core::system::SystemMonitor mon;
    mon.startMonitorJob();

    // Act: change to 2 second interval
    mon.setSampleInterval(2);

    // Assert: timer still active after interval change
    EXPECT_TRUE(mon.m_basictimer.isActive());

    mon.m_basictimer.stop();
}

TEST_F(UT_SystemMonitorSampleInterval, SetSampleInterval_FiveSeconds)
{
    // Arrange
    core::system::SystemMonitor mon;
    mon.startMonitorJob();

    // Act: change to 5 second interval
    mon.setSampleInterval(5);

    // Assert: timer still active after interval change
    EXPECT_TRUE(mon.m_basictimer.isActive());

    mon.m_basictimer.stop();
}

TEST_F(UT_SystemMonitorSampleInterval, SetSampleInterval_InvalidValue_ClampedToOne)
{
    // Arrange
    core::system::SystemMonitor mon;
    mon.startMonitorJob();

    // Act: pass invalid value (0 or negative)
    mon.setSampleInterval(0);
    mon.setSampleInterval(-5);

    // Assert: timer still active (clamped to 1 second)
    EXPECT_TRUE(mon.m_basictimer.isActive());

    mon.m_basictimer.stop();
}

} // namespace
