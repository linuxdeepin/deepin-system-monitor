// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NPU_SUMMARY_TABLE_H
#define NPU_SUMMARY_TABLE_H

#include <DTableView>
#include <QAbstractTableModel>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QHeaderView>
#include <DApplication>
#include <DStyle>
#include <QScroller>

#include "base/base_detail_item_delegate.h"
#include "model/npu_info_model.h"
#include "system/provider/device_stat.h"

#include <common/common.h>

DWIDGET_USE_NAMESPACE

class NPUSummaryTableModel;
class NPUSummaryTable : public DTableView
{
    Q_OBJECT
public:
    explicit NPUSummaryTable(NPUInfoModel *model, QWidget *parent = nullptr);

public slots:
    void fontChanged(const QFont &font);
    void onModelUpdate();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QFont m_font;
    NPUSummaryTableModel *m_model;
};

class NPUSummaryTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    explicit NPUSummaryTableModel(NPUInfoModel *model, QObject *parent = nullptr);
    ~NPUSummaryTableModel() override = default;

    int rowCount(const QModelIndex &) const override { return 5; }
    int columnCount(const QModelIndex &) const override { return 2; }
    QVariant data(const QModelIndex &index, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &) const override { return Qt::NoItemFlags; }

private slots:
    void onModelUpdated();

private:
    NPUInfoModel *m_model;
};

#endif // NPU_SUMMARY_TABLE_H
