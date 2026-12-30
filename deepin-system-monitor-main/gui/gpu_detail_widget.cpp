// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu_detail_widget.h"
#include "gpu_stat_view_widget.h"
#include "gpu_summary_table.h"
#include "model/gpu_info_model.h"
#include "ddlog.h"

#include <DApplication>
#include <QApplication>
#include <QSizePolicy>

using namespace DDLog;

GPUDetailWidget::GPUDetailWidget(QWidget *parent)
    : BaseDetailViewWidget(parent), m_model(new GPUInfoModel(this))
{
    qCDebug(app) << "GPUDetailWidget constructor";
    setObjectName("GPUDetailWidget");

    m_graphicsTable = new GPUStatViewWidget(m_model, this);
    m_summary = new GPUSummaryTable(m_model, this);
    m_summary->setObjectName("GPUSummary");
    m_summary->setAccessibleName("GPUSummary");

    m_centralLayout->addWidget(m_graphicsTable);
    m_centralLayout->addWidget(m_summary);

    // Title is the device category; the detail text next to it shows the
    // concrete model (same layout as the CPU page), refreshed by onModelUpdated
    setTitle(DApplication::translate("Process.Graph.View", "GPU"));
    setDetail(DApplication::translate("ChartViewWidget", "GPU"));

    detailFontChanged(DApplication::font());

    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &GPUDetailWidget::detailFontChanged);
    connect(m_model, &GPUInfoModel::modelUpdated, this, &GPUDetailWidget::onModelUpdated);

}

void GPUDetailWidget::onModelUpdated()
{
    // Detail text (right of the title) shows the selected device's model,
    // the same way the CPU page shows the CPU model name
    const int index = m_summary->deviceIndex();
    if (index >= 0 && index < m_model->deviceCount()) {
        const auto &stat = m_model->deviceAt(index);
        setDetail(stat.productName.isEmpty()
                  ? QStringLiteral("GPU %1").arg(index)
                  : stat.productName);
    }
}

int GPUDetailWidget::currentDeviceIndex() const
{
    return m_summary ? m_summary->deviceIndex() : 0;
}

void GPUDetailWidget::selectDevice(int index)
{
    if (index < 0)
        return;
    if (m_summary->deviceIndex() == index)
        return;
    m_graphicsTable->setDeviceIndex(index);
    m_summary->setDeviceIndex(index);
    onModelUpdated();
}

void GPUDetailWidget::detailFontChanged(const QFont &font)
{
    BaseDetailViewWidget::detailFontChanged(font);
    m_summary->fontChanged(font);
}
