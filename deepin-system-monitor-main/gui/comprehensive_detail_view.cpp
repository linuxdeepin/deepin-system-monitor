// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "comprehensive_detail_view.h"
#include "chart_view_widget.h"
#include "settings.h"
#include "ui_common.h"
#include "common/common.h"
#include "ddlog.h"

#include <DApplication>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <DApplicationHelper>
#else
#include <DGuiApplicationHelper>
#endif
#include <DPalette>
#include <DFontSizeManager>
#include <DLabel>
#include <DPushButton>

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QHeaderView>
#include <QFile>
#include <QFileDialog>
#include <QDateTime>
#include <QPainter>
#include <QPixmap>
#include <QDir>
#include <QBuffer>
#include <QMouseEvent>
#include <algorithm>

#include "system/system_monitor.h"
#include "system/device_db.h"
#include "system/sys_info.h"
#include "system/diskio_info.h"
#include "system/net_info.h"
#include "system/mem.h"
#include "model/cpu_info_model.h"
#include "model/gpu_info_model.h"
#include "model/npu_info_model.h"

DWIDGET_USE_NAMESPACE
using namespace core::system;
using namespace DDLog;

static const QColor kColorCPU {"#0EA5E9"};
static const QColor kColorMem {"#14B8A6"};
static const QColor kColorGPU {"#10B981"};
static const QColor kColorNPU {"#A855F7"};
static const QColor kColorNet {"#F97316"};
static const QColor kColorDisk {"#8B5CF6"};

ComprehensiveDetailView::ComprehensiveDetailView(QWidget *parent)
    : DFrame(parent)
{
    qCDebug(app) << "ComprehensiveDetailView constructor";
    initUI();
    rebuildIndicators();

    // Restore checked indicators from settings (gated by remember_layout)
    Settings *s = Settings::instance();
    QString checkedStr;
    if (rememberLayoutEnabled()) {
        checkedStr = s->getOption(kSettingKeyPerfOverviewChecked, kPerfOverviewCheckedAll).toString();
    } else {
        checkedStr = kPerfOverviewCheckedAll;
    }

    if (checkedStr == kPerfOverviewCheckedAll) {
        for (auto &info : m_indicators) {
            info.isChecked = true;
        }
    } else if (checkedStr.isEmpty()) {
        for (auto &info : m_indicators) {
            info.isChecked = false;
        }
    } else {
        QStringList keys = checkedStr.split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (auto &info : m_indicators) {
            info.isChecked = keys.contains(info.key);
        }
    }

    updateChartVisibility();
    updateSummaryTable();

    // Connect to system monitor for real data updates
    connect(SystemMonitor::instance(), &SystemMonitor::statInfoUpdated,
            this, &ComprehensiveDetailView::onStatInfoUpdated);

    // Connect GPU/NPU models for device hot-plug — only rebuild when device count changes
    connect(GPUInfoModel::instance(), &GPUInfoModel::modelUpdated, this, [this]() {
        checkDeviceCountChanged();
    });
    connect(NPUInfoModel::instance(), &NPUInfoModel::modelUpdated, this, [this]() {
        checkDeviceCountChanged();
    });
}

ComprehensiveDetailView::~ComprehensiveDetailView()
{
}

