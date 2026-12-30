// Copyright (C) 2019 - 2026 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "detail_view_stacked_widget.h"

#include "model/gpu_info_model.h"
#include "model/npu_info_model.h"
#include "system/provider/device_stat.h"
#include "comprehensive_detail_view.h"
#include "cpu_detail_widget.h"
#include "mem_detail_view_widget.h"
#include "netif_detail_view_widget.h"
#include "block_dev_detail_view_widget.h"
#include "gpu_detail_widget.h"
#include "npu_detail_widget.h"
#include "ddlog.h"

#include <DMenu>
#include <DApplication>
#include <QActionGroup>

using namespace DDLog;

#define DELETE_PAGE(obj) if(obj) { delete obj; obj = nullptr; }

DetailViewStackedWidget::DetailViewStackedWidget(QWidget *parent) : AnimationStackedWidget(LR, parent)
{
    qCDebug(app) << "DetailViewStackedWidget constructor";
    connect(this, &AnimationStackedWidget::signalIsFinished, this, &DetailViewStackedWidget::onSwitchPageFinished);
}

DetailViewStackedWidget::~DetailViewStackedWidget()
{
    // qCDebug(app) << "DetailViewStackedWidget destructor";
    if (m_compDetailWidget) {
        delete m_compDetailWidget;
        m_compDetailWidget = nullptr;
    }
    if (m_processWidget) {
        // qCDebug(app) << "Deleting process widget";
        delete m_processWidget;
        m_processWidget = nullptr;
    }
    if (m_cpudetailWidget) {
        // qCDebug(app) << "Deleting CPU detail widget";
        delete m_cpudetailWidget;
        m_cpudetailWidget = nullptr;
    }
    if (m_memDetailWidget) {
        // qCDebug(app) << "Deleting memory detail widget";
        delete m_memDetailWidget;
        m_memDetailWidget = nullptr;
    }
    if (m_netifDetailWidget) {
        // qCDebug(app) << "Deleting network interface detail widget";
        delete m_netifDetailWidget;
        m_netifDetailWidget = nullptr;
    }
    if (m_blockDevDetailWidget) {
        // qCDebug(app) << "Deleting block device detail widget";
        delete m_blockDevDetailWidget;
        m_blockDevDetailWidget = nullptr;
    }
    if (m_gpuDetailWidget) {
        delete m_gpuDetailWidget;
        m_gpuDetailWidget = nullptr;
    }
    if (m_npuDetailWidget) {
        delete m_npuDetailWidget;
        m_npuDetailWidget = nullptr;
    }
}

void DetailViewStackedWidget::addProcessWidget(QWidget *processWidget)
{
    qCDebug(app) << "Adding process widget";
    m_processWidget = processWidget;
    this->insertWidget(0, processWidget);
}

void DetailViewStackedWidget::onSwitchPageFinished()
{
    qCDebug(app) << "onSwitchPageFinished";
    if (this->currentWidget() == m_processWidget) {
        qCDebug(app) << "Current widget is process widget, deleting detail pages";
        deleteDetailPage();
    } else {
        qCDebug(app) << "Current widget is a detail page, updating last detail widget name";
        m_lastDteailWidgetName = this->currentWidget()->objectName();
    }
}

