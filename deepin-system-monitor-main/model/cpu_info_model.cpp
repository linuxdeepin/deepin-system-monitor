// Copyright (C) 2019-2026 ~ 2026 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cpu_info_model.h"

#include "system/cpu_set.h"
#include "cpu_list_model.h"
#include "system/device_db.h"
#include "system/hwmon_reader.h"
#include "system/system_monitor.h"
#include "system/sys_info.h"
#include "ddlog.h"

#include <cmath>
#include <limits>

#include <QApplication>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <QRegExp>
#else
#include <QRegularExpression>
#endif

#include <algorithm>

using namespace DDLog;

Q_GLOBAL_STATIC(CPUInfoModel, theInstance)
CPUInfoModel::CPUInfoModel() : QObject(nullptr)
{
    qCDebug(app) << "CPUInfoModel constructor";
    m_period = TimePeriod(TimePeriod::kNoPeriod, {2, 0});
    m_overallStatSample.reset(new CPUStatSample(m_period));
    m_overallUsageSample.reset(new CPUUsageSample(m_period));
    m_loadAvgSampleDB.reset(new LoadAvgSample(m_period));

    m_sysInfo = SysInfo::instance();
    m_cpuSet = DeviceDB::instance()->cpuSet();

    connect(SystemMonitor::instance(), &SystemMonitor::statInfoUpdated, this, &CPUInfoModel::updateModel);
}

CPUInfoModel *CPUInfoModel::instance()
{
    qCDebug(app) << "CPUInfoModel::instance()";
    return theInstance();
}

QString CPUInfoModel::uptime() const
{
    qCDebug(app) << "CPUInfoModel::uptime()";
    QString buffer;
    time_t uptime = m_sysInfo->uptime().tv_sec;
    long days = uptime / 86400;
    long hours = (uptime - days * 86400) / 3600;
    long mins = (uptime - days * 86400 - hours * 3600) / 60;
    // TODO: move tr to i18n.cpp
    buffer = tr("%1 days %2 hours %3 minutes")
             .arg(days)
             .arg(hours)
             .arg(mins);
    return buffer;
}

double CPUInfoModel::cpuTemperature() const
{
    auto *db = DeviceDB::instance();
    if (db && db->hwmonReader())
        return db->hwmonReader()->readCpuTemperature();
    return std::numeric_limits<double>::quiet_NaN();
}

SysInfo *CPUInfoModel::sysInfo()
{
    // qCDebug(app) << "CPUInfoModel::sysInfo()";
    return m_sysInfo;
}

CPUSet *CPUInfoModel::cpuSet()
{
    // qCDebug(app) << "CPUInfoModel::cpuSet()";
    return m_cpuSet;
}

void CPUInfoModel::updateModel()
{
    qCDebug(app) << "CPUInfoModel::updateModel()";
    m_overallStatSample->addSample(new CPUStatSampleFrame(m_sysInfo->uptime(), std::make_shared<struct cpu_stat_t>(*m_cpuSet->stat())));

    m_overallUsageSample->addSample(new CPUUsageSampleFrame(m_sysInfo->uptime(), std::make_shared<struct cpu_usage_t>(*m_cpuSet->usage())));

    m_loadAvgSampleDB->addSample(new LoadAvgSampleFrame(m_sysInfo->uptime(), std::make_shared<struct load_avg_t>(*m_sysInfo->loadAvg())));

    for (auto &cpuname : m_cpuSet->cpuLogicName()) {
        if (m_singleUsageSample.contains(cpuname)) {
            m_singleUsageSample[cpuname]->addSample(new CPUUsageSampleFrame(m_sysInfo->uptime(), std::make_shared<struct cpu_usage_t>(*m_cpuSet->usageDB(cpuname))));
        } else {
            // qCDebug(app) << "Creating new usage sample for cpu:" << cpuname;
            auto smaple = std::make_shared<Sample<cpu_usage_t>>(m_period);
            smaple->addSample(new CPUUsageSampleFrame(m_sysInfo->uptime(), std::make_shared<struct cpu_usage_t>(*m_cpuSet->usageDB(cpuname))));
            m_singleUsageSample.insert(cpuname, smaple);
        }

//        auto model = std::make_shared<CPUStatModel>(m_period, this);
//        if (model && model->m_statSampleDB)
//            model->m_statSampleDB->addSample(new CPUStatSampleFrame(m_sysInfo->uptime(), std::make_shared<struct cpu_stat_t>(*m_cpuSet->statDB(cpuname))));

//        if (model && model->m_usageSampleDB)
//            model->m_usageSampleDB->addSample(new CPUUsageSampleFrame(m_sysInfo->uptime(), std::make_shared<struct cpu_usage_t>(*m_cpuSet->usageDB(cpuname))));

//        m_cpuListModel->m_statModelDB[info.logicalName()] = model;
    } // ::for

    emit modelUpdated();
} // ::updateModel