void ComprehensiveDetailView::initUI()
{
    qCDebug(app) << "ComprehensiveDetailView initUI";
    setFrameStyle(DFrame::NoFrame);
    setAutoFillBackground(false);

    QVariant dur = Settings::instance()->getOption("monitor_duration", 60);
    QVariant interval = Settings::instance()->getOption("sample_interval", 1);
    m_monitorDuration = dur.toInt() > 0 ? dur.toInt() : 60;
    m_sampleInterval = interval.toInt() > 0 ? interval.toInt() : 1;

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 16, 22, 16);
    layout->setSpacing(8);

    // Title row (pause/export handled by toolbar to avoid duplication)
    auto *titleLayout = new QHBoxLayout();
    m_titleLabel = new DLabel(tr("Comprehensive Monitor"), this);
    DFontSizeManager::instance()->bind(m_titleLabel, DFontSizeManager::T5, QFont::Bold);
    titleLayout->addWidget(m_titleLabel);
    titleLayout->addStretch();

    layout->addLayout(titleLayout);

    // Chip bar
    m_chipBar = new QWidget(this);
    auto *chipLayout = new QHBoxLayout(m_chipBar);
    chipLayout->setContentsMargins(0, 0, 0, 0);
    chipLayout->setSpacing(8);

    m_windowInfoLabel = new DLabel(
        tr("Window: %1s \xc2\xb7 Sample: %2s").arg(m_monitorDuration).arg(m_sampleInterval), this);
    DFontSizeManager::instance()->bind(m_windowInfoLabel, DFontSizeManager::T8);
    chipLayout->addStretch();
    chipLayout->addWidget(m_windowInfoLabel);

    layout->addWidget(m_chipBar);

    // Chart title row
    auto *chartTitleLayout = new QHBoxLayout();
    m_chartTitleLabel = new DLabel(tr("Resource utilization overlay (0~100%)"), this);
    DFontSizeManager::instance()->bind(m_chartTitleLabel, DFontSizeManager::T8);
    m_chartTitleLabel->setForegroundRole(DPalette::TextTips);
    chartTitleLayout->addWidget(m_chartTitleLabel);
    chartTitleLayout->addStretch();
    auto *yAxisLabel = new DLabel("100%", this);
    DFontSizeManager::instance()->bind(yAxisLabel, DFontSizeManager::T8);
    yAxisLabel->setForegroundRole(DPalette::TextTips);
    chartTitleLayout->addWidget(yAxisLabel);
    layout->addLayout(chartTitleLayout);

    // Chart container with single ChartViewWidget in multi-series mode
    auto *chartContainer = new QWidget(this);
    chartContainer->setMinimumHeight(300);
    auto *chartLayout = new QVBoxLayout(chartContainer);
    chartLayout->setContentsMargins(0, 0, 0, 0);
    chartLayout->setSpacing(0);

    m_chart = new ChartViewWidget(ChartViewWidget::NET_CHART, chartContainer);
    m_chart->setMultiSeriesMode(true);
    m_chart->setFixedMaxData(100.0);
    m_chart->setMaxDataCount(m_monitorDuration / m_sampleInterval);
    m_chart->setCrosshairEnabled(true);
    m_chart->setZoomEnabled(true);
    m_chart->setSpeedAxis(false);
    m_chart->setAxisTitle(QString());
    m_chart->setSeriesValueSuffix("%");
    chartLayout->addWidget(m_chart);

    // Empty state label (hidden by default)
    m_emptyStateLabel = new QLabel(tr("Please select at least one indicator"), chartContainer);
    m_emptyStateLabel->setAlignment(Qt::AlignCenter);
    m_emptyStateLabel->setStyleSheet("font-size: 13px; background: transparent;");
    refreshEmptyStateColor();
    m_emptyStateLabel->hide();

    layout->addWidget(chartContainer, 1);

    // Summary table
    m_summaryTable = new QTableWidget(this);
    m_summaryTable->setColumnCount(2);
    m_summaryTable->horizontalHeader()->setVisible(false);
    m_summaryTable->verticalHeader()->setVisible(false);
    m_summaryTable->setShowGrid(false);
    m_summaryTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_summaryTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_summaryTable->setFocusPolicy(Qt::NoFocus);
    m_summaryTable->setFrameShape(QFrame::NoFrame);
    m_summaryTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_summaryTable->verticalHeader()->setDefaultSectionSize(33);
    layout->addWidget(m_summaryTable);
}