void DetailViewStackedWidget::onDbusSendMsgChangeDetailInfoWidget(QString msgCode)
{
    qCDebug(app) << "onDbusSendMsgChangeDetailInfoWidget with message code:" << msgCode;

    // "MSG_GPU" / "MSG_GPU:2" — the optional suffix selects the device index
    // for multi-GPU / multi-NPU jumps; missing suffix keeps the current one
    const int sep = msgCode.indexOf(QLatin1Char(':'));
    const QString baseCode = sep < 0 ? msgCode : msgCode.left(sep);
    const int deviceIndex = sep < 0 ? -1 : msgCode.mid(sep + 1).toInt();

    if (baseCode.compare(QString("MSG_COMP"), Qt::CaseInsensitive) == 0) {
        qCDebug(app) << "Switching to Comprehensive Monitor page";
        if (m_compDetailWidget == nullptr) {
            m_compDetailWidget = new ComprehensiveDetailView(this);
            m_compDetailWidget->setObjectName("ComprehensiveDetailView");
            this->insertWidget(0, m_compDetailWidget);
        }
        this->setCurrent(m_compDetailWidget);
        return;
    }

    if (baseCode.compare(QString("MSG_GPU"), Qt::CaseInsensitive) == 0) {
        qCDebug(app) << "Switching to GPU page, device" << deviceIndex;
        if (m_gpuDetailWidget == nullptr) {
            m_gpuDetailWidget = new GPUDetailWidget(this);
            m_gpuDetailWidget->setObjectName("GPUDetailWidget");
            this->insertWidget(5, m_gpuDetailWidget);
        }
        if (deviceIndex >= 0)
            m_gpuDetailWidget->selectDevice(deviceIndex);
        this->setCurrent(m_gpuDetailWidget);
        return;
    }

    if (baseCode.compare(QString("MSG_NPU"), Qt::CaseInsensitive) == 0) {
        qCDebug(app) << "Switching to NPU page, device" << deviceIndex;
        if (m_npuDetailWidget == nullptr) {
            m_npuDetailWidget = new NPUDetailWidget(this);
            m_npuDetailWidget->setObjectName("NPUDetailWidget");
            this->insertWidget(6, m_npuDetailWidget);
        }
        if (deviceIndex >= 0)
            m_npuDetailWidget->selectDevice(deviceIndex);
        this->setCurrent(m_npuDetailWidget);
        return;
    }

    // Non-GPU/NPU codes carry no suffix; continue matching with the base code
    msgCode = baseCode;

    if (msgCode.compare(QString("MSG_CPU"), Qt::CaseInsensitive) == 0) {
        qCDebug(app) << "Switching to CPU page";
        if (m_cpudetailWidget == nullptr) {
            qCDebug(app) << "CPU detail widget is null, creating new one";
            m_cpudetailWidget = new CPUDetailWidget(this);
            this->insertWidget(1, m_cpudetailWidget);
        } else {
            qCDebug(app) << "Setting current widget to CPU detail widget";
            this->setCurrent(m_cpudetailWidget);
        }
        return;
    }

    if (msgCode.compare(QString("MSG_NET"), Qt::CaseInsensitive) == 0) {
        qCDebug(app) << "Switching to Network page";
        if (m_netifDetailWidget == nullptr) {
            qCDebug(app) << "Network detail widget is null, creating new one";
            m_netifDetailWidget = new NetifDetailViewWidget(this);
            this->insertWidget(3, m_netifDetailWidget);
        } else {
            qCDebug(app) << "Setting current widget to Network detail widget";
            this->setCurrent(m_netifDetailWidget);
        }
        return;
    }

    if (msgCode.compare(QString("MSG_MEM"), Qt::CaseInsensitive) == 0) {
        qCDebug(app) << "Switching to Memory page";
        if (m_memDetailWidget == nullptr) {
            qCDebug(app) << "Memory detail widget is null, creating new one";
            m_memDetailWidget = new MemDetailViewWidget(this);
            this->insertWidget(2, m_memDetailWidget);
        } else {
            qCDebug(app) << "Setting current widget to Memory detail widget";
            this->setCurrent(m_memDetailWidget);
        }
        return;
    }

    if (msgCode.compare(QString("MSG_DISK"), Qt::CaseInsensitive) == 0) {
        qCDebug(app) << "Switching to Disk page";
        if (m_blockDevDetailWidget == nullptr) {
            qCDebug(app) << "Disk detail widget is null, creating new one";
            m_blockDevDetailWidget = new BlockDevDetailViewWidget(this);
            this->insertWidget(4, m_blockDevDetailWidget);
        } else {
            qCDebug(app) << "Setting current widget to Disk detail widget";
            this->setCurrent(m_blockDevDetailWidget);
        }
        return;
    }
}

