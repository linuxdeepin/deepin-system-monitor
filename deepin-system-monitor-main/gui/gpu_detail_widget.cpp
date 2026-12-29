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
#include <QSignalBlocker>
#include <QSizePolicy>

using namespace DDLog;

GPUDetailWidget::GPUDetailWidget(QWidget *parent)
    : BaseDetailViewWidget(parent), m_model(new GPUInfoModel(this))
{
    qCDebug(app) << "GPUDetailWidget constructor";
    setObjectName("GPUDetailWidget");

    // Device selector for multi-GPU; hidden when only one device exists
    m_deviceCombo = new DComboBox(this);
    m_deviceCombo->setObjectName("GPUDeviceCombo");
    m_deviceCombo->setAccessibleName("GPUDeviceCombo");
    m_deviceCombo->setVisible(false);

    m_graphicsTable = new GPUStatViewWidget(m_model, this);
    m_summary = new GPUSummaryTable(m_model, this);
    m_summary->setObjectName("GPUSummary");
    m_summary->setAccessibleName("GPUSummary");
    m_summary->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);

    m_centralLayout->addWidget(m_deviceCombo);
    m_centralLayout->addWidget(m_graphicsTable);
    m_centralLayout->addWidget(m_summary);

    setTitle(DApplication::translate("Process.Graph.View", "GPU"));
    setDetail(DApplication::translate("ChartViewWidget", "GPU"));

    detailFontChanged(DApplication::font());

    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &GPUDetailWidget::detailFontChanged);
    connect(m_model, &GPUInfoModel::modelUpdated, this, &GPUDetailWidget::onModelUpdated);
    connect(m_deviceCombo, QOverload<int>::of(&DComboBox::currentIndexChanged),
            this, &GPUDetailWidget::onDeviceIndexChanged);
}

void GPUDetailWidget::onModelUpdated()
{
    const int count = m_model->deviceCount();
    QStringList names;
    for (int i = 0; i < count; ++i) {
        const core::system::DeviceStat stat = m_model->deviceAt(i);
        names << (stat.productName.isEmpty() ? QStringLiteral("GPU %1").arg(i + 1) : stat.productName);
    }
    // Leave the combo untouched when the device list is unchanged so the user selection is kept
    if (names == m_comboNames)
        return;

    m_comboNames = names;
    const QSignalBlocker blocker(m_deviceCombo);
    m_deviceCombo->clear();
    m_deviceCombo->addItems(names);
    m_deviceCombo->setCurrentIndex(qBound(0, m_summary->deviceIndex(), qMax(0, count - 1)));
    m_deviceCombo->setVisible(count > 1);
}

void GPUDetailWidget::onDeviceIndexChanged(int index)
{
    m_graphicsTable->setDeviceIndex(index);
    m_summary->setDeviceIndex(index);
}

void GPUDetailWidget::detailFontChanged(const QFont &font)
{
    BaseDetailViewWidget::detailFontChanged(font);
    m_summary->fontChanged(font);
}