void ComprehensiveDetailView::rebuildIndicators()
{
    qCDebug(app) << "ComprehensiveDetailView rebuildIndicators";

    // Preserve checked state for existing indicators
    QHash<QString, bool> oldChecked;
    for (const auto &info : m_indicators) {
        oldChecked[info.key] = info.isChecked;
    }

    m_indicators.clear();

    m_indicators.append({QStringLiteral("cpu"), tr("CPU"), kColorCPU, true,
                         oldChecked.value("cpu", true)});

    m_indicators.append({QStringLiteral("memory"), tr("Memory"), kColorMem, true,
                         oldChecked.value("memory", true)});

    // GPU devices - dynamic from model
    auto *gpuModel = GPUInfoModel::instance();
    int gpuCount = gpuModel ? gpuModel->deviceCount() : 0;
    for (int i = 0; i < gpuCount; ++i) {
        QString key = QStringLiteral("gpu:%1").arg(i);
        m_indicators.append({key, tr("GPU %1").arg(i), kColorGPU, true,
                             oldChecked.value(key, true)});
    }

    // NPU devices - dynamic from model
    auto *npuModel = NPUInfoModel::instance();
    int npuCount = npuModel ? npuModel->deviceCount() : 0;
    for (int i = 0; i < npuCount; ++i) {
        QString key = QStringLiteral("npu:%1").arg(i);
        m_indicators.append({key, tr("NPU %1").arg(i), kColorNPU, true,
                             oldChecked.value(key, true)});
    }

    m_indicators.append({QStringLiteral("net"), tr("Network"), kColorNet, false,
                         oldChecked.value("net", true)});

    m_indicators.append({QStringLiteral("disk"), tr("Disk"), kColorDisk, false,
                         oldChecked.value("disk", true)});

    // Rebuild chips
    auto *chipLayout = qobject_cast<QHBoxLayout *>(m_chipBar->layout());
    // Remove existing chips (keep stretch + window info label)
    while (chipLayout->count() > 0) {
        auto *item = chipLayout->takeAt(0);
        if (item->widget() && item->widget() != m_windowInfoLabel) {
            delete item->widget();
        }
        delete item;
    }
    m_chips.clear();

    for (const auto &info : m_indicators) {
        // Create custom chip widget (capsule with color dot)
        auto *chip = new QWidget(m_chipBar);
        chip->setFixedHeight(23);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setProperty("indicatorKey", info.key);
        chip->setProperty("checked", info.isChecked);

        auto *chipL = new QHBoxLayout(chip);
        chipL->setContentsMargins(11, 2, 11, 2);
        chipL->setSpacing(6);

        auto *dot = new QLabel(chip);
        dot->setFixedSize(7, 7);
        dot->setStyleSheet(QString("background-color: %1; border-radius: 3px;").arg(info.color.name()));
        chipL->addWidget(dot);

        auto *text = new QLabel(info.label, chip);
        text->setStyleSheet("font-size: 13px; background: transparent;");
        chipL->addWidget(text);

        // Set initial style based on checked state
        auto updateChipStyle = [this, chip](bool checked) {
            chip->setStyleSheet(chipStyleSheet(checked));
        };
        updateChipStyle(info.isChecked);

        // Handle click
        chip->installEventFilter(this);
        connect(this, &QObject::destroyed, chip, [chip]() {});

        m_chips.insert(info.key, chip);
        chipLayout->insertWidget(chipLayout->count(), chip);
    }
    chipLayout->addStretch();
    chipLayout->addWidget(m_windowInfoLabel);

    // Rebuild chart series
    m_chart->clearSeriesData();
    for (const auto &info : m_indicators) {
        m_chart->addSeries(info.key, info.color, info.label);
        m_chart->setSeriesVisible(info.key, info.isChecked);
    }
    // Net and disk series show real rates (KB/s, MB/s) in tooltip instead of percentage
    m_chart->setSeriesUseRawTooltip(QStringLiteral("net"), true);
    m_chart->setSeriesUseRawTooltip(QStringLiteral("disk"), true);

    // Pre-fill series with 0 values so the chart starts full-width like the side cards
    int preFillCount = m_monitorDuration / m_sampleInterval;
    for (const auto &info : m_indicators) {
        for (int i = 0; i < preFillCount; ++i) {
            m_chart->addSeriesData(info.key, QVariant(0.0), false);
        }
    }
}

bool ComprehensiveDetailView::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        auto *chip = qobject_cast<QWidget *>(watched);
        if (chip && chip->property("indicatorKey").isValid()) {
            QString key = chip->property("indicatorKey").toString();
            for (auto &info : m_indicators) {
                if (info.key == key) {
                    info.isChecked = !info.isChecked;
                    chip->setProperty("checked", info.isChecked);
                    // Update style
                    chip->setStyleSheet(chipStyleSheet(info.isChecked));
                    break;
                }
            }
            onChipToggled();
            return true;
        }
    }
    return DFrame::eventFilter(watched, event);
}

void ComprehensiveDetailView::updateChartVisibility()
{
    bool anyChecked = false;
    for (const auto &info : m_indicators) {
        m_chart->setSeriesVisible(info.key, info.isChecked);
        if (info.isChecked) anyChecked = true;
    }

    // Empty state
    if (m_emptyStateLabel) {
        m_emptyStateLabel->setVisible(!anyChecked);
        m_chart->setVisible(anyChecked);
    }
    updateSummaryTable();
}

