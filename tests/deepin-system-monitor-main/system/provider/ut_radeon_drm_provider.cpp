// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/provider/radeon_drm_provider.h"
#include "system/provider/device_stat.h"

#include <gtest/gtest.h>
#include <QDir>
#include <QFile>
#include <QTextStream>

using namespace core::system;

class UT_RadeonDrmProvider : public ::testing::Test
{
protected:
    QString m_pciPath;
    QString m_renderPath;

    void SetUp() override
    {
        m_pciPath = RadeonDrmProvider::sysfsRoot() + "/bus/pci/devices/0000:04:00.0";
        m_renderPath = m_pciPath + "/drm/renderD999";
        QDir().mkpath(m_renderPath);
        writeFile(m_pciPath + "/class", "0x030000");
    }

    void TearDown() override
    {
        QDir(m_pciPath).removeRecursively();
    }

    void writeFile(const QString &path, const QString &content)
    {
        QFile f(path);
        f.open(QIODevice::WriteOnly | QIODevice::Text);
        QTextStream(&f) << content;
        f.close();
    }
};

// This provider only handles display devices with a render node
TEST_F(UT_RadeonDrmProvider, Discover_FindsDeviceWithRenderNode)
{
    RadeonDrmProvider provider;
    EXPECT_TRUE(provider.discoverDevices().contains("0000:04:00.0"));
    EXPECT_TRUE(provider.isAvailable());
    EXPECT_TRUE(provider.match("0000:04:00.0"));
    EXPECT_FALSE(provider.match("0000:99:00.0"));
}

// Devices without a render node are skipped
TEST_F(UT_RadeonDrmProvider, Discover_SkipsDeviceWithoutRenderNode)
{
    QDir(m_renderPath).removeRecursively();
    RadeonDrmProvider provider;
    EXPECT_FALSE(provider.discoverDevices().contains("0000:04:00.0"));
    EXPECT_FALSE(provider.isAvailable());
}

// Without /dev/dri/renderD999 the ioctl fails and VRAM size stays NaN (no crash)
TEST_F(UT_RadeonDrmProvider, Collect_NoRenderNodeDevice_MemTotalNaN)
{
    RadeonDrmProvider provider;
    provider.discoverDevices();
    DeviceStat stat = provider.collect("0000:04:00.0");
    EXPECT_TRUE(stat.valid);
    EXPECT_TRUE(DeviceStat::isNaN(stat.memTotal));
    EXPECT_FALSE(provider.capabilities("0000:04:00.0").testFlag(CapMemTotal));
}
