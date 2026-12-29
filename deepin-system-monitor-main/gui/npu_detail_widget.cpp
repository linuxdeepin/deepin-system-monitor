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
    m_summary->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);

    m_centralLayout->addWidget(m_graphicsTable);
    m_centralLayout->addWidget(m_summary);

    setTitle(DApplication::translate("Process.Graph.View", "NPU"));
    setDetail(DApplication::translate("ChartViewWidget", "NPU"));

    detailFontChanged(DApplication::font());

    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &NPUDetailWidget::detailFontChanged);
}

void NPUDetailWidget::detailFontChanged(const QFont &font)
{
    BaseDetailViewWidget::detailFontChanged(font);
    m_summary->fontChanged(font);
}