void ComprehensiveDetailView::onChipToggled()
{
    updateChartVisibility();
    persistChecked();
}

void ComprehensiveDetailView::persistChecked()
{
    if (!rememberLayoutEnabled()) {
        return;
    }
    QStringList checked;
    bool allChecked = true;
    for (const auto &info : m_indicators) {
        if (info.isChecked) {
            checked.append(info.key);
        } else {
            allChecked = false;
        }
    }
    QString value;
    if (allChecked) {
        value = kPerfOverviewCheckedAll;
    } else if (checked.isEmpty()) {
        value = QStringLiteral("");
    } else {
        value = checked.join(QStringLiteral(","));
    }
    Settings::instance()->setOption(kSettingKeyPerfOverviewChecked, value);
}

QStringList ComprehensiveDetailView::checkedIndicators() const
{
    QStringList result;
    for (const auto &info : m_indicators) {
        if (info.isChecked) {
            result.append(info.key);
        }
    }
    return result;
}

void ComprehensiveDetailView::setCheckedIndicators(const QStringList &keys)
{
    for (auto &info : m_indicators) {
        info.isChecked = keys.contains(info.key);
    }
}

void ComprehensiveDetailView::setPaused(bool paused)
{
    m_paused = paused;
    m_chart->setPaused(paused);
}

bool ComprehensiveDetailView::rememberLayoutEnabled() const
{
    Settings *s = Settings::instance();
    QVariant val = s->getOption("remember_layout", true);
    return val.toBool();
}

void ComprehensiveDetailView::onStatInfoUpdated()
{
    if (m_paused) return;
    checkDeviceCountChanged();
    updateChartData();
}

void ComprehensiveDetailView::checkDeviceCountChanged()
{
    auto *gpuModel = GPUInfoModel::instance();
    int gpuCount = gpuModel ? gpuModel->deviceCount() : 0;
    auto *npuModel = NPUInfoModel::instance();
    int npuCount = npuModel ? npuModel->deviceCount() : 0;

    if (gpuCount != m_prevGpuCount || npuCount != m_prevNpuCount) {
        m_prevGpuCount = gpuCount;
        m_prevNpuCount = npuCount;
        rebuildIndicators();
        updateChartVisibility();
        updateSummaryTable();
    }
}

