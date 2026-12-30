// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NPU_DETAIL_WIDGET_H
#define NPU_DETAIL_WIDGET_H

#include "base/base_detail_view_widget.h"

class NPUInfoModel;
class NPUStatViewWidget;
class NPUSummaryTable;

class NPUDetailWidget : public BaseDetailViewWidget
{
    Q_OBJECT

public:
    explicit NPUDetailWidget(QWidget *parent = nullptr);

    // Select which device the page shows (multi-GPU); -1 keeps the current
    void selectDevice(int index);
    // Device currently shown (for menu check marks)
    int currentDeviceIndex() const;

public slots:
    // Refresh the title with the selected device model
    void onModelUpdated();

private slots:
    void detailFontChanged(const QFont &font);

private:
    NPUInfoModel *m_model;
    NPUStatViewWidget *m_graphicsTable;
    NPUSummaryTable *m_summary;
};

#endif // NPU_DETAIL_WIDGET_H
