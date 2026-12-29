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
#include <QSignalBlocker>
#include <QSizePolicy>

using namespace DDLog;

NPUDetailWidget::NPUDetailWidget(QWidget *parent)
    : BaseDetailViewWidget(parent), m_model(new NPUInfoModel(this))
{
    qCDebug(app) << "NPUDetailWidget constructor";
    setObjectName("NPUDetailWidget");

    // Device selector for multi-GPU; hidden when only one device exists
    m_deviceCombo = new DComboBox(this);
    m_deviceCombo->setObjectName("NPUDeviceCombo");
    m_deviceCombo->setAccessibleName("NPUDeviceCombo");
    m_deviceCombo->setVisible(false);

    m_graphicsTable = new NPUStatViewWidget(m_model, this);
    m_summary = new NPUSummaryTable(m_model, this);
    m_summary->setObjectName("NPUSummary");
    m_summary->setAccessibleName("NPUSummary");
    m_summary->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);

    m_centralLayout->addWidget(m_deviceCombo);
    m_centralLayout->addWidget(m_graphicsTable);
    m_centralLayout->addWidget(m_summary);

    setTitle(DApplication::translate("Process.Graph.View", "NPU"));
    setDetail(DApplication::translate("ChartViewWidget", "NPU"));

    detailFontChanged(DApplication::font());

    connect(dynamic_cast<QGuiApplication *>(DApplication::instance()), &DApplication::fontChanged,
            this, &NPUDetailWidget::detailFontChanged);
    connect(m_model, &NPUInfoModel::modelUpdated, this, &NPUDetailWidget::onModelUpdated);
    connect(m_deviceCombo, QOverload<int>::of(&DComboBox::currentIndexChanged),
            this, &NPUDetailWidget::onDeviceIndexChanged);
}

void NPUDetailWidget::onModelUpdated()
{
    const int count = m_model->deviceCount();
    QStringList names;
    for (int i = 0; i < count; ++i) {
        const core::system::DeviceStat stat = m_model->deviceAt(i);
        names << (stat.productName.isEmpty() ? QStringLiteral("NPU %1").arg(i + 1) : stat.productName);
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

void NPUDetailWidget::onDeviceIndexChanged(int index)
{
    m_graphicsTable->setDeviceIndex(index);
    m_summary->setDeviceIndex(index);
}

void NPUDetailWidget::detailFontChanged(const QFont &font)
{
    BaseDetailViewWidget::detailFontChanged(font);
    m_summary->fontChanged(font);
}