void ComprehensiveDetailView::updateChartData()
{
    if (m_paused) return;

    auto *db = DeviceDB::instance();
    if (!db) return;

    // CPU usage
    auto *cpuModel = CPUInfoModel::instance();
    if (cpuModel) {
        qreal cpuPercent = cpuModel->cpuAllPercent();
        if (!std::isnan(cpuPercent)) {
            m_chart->addSeriesData("cpu", QVariant(cpuPercent));
            m_currentValues["cpu"] = cpuPercent;
            m_currentRawValues["cpu"] = cpuPercent;
            if (cpuPercent > m_peakValues.value("cpu", 0))
                m_peakValues["cpu"] = cpuPercent;
            if (cpuPercent > m_peakRawValues.value("cpu", 0))
                m_peakRawValues["cpu"] = cpuPercent;
        }
    }

    // Memory usage
    auto *memInfo = db->memInfo();
    if (memInfo && memInfo->memTotal() > 0) {
        qreal memPercent = (memInfo->memTotal() - memInfo->memAvailable()) * 100.0 / memInfo->memTotal();
        m_chart->addSeriesData("memory", QVariant(memPercent));
        m_currentValues["memory"] = memPercent;
        m_currentRawValues["memory"] = memPercent;
        if (memPercent > m_peakValues.value("memory", 0))
            m_peakValues["memory"] = memPercent;
        if (memPercent > m_peakRawValues.value("memory", 0))
            m_peakRawValues["memory"] = memPercent;
    }

    // GPU devices
    auto *gpuModel = GPUInfoModel::instance();
    if (gpuModel) {
        for (int i = 0; i < gpuModel->deviceCount(); ++i) {
            auto stat = gpuModel->deviceAt(i);
            QString key = QStringLiteral("gpu:%1").arg(i);
            if (stat.valid && !DeviceStat::isNaN(stat.utilization)) {
                qreal val = stat.utilization;
                m_chart->addSeriesData(key, QVariant(val));
                m_currentValues[key] = val;
                m_currentRawValues[key] = val;
                if (val > m_peakValues.value(key, 0))
                    m_peakValues[key] = val;
                if (val > m_peakRawValues.value(key, 0))
                    m_peakRawValues[key] = val;
                // Extra info: memory
                if (!DeviceStat::isNaN(stat.memUsed) && !DeviceStat::isNaN(stat.memTotal) && stat.memTotal > 0) {
                    double memGB = stat.memUsed / (1024.0 * 1024.0 * 1024.0);
                    double totalGB = stat.memTotal / (1024.0 * 1024.0 * 1024.0);
                    m_extraInfo[key] = tr("VRAM %1 / %2 GB").arg(memGB, 0, 'f', 1).arg(totalGB, 0, 'f', 1);
                }
            } else {
                m_chart->addSeriesData(key, QVariant(0.0), true);
            }
        }
    }

    // NPU devices
    auto *npuModel = NPUInfoModel::instance();
    if (npuModel) {
        for (int i = 0; i < npuModel->deviceCount(); ++i) {
            auto stat = npuModel->deviceAt(i);
            QString key = QStringLiteral("npu:%1").arg(i);
            if (stat.valid && !DeviceStat::isNaN(stat.utilization)) {
                qreal val = stat.utilization;
                m_chart->addSeriesData(key, QVariant(val));
                m_currentValues[key] = val;
                m_currentRawValues[key] = val;
                if (val > m_peakValues.value(key, 0))
                    m_peakValues[key] = val;
                if (val > m_peakRawValues.value(key, 0))
                    m_peakRawValues[key] = val;
                if (!DeviceStat::isNaN(stat.memUsed) && !DeviceStat::isNaN(stat.memTotal) && stat.memTotal > 0) {
                    double memGB = stat.memUsed / (1024.0 * 1024.0 * 1024.0);
                    double totalGB = stat.memTotal / (1024.0 * 1024.0 * 1024.0);
                    m_extraInfo[key] = tr("Memory %1 / %2 GB").arg(memGB, 0, 'f', 1).arg(totalGB, 0, 'f', 1);
                }
            } else {
                m_chart->addSeriesData(key, QVariant(0.0), true);
            }
        }
    }

    // Network: recvBps + sentBps, normalize by window peak
    auto *netInfo = db->netInfo();
    if (netInfo) {
        qreal recvBps = netInfo->recvBps();
        qreal sentBps = netInfo->sentBps();
        qreal totalNet = recvBps + sentBps;
        qreal netPeak = qMax(m_peakRawValues.value("net", 0.0), totalNet);
        m_peakRawValues["net"] = netPeak;
        m_currentRawValues["net"] = totalNet;
        qreal normalized = (netPeak > 0) ? (totalNet / netPeak * 100.0) : 0.0;
        m_chart->addSeriesData("net", QVariant(normalized), false, QVariant(totalNet));
        m_currentValues["net"] = normalized;
        if (normalized > m_peakValues.value("net", 0))
            m_peakValues["net"] = normalized;
    }

    // Disk: readBps + writeBps, normalize by window peak
    auto *diskIo = db->diskIoInfo();
    if (diskIo) {
        qreal readBps = diskIo->diskIoReadBps();
        qreal writeBps = diskIo->diskIoWriteBps();
        qreal totalDisk = readBps + writeBps;
        qreal diskPeak = qMax(m_peakRawValues.value("disk", 0.0), totalDisk);
        m_peakRawValues["disk"] = diskPeak;
        m_currentRawValues["disk"] = totalDisk;
        qreal normalized = (diskPeak > 0) ? (totalDisk / diskPeak * 100.0) : 0.0;
        m_chart->addSeriesData("disk", QVariant(normalized), false, QVariant(totalDisk));
        m_currentValues["disk"] = normalized;
        if (normalized > m_peakValues.value("disk", 0))
            m_peakValues["disk"] = normalized;
    }

    updateSummaryTable();
}

static QString formatRate(qreal bytesPerSec)
{
    if (bytesPerSec < 1024.0) {
        return QString::number(bytesPerSec, 'f', 1) + " B/s";
    } else if (bytesPerSec < 1024.0 * 1024.0) {
        return QString::number(bytesPerSec / 1024.0, 'f', 1) + " KB/s";
    } else {
        return QString::number(bytesPerSec / (1024.0 * 1024.0), 'f', 1) + " MB/s";
    }
}