void DetailViewStackedWidget::onDetailInfoClicked()
{
    qCDebug(app) << "onDetailInfoClicked, last detail widget name was" << m_lastDteailWidgetName;
    if (m_lastDteailWidgetName == "MemDetailViewWidget") {
        qCDebug(app) << "Switching to Memory page";
        if (m_memDetailWidget == nullptr) {
            qCDebug(app) << "Memory detail widget is null, creating new one";
            m_memDetailWidget = new MemDetailViewWidget(this);
            this->insertWidget(2, m_memDetailWidget);
        }
        this->setCurrent(m_memDetailWidget);
    } else if (m_lastDteailWidgetName == "NetifDetailViewWidget") {
        qCDebug(app) << "Switching to Network page";
        if (m_netifDetailWidget == nullptr) {
            qCDebug(app) << "Network detail widget is null, creating new one";
            m_netifDetailWidget = new NetifDetailViewWidget(this);
            this->insertWidget(3, m_netifDetailWidget);
        }
        this->setCurrent(m_netifDetailWidget);
    } else if (m_lastDteailWidgetName == "BlockDevDetailViewWidget") {
        qCDebug(app) << "Switching to Disk page";
        if (m_blockDevDetailWidget == nullptr) {
            qCDebug(app) << "Disk detail widget is null, creating new one";
            m_blockDevDetailWidget = new BlockDevDetailViewWidget(this);
            this->insertWidget(4, m_blockDevDetailWidget);
        }
        this->setCurrent(m_blockDevDetailWidget);
    } else {
        qCDebug(app) << "Switching to CPU page by default";
        if (m_cpudetailWidget == nullptr) {
            qCDebug(app) << "CPU detail widget is null, creating new one";
            m_cpudetailWidget = new CPUDetailWidget(this);
            this->insertWidget(1, m_cpudetailWidget);
        }
        this->setCurrent(m_cpudetailWidget);
    }
}

void DetailViewStackedWidget::onSwitchProcessPage()
{
    qCDebug(app) << "Switching to process page";
    this->setCurrent(m_processWidget);
}

