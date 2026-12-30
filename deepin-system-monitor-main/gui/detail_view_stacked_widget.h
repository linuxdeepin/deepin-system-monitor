// Copyright (C) 2019-2026 ~ 2020 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DETAIL_VIEW_STACKED_WIDGET_H
#define DETAIL_VIEW_STACKED_WIDGET_H

#include "animation_stackedwidget.h"
#include <DMenu>

#include <QAction>
#include <QHash>
#include <QList>

/**
 * @brief Detail view stacked widget (main content stacked area)
 */
class ComprehensiveDetailView;
class MemDetailViewWidget;
class NetifDetailViewWidget;
class BlockDevDetailViewWidget;
class GPUDetailWidget;
class NPUDetailWidget;


DWIDGET_USE_NAMESPACE
class DetailViewStackedWidget : public AnimationStackedWidget
{
public:
    explicit DetailViewStackedWidget(QWidget *parent);

    virtual ~DetailViewStackedWidget();

    void addProcessWidget(QWidget *processWidget);

    void deleteDetailPage();

public slots:
    void onShowPerformMenu(QPoint pos);
    void onDetailInfoClicked();
    void onSwitchProcessPage();
    void onSwitchPageFinished();

    void onDbusSendMsgChangeDetailInfoWidget(QString msgCode);

private:
    QString m_lastDteailWidgetName;

    QWidget *m_processWidget = nullptr;
    ComprehensiveDetailView *m_compDetailWidget = nullptr;
    QWidget *m_cpudetailWidget = nullptr;
    QWidget *m_memDetailWidget = nullptr;
    QWidget *m_netifDetailWidget = nullptr;
    QWidget *m_blockDevDetailWidget = nullptr;
    GPUDetailWidget *m_gpuDetailWidget = nullptr;
    NPUDetailWidget *m_npuDetailWidget = nullptr;

    QAction *compAct = nullptr;
    QAction *cpuAct = nullptr;
    QAction *memAct = nullptr;
    QAction *netifAct = nullptr;
    QAction *blockDevAct = nullptr;
    // (GPU / NPU actions are per-device, see m_gpuActions / m_npuActions)
    // One action per GPU / NPU device; rebuilt when the device list changes
    // key: action, value: device index within its type
    QList<QAction *> m_gpuActions;
    QList<QAction *> m_npuActions;
    QHash<QAction *, int> m_gpuActionIndex;
    QHash<QAction *, int> m_npuActionIndex;

    void rebuildDeviceMenuEntries();

    DMenu *m_menu = nullptr;
};

#endif // DETAIL_VIEW_STACKED_WIDGET_H