void ComprehensiveDetailView::updateSummaryTable()
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    auto *dAppHelper = DApplicationHelper::instance();
#else
    auto *dAppHelper = DGuiApplicationHelper::instance();
#endif
    auto dpalette = dAppHelper->applicationPalette();
    QColor textColor = dpalette.color(DPalette::Text);
    QColor tipsColor = dpalette.color(DPalette::TextTips);
    QColor zebraColor = textColor;
    zebraColor.setAlphaF(0.03);
    QColor separatorColor = textColor;
    separatorColor.setAlphaF(0.06);

    QStringList checked = checkedIndicators();
    int N = checked.size();
    int rows = (N + 1) / 2 + 1;

    m_summaryTable->setRowCount(rows);
    m_summaryTable->setColumnCount(2);

    int row = 0;
    for (int i = 0; i < N; i += 2) {
        for (int col = 0; col < 2 && (i + col) < N; ++col) {
            const QString &key = checked[i + col];
            for (const auto &info : m_indicators) {
                if (info.key != key) continue;

                QString label = info.label + " " + tr("Current / Peak");
                QString curStr, peakStr;
                if (info.isPercentage) {
                    curStr = QString::number(m_currentValues.value(key, 0), 'f', 1) + "%";
                    peakStr = QString::number(m_peakValues.value(key, 0), 'f', 1) + "%";
                } else {
                    curStr = formatRate(m_currentRawValues.value(key, 0));
                    peakStr = formatRate(m_peakRawValues.value(key, 0));
                }
                QString value = curStr + " / " + peakStr;
                if (m_extraInfo.contains(key)) {
                    value += " (" + m_extraInfo[key] + ")";
                }
                QString text = label + QStringLiteral(" \u2014 ") + value;

                auto *item = new QTableWidgetItem(text);
                item->setForeground(textColor);
                item->setFont(QFont("", -1, -1, false));
                if (row % 2 == 1) {
                    item->setBackground(zebraColor);
                }
                m_summaryTable->setItem(row, col, item);
                break;
            }
        }
        ++row;
    }

    // Fixed summary row
    QString leftText = tr("Monitor window / Sample") + QStringLiteral(" \u2014 ") +
                       QString::number(m_monitorDuration) + "s / " +
                       QString::number(m_sampleInterval) + "s" +
                       tr(" (adjustable in settings)");
    auto *leftItem = new QTableWidgetItem(leftText);
    leftItem->setForeground(tipsColor);
    m_summaryTable->setItem(row, 0, leftItem);

    QString rightText = rememberLayoutEnabled()
        ? tr("Auto-saved indicator selection and view")
        : tr("Not enabled");
    auto *rightItem = new QTableWidgetItem(rightText);
    rightItem->setForeground(tipsColor);
    m_summaryTable->setItem(row, 1, rightItem);

    m_summaryTable->resizeColumnsToContents();
    m_summaryTable->resizeRowsToContents();
}


QString ComprehensiveDetailView::chipStyleSheet(bool checked) const
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    auto *dAppHelper = DApplicationHelper::instance();
#else
    auto *dAppHelper = DGuiApplicationHelper::instance();
#endif
    auto palette = dAppHelper->applicationPalette();

    if (checked) {
        QColor highlight = palette.color(DPalette::Highlight);
        QColor bg = highlight;
        bg.setAlpha(38);
        return QString("QWidget { background-color: rgba(%1,%2,%3,%4); "
                        "border: 1px solid %5; border-radius: 11px; }")
            .arg(bg.red())
            .arg(bg.green())
            .arg(bg.blue())
            .arg(bg.alpha())
            .arg(highlight.name());
    } else {
        QColor border = palette.color(DPalette::FrameBorder);
        return QString("QWidget { background-color: transparent; "
                        "border: 1px solid %1; border-radius: 11px; }")
            .arg(border.name());
    }
}

void ComprehensiveDetailView::refreshChipStyles()
{
    for (auto it = m_chips.begin(); it != m_chips.end(); ++it) {
        QWidget *chip = it.value();
        bool checked = chip->property("checked").toBool();
        chip->setStyleSheet(chipStyleSheet(checked));
    }
}

