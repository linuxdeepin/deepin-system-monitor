// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NPU_SUMMARY_TABLE_H
#define NPU_SUMMARY_TABLE_H

#include <DTableView>
#include <QHeaderView>
#include <DApplication>
#include <DStyle>
#include <QScroller>

#include "base/base_detail_item_delegate.h"
#include "model/npu_info_model.h"

#include <common/common.h>

DWIDGET_USE_NAMESPACE

class DeviceSummaryTableModel;

class NPUSummaryTable : public DTableView
{
    Q_OBJECT
public:
    explicit NPUSummaryTable(NPUInfoModel *model, QWidget *parent = nullptr);

    // Multi-GPU: switch the shown device
    void setDeviceIndex(int index);
    int deviceIndex() const;

public slots:
    void fontChanged(const QFont &font);
    void onModelUpdate();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void updateFixedHeight();

    QFont m_font;
    DeviceSummaryTableModel *m_model = nullptr;
};

#endif // NPU_SUMMARY_TABLE_H
