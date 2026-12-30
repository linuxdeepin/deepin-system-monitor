// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "npu_detail_widget.h"
#include "npu_stat_view_widget.h"
#include "npu_summary_table.h"
#include "model/npu_info_model.h"
#include "ddlog.h"

#include <DApplication>
#include <QApplication>
#include <QSizePolicy>

using namespace DDLog;

NPUDetailWidget::NPUDetailWidget(QWidget *parent)
    : BaseDetailViewWidget(parent), m_model(new NPUInfoModel(this))
{
    qCDebug(app) << "NPUDetailWidget constructor";
    setObjectName("NPUDetailWidget");

    m_graphicsTable = new NPUStatViewWidget(m_model, this);
    m_summary = new NPUSummaryTable(m_model, this);
    m_summary->setObjectName("NPUSummary");
    m_summary->setAccessibleName("NPUSummary");

    m_centralLayout->addWidget(m_graphicsTable);
    m_centralLayout->addWidget(m_summary);

    // Title is the device category; the detail text next to it shows the
    // concrete model (same layout as the CPU page), refreshed by onModelUpdated
    setTitle(DApplication::translate("Process.Graph.View", "NPU"));
    setDetail(DApplication::translate("ChartViewWidget", "NPU"));

    detailFontChanged(DApplication::font());

    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &NPUDetailWidget::detailFontChanged);
    connect(m_model, &NPUInfoModel::modelUpdated, this, &NPUDetailWidget::onModelUpdated);

}

void NPUDetailWidget::onModelUpdated()
{
    // Detail text (right of the title) shows the selected device's model,
    // the same way the CPU page shows the CPU model name
    const int index = m_summary->deviceIndex();
    if (index >= 0 && index < m_model->deviceCount()) {
        const auto &stat = m_model->deviceAt(index);
        setDetail(stat.productName.isEmpty()
                  ? QStringLiteral("NPU %1").arg(index)
                  : stat.productName);
    }
}

int NPUDetailWidget::currentDeviceIndex() const
{
    return m_summary ? m_summary->deviceIndex() : 0;
}

void NPUDetailWidget::selectDevice(int index)
{
    if (index < 0)
        return;
    if (m_summary->deviceIndex() == index)
        return;
    m_graphicsTable->setDeviceIndex(index);
    m_summary->setDeviceIndex(index);
    onModelUpdated();
}

void NPUDetailWidget::detailFontChanged(const QFont &font)
{
    BaseDetailViewWidget::detailFontChanged(font);
    m_summary->fontChanged(font);
}
