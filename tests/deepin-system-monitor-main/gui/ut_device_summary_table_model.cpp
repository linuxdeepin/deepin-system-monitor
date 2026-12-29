// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gui/device_summary_table_model.h"
#include "gui/device_metric_fields.h"

#include <gtest/gtest.h>

using namespace core::system;

namespace {

DeviceStat makeStat(int temperature, bool valid = true)
{
    DeviceStat stat;
    stat.valid = valid;
    stat.temperature = temperature;
    stat.caps |= CapTemperature;
    return stat;
}

QList<DeviceMetricField> makeFields()
{
    return {
        { QStringLiteral("a"), QStringLiteral("LabelA"),
          [](const DeviceStat &s) {
              return DeviceStat::isNaN(s.temperature) ? QStringLiteral("--")
                                                      : QString::number(s.temperature);
          } },
        { QStringLiteral("b"), QStringLiteral("LabelB"),
          [](const DeviceStat &) { return QStringLiteral("42"); } },
        { QStringLiteral("c"), QStringLiteral("LabelC"),
          [](const DeviceStat &) { return QStringLiteral("7"); } },
    };
}

} // namespace

class UT_DeviceSummaryTableModel : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_model = new DeviceSummaryTableModel(makeFields(),
            [](int index) { return makeStat(index == 0 ? 10 : 20); }, nullptr);
    }
    void TearDown() override { delete m_model; }

    DeviceSummaryTableModel *m_model = nullptr;
};

// 字段数 3：两列布局 -> 2 行
TEST_F(UT_DeviceSummaryTableModel, RowCount_CeilsTwoColumns)
{
    EXPECT_EQ(m_model->rowCount(), 2);
    EXPECT_EQ(m_model->columnCount(), 2);
}

TEST_F(UT_DeviceSummaryTableModel, DisplayRole_ShowsFieldLabels)
{
    EXPECT_EQ(m_model->data(m_model->index(0, 0), Qt::DisplayRole).toString(), QStringLiteral("LabelA"));
    EXPECT_EQ(m_model->data(m_model->index(0, 1), Qt::DisplayRole).toString(), QStringLiteral("LabelB"));
    EXPECT_EQ(m_model->data(m_model->index(1, 0), Qt::DisplayRole).toString(), QStringLiteral("LabelC"));
}

// 最后一个空位（3 个字段的第 4 格）不显示任何内容
TEST_F(UT_DeviceSummaryTableModel, TrailingCell_IsEmpty)
{
    EXPECT_FALSE(m_model->data(m_model->index(1, 1), Qt::DisplayRole).isValid());
    EXPECT_FALSE(m_model->data(m_model->index(1, 1), Qt::UserRole).isValid());
}

TEST_F(UT_DeviceSummaryTableModel, UserRole_UsesFieldFormatter)
{
    EXPECT_EQ(m_model->data(m_model->index(0, 0), Qt::UserRole).toString(), QStringLiteral("10"));
    EXPECT_EQ(m_model->data(m_model->index(0, 1), Qt::UserRole).toString(), QStringLiteral("42"));
}

// 设备无效（无驱动/数据未就绪）时统一显示 "--"
TEST_F(UT_DeviceSummaryTableModel, UserRole_InvalidStat_ShowsDash)
{
    DeviceSummaryTableModel model(makeFields(), [](int) { return makeStat(0, false); }, nullptr);
    EXPECT_EQ(model.data(model.index(0, 0), Qt::UserRole).toString(), QStringLiteral("--"));
    EXPECT_EQ(model.data(model.index(0, 1), Qt::UserRole).toString(), QStringLiteral("--"));
}

// 多卡切换：换设备下标后取到另一张卡的数据
TEST_F(UT_DeviceSummaryTableModel, SetDeviceIndex_SwitchesData)
{
    EXPECT_EQ(m_model->deviceIndex(), 0);
    EXPECT_EQ(m_model->data(m_model->index(0, 0), Qt::UserRole).toString(), QStringLiteral("10"));

    m_model->setDeviceIndex(1);
    EXPECT_EQ(m_model->deviceIndex(), 1);
    EXPECT_EQ(m_model->data(m_model->index(0, 0), Qt::UserRole).toString(), QStringLiteral("20"));
}

// 非法下标回退到 0
TEST_F(UT_DeviceSummaryTableModel, SetDeviceIndex_NegativeFallsBackToZero)
{
    m_model->setDeviceIndex(1);
    m_model->setDeviceIndex(-5);
    EXPECT_EQ(m_model->deviceIndex(), 0);
}

// GPU/NPU 字段表：温度必须在第 1 行第 2 列（索引 1）
TEST(UT_DeviceMetricFields, TemperatureIsFirstRowSecondColumn)
{
    const auto gpuFields = buildGpuMetricFields();
    ASSERT_GT(gpuFields.size(), 1);
    EXPECT_EQ(gpuFields.at(1).key, QStringLiteral("temperature"));

    const auto npuFields = buildNpuMetricFields();
    ASSERT_GT(npuFields.size(), 1);
    EXPECT_EQ(npuFields.at(1).key, QStringLiteral("temperature"));
}

// 字段表里的格式化函数在指标缺失时返回 "--"
TEST(UT_DeviceMetricFields, MissingMetric_ReturnsDash)
{
    const auto gpuFields = buildGpuMetricFields();
    DeviceStat stat;
    stat.valid = true; // 无任何指标
    for (const DeviceMetricField &field : gpuFields)
        EXPECT_EQ(field.format(stat), QStringLiteral("--")) << field.key.toStdString();
}