QList<qreal> CPUInfoModel::cpuPercentList() const
{
    qCDebug(app) << "CPUInfoModel::cpuPercentList()";
    QList<qreal> percentList;

    // m_singleUsageSample is keyed by "cpuN"; QMap orders keys by byte-wise
    // lexicographic order, so with 10+ cores "cpu10" sorts before "cpu2",
    // mismatching the numeric order used by top / /proc/stat. Sort by N
    // numerically so the returned index aligns with the CPU number.
    QList<QByteArray> names = m_singleUsageSample.keys();
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Qt5: QRegExp is deprecated but available; use indexIn + cap to extract digits
    static QRegExp re(R"(\d+)");
    std::sort(names.begin(), names.end(), [](const QByteArray &a, const QByteArray &b) {
        re.indexIn(QString::fromLatin1(a));
        int na = re.cap(0).toInt();
        re.indexIn(QString::fromLatin1(b));
        int nb = re.cap(0).toInt();
        return na < nb;
    });
#else
    // Qt6: QRegularExpression, match + captured
    static const QRegularExpression re(R"(\d+)");
    std::sort(names.begin(), names.end(), [](const QByteArray &a, const QByteArray &b) {
        return re.match(QString::fromLatin1(a)).captured(0).toInt()
             < re.match(QString::fromLatin1(b)).captured(0).toInt();
    });
#endif
    for (const auto &name : names) {
        const auto &sample = m_singleUsageSample.value(name);
        const auto &pair = sample->recentSamplePair();
        percentList << CPUUsageSampleFrame::cpupc(pair.first, pair.second);
    }
    return percentList;
}

qreal CPUInfoModel::cpuAllPercent() const
{
    // qCDebug(app) << "CPUInfoModel::cpuAllPercent()";
    auto pair = m_overallUsageSample->recentSamplePair();
    return CPUUsageSampleFrame::cpupc(pair.first, pair.second);
}

QString CPUInfoModel::loadavg() const
{
    // qCDebug(app) << "CPUInfoModel::loadavg()";
    QString buffer {};
    buffer << *m_sysInfo->loadAvg();
    return buffer;
}

uint CPUInfoModel::nProcesses() const
{
    // qCDebug(app) << "CPUInfoModel::nProcesses()";
    return m_sysInfo->nprocesses();
}

uint CPUInfoModel::nThreads() const
{
    // qCDebug(app) << "CPUInfoModel::nThreads()";
    return m_sysInfo->nthreads();
}

uint CPUInfoModel::nFileDescriptors() const
{
    // qCDebug(app) << "CPUInfoModel::nFileDescriptors()";
    return m_sysInfo->nfds();
}

QString CPUInfoModel::hostname() const
{
    // qCDebug(app) << "CPUInfoModel::hostname()";
    return m_sysInfo->hostname();
}

QString CPUInfoModel::osType() const
{
    // qCDebug(app) << "CPUInfoModel::osType()";
    return m_sysInfo->arch();
}

QString CPUInfoModel::osVersion() const
{
    // qCDebug(app) << "CPUInfoModel::osVersion()";
    return m_sysInfo->version();
}
