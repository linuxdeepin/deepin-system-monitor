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
    m_summary->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);

    m_centralLayout->addWidget(m_graphicsTable);
    m_centralLayout->addWidget(m_summary);

    setTitle(DApplication::translate("Process.Graph.View", "GPU"));
    setDetail(DApplication::translate("ChartViewWidget", "GPU"));

    detailFontChanged(DApplication::font());

    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &GPUDetailWidget::detailFontChanged);
}

void GPUDetailWidget::detailFontChanged(const QFont &font)
{
    BaseDetailViewWidget::detailFontChanged(font);
    m_summary->fontChanged(font);
}
