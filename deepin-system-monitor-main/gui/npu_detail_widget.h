// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NPU_DETAIL_WIDGET_H
#define NPU_DETAIL_WIDGET_H

#include "base/base_detail_view_widget.h"

#include <DComboBox>

class NPUInfoModel;
class NPUStatViewWidget;
class NPUSummaryTable;

class NPUDetailWidget : public BaseDetailViewWidget
{
    Q_OBJECT

public:
    explicit NPUDetailWidget(QWidget *parent = nullptr);

public slots:
    // Sync the multi-GPU combo when the device list changes
    void onModelUpdated();

private slots:
    void detailFontChanged(const QFont &font);
    void onDeviceIndexChanged(int index);

private:
    NPUInfoModel *m_model;
    NPUStatViewWidget *m_graphicsTable;
    NPUSummaryTable *m_summary;
    DComboBox *m_deviceCombo = nullptr;
    QStringList m_comboNames;
};

#endif // NPU_DETAIL_WIDGET_H