void ComprehensiveDetailView::refreshEmptyStateColor()
{
    if (!m_emptyStateLabel) return;

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    auto *dAppHelper = DApplicationHelper::instance();
#else
    auto *dAppHelper = DGuiApplicationHelper::instance();
#endif
    auto palette = dAppHelper->applicationPalette();
    QColor tipsColor = palette.color(DPalette::TextTips);

    QPalette pal = m_emptyStateLabel->palette();
    pal.setColor(QPalette::WindowText, tipsColor);
    m_emptyStateLabel->setPalette(pal);
}

void ComprehensiveDetailView::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::PaletteChange) {
        refreshChipStyles();
        refreshEmptyStateColor();
        updateSummaryTable();
    }
    DFrame::changeEvent(event);
}

void ComprehensiveDetailView::onExportCsv()
{
    QString defaultName = QStringLiteral("system_monitor_overview_%1.csv")
        .arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
    QString path = QFileDialog::getSaveFileName(this,
        tr("Export CSV"),
        QDir::homePath() + "/" + defaultName,
        QStringLiteral("CSV Files (*.csv)"));
    if (path.isEmpty()) return;

    QByteArray csv;
    csv.append("\xef\xbb\xbf");

    QStringList checked = checkedIndicators();
    csv.append("Time");
    for (const auto &key : checked) {
        for (const auto &info : m_indicators) {
            if (info.key == key) {
                csv.append(",");
                csv.append(info.label.toUtf8());
                break;
            }
        }
    }
    csv.append("\n");

    // Get series data from chart
    auto series = m_chart->seriesList();
    int maxPoints = 0;
    QHash<QString, QList<QVariant>> seriesData;
    QHash<QString, QList<bool>> seriesInvalid;
    for (const auto &s : series) {
        if (checked.contains(s.key)) {
            seriesData[s.key] = s.data;
            seriesInvalid[s.key] = s.invalid;
            maxPoints = qMax(maxPoints, s.data.size());
        }
    }

    for (int i = 0; i < maxPoints; ++i) {
        int secondsAgo = (maxPoints - 1 - i) * m_sampleInterval;
        QDateTime dt = QDateTime::currentDateTime().addSecs(-secondsAgo);
        csv.append(dt.toString("HH:mm:ss").toUtf8());

        for (const auto &key : checked) {
            csv.append(",");
            const auto &data = seriesData.value(key);
            const auto &invalid = seriesInvalid.value(key);
            if (i < data.size()) {
                if (i < invalid.size() && invalid[i]) {
                    csv.append(tr("Not ready").toUtf8());
                } else {
                    for (const auto &info : m_indicators) {
                        if (info.key == key) {
                            if (info.isPercentage) {
                                csv.append(QString::number(data[i].toDouble(), 'f', 1).toUtf8());
                                csv.append("%");
                            } else {
                                csv.append(formatRate(data[i].toDouble()).toUtf8());
                            }
                            break;
                        }
                    }
                }
            }
        }
        csv.append("\n");
    }

    QFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(csv);
        file.close();
    }
}

void ComprehensiveDetailView::onExportPng()
{
    QString defaultName = QStringLiteral("system_monitor_overview_%1.png")
        .arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
    QString path = QFileDialog::getSaveFileName(this,
        tr("Export PNG"),
        QDir::homePath() + "/" + defaultName,
        QStringLiteral("PNG Files (*.png)"));
    if (path.isEmpty()) return;

    QPixmap pixmap(m_chart->size() + QSize(0, 60));
    pixmap.fill(Qt::white);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);

    // Title
    painter.setPen(QColor("#1E293B"));
    QFont titleFont = painter.font();
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.drawText(QRect(10, 5, pixmap.width() - 20, 30),
        Qt::AlignLeft | Qt::AlignVCenter, tr("Comprehensive Monitor"));

    // Time window
    QFont smallFont = painter.font();
    smallFont.setBold(false);
    smallFont.setPointSizeF(smallFont.pointSizeF() - 1);
    painter.setFont(smallFont);
    painter.setPen(QColor("#6B7280"));
    painter.drawText(QRect(10, 35, pixmap.width() - 20, 20),
        Qt::AlignLeft | Qt::AlignVCenter,
        tr("Window: %1s \xc2\xb7 Sample: %2s").arg(m_monitorDuration).arg(m_sampleInterval));

    // Render chart
    m_chart->render(&painter, QPoint(0, 60));

    pixmap.save(path, "PNG");
}