void DetailViewStackedWidget::onShowPerformMenu(QPoint pos)
{
    qCDebug(app) << "onShowPerformMenu";
    if (m_menu == nullptr) {
        qCDebug(app) << "Menu is null, creating new one";
        m_menu = new DMenu(this);
        m_menu->setObjectName("Menu");
        m_menu->setAccessibleName("Menu");
        compAct = m_menu->addAction(DApplication::translate("Detail.Menu", "Comprehensive Monitor"));
        compAct->setObjectName("CompAct");
        compAct->setCheckable(true);
        m_menu->addSeparator();
        cpuAct = m_menu->addAction(DApplication::translate("Process.Graph.View", "CPU"));
        cpuAct->setObjectName("CpuAct");
        memAct = m_menu->addAction(DApplication::translate("Process.Graph.Title", "Memory"));
        memAct->setObjectName("MemAct");
        netifAct = m_menu->addAction(DApplication::translate("Process.Graph.View", "Network"));
        netifAct->setObjectName("NetifAct");
        blockDevAct = m_menu->addAction(DApplication::translate("Process.Graph.View", "Disks"));
        blockDevAct->setObjectName("BlockDevAct");
        cpuAct->setCheckable(true);
        memAct->setCheckable(true);
        netifAct->setCheckable(true);
        blockDevAct->setCheckable(true);
    }



    // Rebuild the GPU / NPU entries each time the menu opens: one item per
    // device, labelled "GPU: <model>" / "NPU: <model>" (hot plug / slow probe)
    rebuildDeviceMenuEntries();

    if (m_compDetailWidget && this->currentWidget() == m_compDetailWidget) {
        if (compAct) compAct->setChecked(true);
    } else if (this->currentWidget() == m_cpudetailWidget) {
        qCDebug(app) << "Current widget is CPU, checking CPU action";
        cpuAct->setChecked(true);
    } else if (this->currentWidget() == m_memDetailWidget) {
        qCDebug(app) << "Current widget is Memory, checking Memory action";
        memAct->setChecked(true);
    } else if (this->currentWidget() == m_netifDetailWidget) {
        qCDebug(app) << "Current widget is Network, checking Network action";
        netifAct->setChecked(true);
    } else if (this->currentWidget() == m_blockDevDetailWidget) {
        qCDebug(app) << "Current widget is Disk, checking Disk action";
        blockDevAct->setChecked(true);
    } else if (this->currentWidget() == m_gpuDetailWidget) {
        // Check the entry of the device the GPU page currently shows
        if (auto *summary = m_gpuDetailWidget->findChild<QWidget *>(QStringLiteral("GPUSummary"))) {
            Q_UNUSED(summary)
        }
    }

    QAction *resAct = m_menu->exec(pos);
    if (resAct != nullptr && resAct == compAct) {
        qCDebug(app) << "Comprehensive action triggered";
        if (m_compDetailWidget == nullptr) {
            m_compDetailWidget = new ComprehensiveDetailView(this);
            m_compDetailWidget->setObjectName("ComprehensiveDetailView");
            this->insertWidget(0, m_compDetailWidget);
        }
        this->setCurrent(m_compDetailWidget);
    } else if (resAct == cpuAct) {
        qCDebug(app) << "CPU action triggered";
        if (m_cpudetailWidget == nullptr) {
            qCDebug(app) << "CPU detail widget is null, creating new one";
            m_cpudetailWidget = new CPUDetailWidget(this);
            this->insertWidget(1, m_cpudetailWidget);
        }
        this->setCurrent(m_cpudetailWidget);
    } else if (resAct == memAct) {
        qCDebug(app) << "Memory action triggered";
        if (m_memDetailWidget == nullptr) {
            qCDebug(app) << "Memory detail widget is null, creating new one";
            m_memDetailWidget = new MemDetailViewWidget(this);
            this->insertWidget(2, m_memDetailWidget);
        }
        this->setCurrent(m_memDetailWidget);
    } else if (resAct == netifAct) {
        qCDebug(app) << "Network action triggered";
        if (m_netifDetailWidget == nullptr) {
            qCDebug(app) << "Network detail widget is null, creating new one";
            m_netifDetailWidget = new NetifDetailViewWidget(this);
            this->insertWidget(3, m_netifDetailWidget);
        }
        this->setCurrent(m_netifDetailWidget);
    } else if (resAct == blockDevAct) {
        qCDebug(app) << "Disk action triggered";
        if (m_blockDevDetailWidget == nullptr) {
            qCDebug(app) << "Disk detail widget is null, creating new one";
            m_blockDevDetailWidget = new BlockDevDetailViewWidget(this);
            this->insertWidget(4, m_blockDevDetailWidget);
        }
        this->setCurrent(m_blockDevDetailWidget);
    } else if (m_gpuActionIndex.contains(resAct)) {
        if (m_gpuDetailWidget == nullptr) {
            m_gpuDetailWidget = new GPUDetailWidget(this);
            m_gpuDetailWidget->setObjectName("GPUDetailWidget");
            this->insertWidget(5, m_gpuDetailWidget);
        }
        m_gpuDetailWidget->selectDevice(m_gpuActionIndex.value(resAct));
        this->setCurrent(m_gpuDetailWidget);
    } else if (m_npuActionIndex.contains(resAct)) {
        if (m_npuDetailWidget == nullptr) {
            m_npuDetailWidget = new NPUDetailWidget(this);
            m_npuDetailWidget->setObjectName("NPUDetailWidget");
            this->insertWidget(6, m_npuDetailWidget);
        }
        m_npuDetailWidget->selectDevice(m_npuActionIndex.value(resAct));
        this->setCurrent(m_npuDetailWidget);
    }
}

