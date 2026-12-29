// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GPU_DETAIL_WIDGET_H
#define GPU_DETAIL_WIDGET_H

#include "base/base_detail_view_widget.h"

#include <DComboBox>

class GPUInfoModel;
class GPUStatViewWidget;
class GPUSummaryTable;

class GPUDetailWidget : public BaseDetailViewWidget
{
    Q_OBJECT

public:
    explicit GPUDetailWidget(QWidget *parent = nullptr);

public slots:
    // Sync the multi-GPU combo when the device list changes
    void onModelUpdated();

private slots:
    void detailFontChanged(const QFont &font);
    void onDeviceIndexChanged(int index);

private:
    GPUInfoModel *m_model;
    GPUStatViewWidget *m_graphicsTable;
    GPUSummaryTable *m_summary;
    DComboBox *m_deviceCombo = nullptr;
    QStringList m_comboNames;
};

#endif // GPU_DETAIL_WIDGET_H
