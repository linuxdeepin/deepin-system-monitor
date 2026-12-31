// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu_stat_view_widget.h"
#include "chart_view_widget.h"
#include "model/gpu_info_model.h"
#include "common/common.h"
#include "ddlog.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QApplication>
#include <DPalette>
#include <QSizePolicy>

using namespace DDLog;
using namespace core::system;
using namespace common::format;

GPUStatViewWidget::GPUStatViewWidget(GPUInfoModel *model, QWidget *parent)
    : QWidget(parent), m_model(model)
{
    m_chart1 = new ChartViewWidget(ChartViewWidget::MEM_CHART, this);
    m_chart2 = new ChartViewWidget(ChartViewWidget::MEM_CHART, this);

    m_chart1->setData1Color(QColor("#1094D8"));
    m_chart2->setData1Color(QColor("#F7B300"));

    // Both curves are percentages: keep the axis fixed at 0-100 instead of auto scaling
    m_chart1->setFixedMaxData(100);
    m_chart2->setFixedMaxData(100);

    m_chart1->setMinimumHeight(200);
    m_chart2->setMinimumHeight(200);
    m_chart1->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_chart2->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_chart1->setCrosshairEnabled(true);
    m_chart1->setZoomEnabled(true);
    m_chart2->setCrosshairEnabled(true);
    m_chart2->setZoomEnabled(true);
    m_chart1->setLinkedCharts({m_chart2});
    m_chart2->setLinkedCharts({m_chart1});
    m_chart1->setData1Label(QApplication::translate("GpuSummaryTableModel", "GPU utilization"));
    m_chart2->setData1Label(QApplication::translate("GpuSummaryTableModel", "Dedicated memory usage"));

    m_chart1Title = new QLabel(this);
    m_chart2Title = new QLabel(this);
    m_chart1Title->setText(QApplication::translate("GpuSummaryTableModel", "GPU utilization"));
    m_chart2Title->setText(QApplication::translate("GpuSummaryTableModel", "Dedicated memory usage"));

    QVBoxLayout *leftLayout = new QVBoxLayout();
    leftLayout->setContentsMargins(0, 0, 5, 0);
    leftLayout->setSpacing(5);
    leftLayout->addWidget(m_chart1Title);
    leftLayout->addWidget(m_chart1);

    QVBoxLayout *rightLayout = new QVBoxLayout();
    rightLayout->setContentsMargins(5, 0, 0, 0);
    rightLayout->setSpacing(5);
    rightLayout->addWidget(m_chart2Title);
    rightLayout->addWidget(m_chart2);

    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    layout->addLayout(leftLayout);
    layout->addLayout(rightLayout);

    connect(m_model, &GPUInfoModel::modelUpdated, this, &GPUStatViewWidget::updateStat);
}

GPUStatViewWidget::~GPUStatViewWidget()
{
}

void GPUStatViewWidget::setThresholdVisible(bool visible)
{
    m_chart1->setThresholdVisible(visible);
    m_chart2->setThresholdVisible(visible);
}

void GPUStatViewWidget::setThresholdValue(int value)
{
    m_chart1->setThresholdValue(value);
    m_chart2->setThresholdValue(value);
}

void GPUStatViewWidget::setMaxDataCount(int count)
{
    m_maxDataCount = count;
    m_chart1->setMaxDataCount(count);
    m_chart2->setMaxDataCount(count);
}

void GPUStatViewWidget::setDeviceIndex(int index)
{
    if (index == m_deviceIndex)
        return;
    m_deviceIndex = index;
    // Drop the previous device history after switching, so two devices' data do not mix
    m_utilizationData.clear();
    m_memUsageData.clear();
    m_chart1->clearData();
    m_chart2->clearData();
    updateStat();
}

void GPUStatViewWidget::updateStat()
{
    if (m_deviceIndex >= 0 && m_deviceIndex < m_model->deviceCount()) {
        DeviceStat stat = m_model->deviceAt(m_deviceIndex);
        if (stat.valid) {
            qreal util = DeviceStat::isNaN(stat.utilization) ? 0.0 : stat.utilization;
            qreal memUsage = DeviceStat::isNaN(stat.memUsage) ? 0.0 : stat.memUsage;

            m_utilizationData.prepend(util);
            m_memUsageData.prepend(memUsage);

            while (m_utilizationData.size() > m_maxDataCount + 1)
                m_utilizationData.removeLast();
            while (m_memUsageData.size() > m_maxDataCount + 1)
                m_memUsageData.removeLast();

            m_chart1->addData1(QVariant(static_cast<int>(util)));
            m_chart2->addData1(QVariant(static_cast<int>(memUsage)));

            if (!DeviceStat::isNaN(stat.memUsed) && !DeviceStat::isNaN(stat.memTotal) && stat.memTotal > 0) {
                double pct = static_cast<double>(stat.memUsed) / static_cast<double>(stat.memTotal) * 100.0;
                m_chart2Title->setText(
                    QApplication::translate("GpuSummaryTableModel", "Dedicated memory usage") +
                    QString(" (%1 / %2, %3%)")
                        .arg(formatUnit_memory_disk(stat.memUsed, B, 1))
                        .arg(formatUnit_memory_disk(stat.memTotal, B, 1))
                        .arg(QString::number(pct, 'f', 1)));
            }
        } else {
            m_chart1->setDataInvalid(0);
            m_chart2->setDataInvalid(0);
        }
    } else {
        // Device list changed (unplug / index out of range): mark the curves invalid
        m_chart1->setDataInvalid(0);
        m_chart2->setDataInvalid(0);
    }
    update();
}

void GPUStatViewWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QWidget::paintEvent(event);
}