void DetailViewStackedWidget::rebuildDeviceMenuEntries()
{
    auto *gpuModel = GPUInfoModel::instance();
    auto *npuModel = NPUInfoModel::instance();

    // Rebuild GPU entries
    const int gpuCount = gpuModel->deviceCount();
    if (m_gpuActions.size() != gpuCount) {
        for (QAction *act : m_gpuActions) {
            m_menu->removeAction(act);
            m_gpuActionIndex.remove(act);
            delete act;
        }
        m_gpuActions.clear();
        for (int i = 0; i < gpuCount; ++i) {
            auto *act = m_menu->addAction(
                QStringLiteral("GPU %1: ").arg(i)
                + (gpuModel->deviceAt(i).productName.isEmpty()
                       ? QStringLiteral("GPU %1").arg(i)
                       : gpuModel->deviceAt(i).productName));
            act->setObjectName(QStringLiteral("GpuAct%1").arg(i));
            act->setCheckable(true);
            m_gpuActionIndex.insert(act, i);
            m_gpuActions.append(act);
        }
    } else {
        // Same count: refresh the labels in place (model names can change)
        for (int i = 0; i < m_gpuActions.size(); ++i) {
            const auto &stat = gpuModel->deviceAt(i);
            m_gpuActions.at(i)->setText(
                QStringLiteral("GPU %1: ").arg(i)
                + (stat.productName.isEmpty() ? QStringLiteral("GPU %1").arg(i) : stat.productName));
        }
    }

    // Rebuild NPU entries
    const int npuCount = npuModel->deviceCount();
    if (m_npuActions.size() != npuCount) {
        for (QAction *act : m_npuActions) {
            m_menu->removeAction(act);
            m_npuActionIndex.remove(act);
            delete act;
        }
        m_npuActions.clear();
        for (int i = 0; i < npuCount; ++i) {
            auto *act = m_menu->addAction(
                QStringLiteral("NPU %1: ").arg(i)
                + (npuModel->deviceAt(i).productName.isEmpty()
                       ? QStringLiteral("NPU %1").arg(i)
                       : npuModel->deviceAt(i).productName));
            act->setObjectName(QStringLiteral("NpuAct%1").arg(i));
            act->setCheckable(true);
            m_npuActionIndex.insert(act, i);
            m_npuActions.append(act);
        }
    } else {
        for (int i = 0; i < m_npuActions.size(); ++i) {
            const auto &stat = npuModel->deviceAt(i);
            m_npuActions.at(i)->setText(
                QStringLiteral("NPU %1: ").arg(i)
                + (stat.productName.isEmpty() ? QStringLiteral("NPU %1").arg(i) : stat.productName));
        }
    }

    // Keep the entry of the shown device checked (both null => no GPU/NPU page)
    if (m_gpuDetailWidget && this->currentWidget() == m_gpuDetailWidget) {
        const int shown = m_gpuDetailWidget->currentDeviceIndex();
        for (int i = 0; i < m_gpuActions.size(); ++i)
            m_gpuActions.at(i)->setChecked(i == shown);
    } else if (m_npuDetailWidget && this->currentWidget() == m_npuDetailWidget) {
        const int shown = m_npuDetailWidget->currentDeviceIndex();
        for (int i = 0; i < m_npuActions.size(); ++i)
            m_npuActions.at(i)->setChecked(i == shown);
    }
}

void DetailViewStackedWidget::deleteDetailPage()
{
    qCDebug(app) << "Deleting all detail pages";
    DELETE_PAGE(m_compDetailWidget);
    DELETE_PAGE(m_cpudetailWidget);
    DELETE_PAGE(m_memDetailWidget);
    DELETE_PAGE(m_netifDetailWidget);
    DELETE_PAGE(m_blockDevDetailWidget);
    DELETE_PAGE(m_gpuDetailWidget);
    DELETE_PAGE(m_npuDetailWidget);
}
