// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GPU_DETAIL_WIDGET_H
#define GPU_DETAIL_WIDGET_H

#include "base/base_detail_view_widget.h"

class GPUInfoModel;
class GPUStatViewWidget;
class GPUSummaryTable;

class GPUDetailWidget : public BaseDetailViewWidget
{
    Q_OBJECT

public:
    explicit GPUDetailWidget(QWidget *parent = nullptr);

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
    GPUInfoModel *m_model;
    GPUStatViewWidget *m_graphicsTable;
    GPUSummaryTable *m_summary;
};

#endif // GPU_DETAIL_WIDGET_H
