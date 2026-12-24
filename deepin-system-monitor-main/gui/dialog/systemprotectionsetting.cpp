// Copyright (C) 2011-2026 ~ 2026 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "systemprotectionsetting.h"
#include "helper.hpp"
#include "ddlog.h"
#include "common/thread_manager.h"
#include "system/system_monitor_thread.h"
#include <DSettingsWidgetFactory>
#include <DCommandLinkButton>
#include <DSwitchButton>
#include <DLineEdit>
#include <DPalette>
#include <DLabel>

#include <QStandardPaths>
#include <QApplication>
#include <DSettingsOption>
#include <DSettingsGroup>
#include <QDebug>
#include <QDBusInterface>
#include <QProcess>
#include <QTimer>
#include <QDBusConnection>
#include <QFile>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QIntValidator>
#include <QFont>
#include <QCheckBox>
#include <QComboBox>

#ifndef AlarmStatusOptionName
#    define AlarmStatusOptionName "setting.systemprotection.alarm_switch"
#    define AlarmCpuUsageOptionName "setting.systemprotection.alarm_cpu_usage"
#    define AlarmMemUsageOptionName "setting.systemprotection.alarm_memory_usage"
#    define AlarmIntervalOptionName "setting.systemprotection.alarm_interval"
#    define AlarmLastTimeOptionName "setting.systemprotection.alarm_last_time"
#    define AlarmGpuUsageOptionName "setting.systemprotection.alarm_gpu_usage"
#    define AlarmNpuUsageOptionName "setting.systemprotection.alarm_npu_usage"
#    define AlarmTemperatureOptionName "setting.systemprotection.alarm_temperature"
#    define MonitorDurationOptionName "setting.monitor_settings.monitor_duration"
#    define SampleIntervalOptionName "setting.monitor_settings.sample_interval"
#    define RememberLayoutOptionName "setting.monitor_settings.remember_layout"
#endif

// 与系统字体大小的偏移值，-1.5为小于系统字体大小1.5字号
static const double ToolTipFontSizeDiff = -1.5;
// 监控时长/采样频率下拉框统一固定宽度（px）：容纳最长译项（如 "60 minutes"）
// 加下拉箭头，且两行宽度一致
static const int kMonitorComboFixedWidth = 160;
int SystemProtectionSetting::m_lastValidCPUValue = 0;
int SystemProtectionSetting::m_lastValidMemoryValue = 0;
int SystemProtectionSetting::m_lastValidInternalValue = 0;
int SystemProtectionSetting::m_lastValidGpuValue = 0;
int SystemProtectionSetting::m_lastValidNpuValue = 0;
int SystemProtectionSetting::m_lastValidTempValue = 0;

Q_GLOBAL_STATIC(SystemProtectionSetting, theInstance)
using namespace DDLog;
// 修改控件字体大小
bool changeWidgetFontSizeByDiffWithSystem(QWidget *widget, double diff)
{
    qCDebug(app) << "changeWidgetFontSizeByDiffWithSystem";
    // 无效参数, 返回
    if (widget == nullptr || diff == 0.0) {
        qCWarning(app) << "Invalid widget or diff value";
        return false;
    }

    // 获取系统字体大小设置
    QDBusInterface interface(common::systemInfo().AppearanceService,
                             common::systemInfo().AppearancePath,
                             common::systemInfo().AppearanceInterface);
    // 获取失败，返回
    if (interface.isValid() == false) {
        qCWarning(app) << "Failed to create DBus interface for appearance service";
        return false;
    }

    // 获取系统字体大小
    double sysFontSize = interface.property("FontSize").toDouble();

    // 获取系统字体大小非法 或者 调整后值非法， 返回
    if (sysFontSize == 0.0 || sysFontSize + diff <= 0) {
        qCWarning(app) << "Invalid system font size:" << sysFontSize << "or adjusted size:" << (sysFontSize + diff);
        return false;
    }

    // 获得当前字体
    qCDebug(app) << "Changing widget font size, system font size:" << sysFontSize << "diff:" << diff;
    QFont font = widget->font();
    // 重设字体大小
    font.setPointSizeF(sysFontSize + diff);
    // 为 widget 设置字体
    widget->setFont(font);

    return true;
}

SystemProtectionSetting::SystemProtectionSetting(QObject *parent)
    : QObject(parent), mBackend(nullptr), mDsettings(nullptr), mDaemonInterface("org.deepin.SystemMonitorDaemon", "/org/deepin/SystemMonitorDaemon", "org.deepin.SystemMonitorDaemon")
{
    qCDebug(app) << "SystemProtectionSetting constructor";
    mDaemonInterface.setParent(this);
    // json文件加载setting基本结构
    mDsettings = DSettings::fromJsonFile(":/resources/settings.json");
    // 更新数据后台并同步数据
    onUpdateNewBackend();
    // 连接设置数据更改信号
    connect(mDsettings, &DSettings::valueChanged, this, &SystemProtectionSetting::onSettingItemChanged);
    // 跳转通知按钮单独处理
    connect(mDsettings->option("setting.messgae.message_setting"), &Dtk::Core::DSettingsOption::valueChanged,
            this, &SystemProtectionSetting::onMessgaeSetting);
}

SystemProtectionSetting::~SystemProtectionSetting()
{
    // qCDebug(app) << "SystemProtectionSetting destructor";
    if (mDsettings != nullptr) {
        // qCDebug(app) << "Deleting mDsettings";
        mDsettings->deleteLater();
    }

    if (mBackend != nullptr) {
        // qCDebug(app) << "Deleting mBackend";
        mBackend->deleteLater();
    }
}

// 返回全局单例
SystemProtectionSetting *SystemProtectionSetting::instance()
{
    // qCDebug(app) << "SystemProtectionSetting instance";
    return theInstance;
}

QPair<QWidget *, QWidget *> SystemProtectionSetting::createSettingLinkButtonHandle(QObject *obj)
{
    qCDebug(app) << "createSettingLinkButtonHandle";
    auto option = qobject_cast<DTK_CORE_NAMESPACE::DSettingsOption *>(obj);

    // 构建自定义Item
    QWidget *widget = new QWidget();
    QHBoxLayout *layout = new QHBoxLayout(widget);
    layout->addStretch();
    DCommandLinkButton *button = new DCommandLinkButton(tr("Settings"), widget);
    button->setObjectName("NotificationSettingLinkButton");
    button->setAccessibleName("NotificationSettingLinkButton");
    // 设置按钮字体大小，比系统标准字体小1.5号
    changeWidgetFontSizeByDiffWithSystem(button, ToolTipFontSizeDiff);
    layout->addWidget(button);
    widget->setLayout(layout);

    QPair<QWidget *, QWidget *> optionWidget = DSettingsWidgetFactory::createStandardItem(QByteArray(), option, widget);
    // 获取初始值
    option->setValue(option->defaultValue());

    option->connect(button, &DCommandLinkButton::clicked, option, [=]() {
        qCDebug(app) << "Settings button clicked, jumping to DDE setting center notification page";
        SystemProtectionSetting::instance()->onMessgaeSetting("");
    });
    if (widget != nullptr)
        widget->deleteLater();
    return optionWidget;
}

namespace {
// Section titles for each group inside the List Display card. Translated via the QObject
// context: the other settings dialog texts (Settings / System Protection / Notifications ...)
// use the same context, and GenerateSettingTranslate() holds the corresponding marker entries.
struct ColumnDisplaySection {
    const char *titleKey;
};
const ColumnDisplaySection kColumnDisplaySections[] = {
    { "Process columns" },
    { "Service columns" },
    { "User columns" },
};
constexpr int kColumnDisplaySectionCount =
        static_cast<int>(sizeof(kColumnDisplaySections) / sizeof(kColumnDisplaySections[0]));
constexpr int kColumnDisplayColumnCount = 4;   // 4 checkboxes per row

// Returns the translated section title. Out-of-range indexes yield an empty string so
// that new *_columns groups in settings.json never read past the static array (an
// out-of-range read would construct a QString from a wild pointer).
QString columnSectionTitle(int sectionIndex)
{
    if (sectionIndex < 0 || sectionIndex >= kColumnDisplaySectionCount) {
        qCWarning(app) << "no title configured for column display section" << sectionIndex;
        return QString();
    }
    return QObject::tr(kColumnDisplaySections[sectionIndex].titleKey);
}

// Creates a single column-option checkbox: the title uses the QObject-context
// translation (the option name in settings.json is the English source text); objectName
// is for tests and sync lookups. The receiver context of the two-way sync connection
// must be the checkbox itself — the option is a DSettings singleton option whose
// lifetime spans settings dialogs; if the connection were made on the option, the
// connection to the old checkbox would survive after the dialog closed, and the next
// valueChanged from any source (re-checking, toggling column visibility via the header
// context menu) would dereference the destroyed old checkbox and SIGSEGV (a coredump
// captured this path, see PMS STORY-42989).
// With the checkbox as receiver, Qt disconnects automatically when it is destroyed.
QCheckBox *createColumnCheckBox(DTK_CORE_NAMESPACE::DSettingsOption *opt, QWidget *parent)
{
    QCheckBox *checkBox = new QCheckBox(QObject::tr(opt->name().toUtf8().constData()), parent);
    checkBox->setObjectName("ColumnDisplayCheck_" + opt->key());
    checkBox->setAccessibleName("ColumnDisplayCheck_" + opt->key());
    checkBox->setChecked(opt->value().toBool());

    QObject::connect(checkBox, &QCheckBox::toggled, opt, [opt](bool checked) {
        opt->setValue(checked);
    });
    QObject::connect(opt, &DTK_CORE_NAMESPACE::DSettingsOption::valueChanged,
                     checkBox, [checkBox](const QVariant &value) {
        const bool b = value.toBool();
        if (checkBox->isChecked() != b) {
            checkBox->setChecked(b);
        }
    });
    return checkBox;
}

// Appends one group to the card: a section title plus a grid of 4 checkboxes per row
void appendColumnSection(QVBoxLayout *layout,
                         DTK_CORE_NAMESPACE::DSettingsGroup *group,
                         int sectionIndex,
                         QWidget *parent)
{
    auto *title = new QLabel(columnSectionTitle(sectionIndex), parent);
    title->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    layout->addWidget(title);

    auto *grid = new QGridLayout();
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(20);
    grid->setVerticalSpacing(10);
    const QList<QPointer<DTK_CORE_NAMESPACE::DSettingsOption>> &options = group->childOptions();
    for (int idx = 0; idx < options.size(); ++idx) {
        auto *check = createColumnCheckBox(options[idx].data(), parent);
        grid->addWidget(check, idx / kColumnDisplayColumnCount, idx % kColumnDisplayColumnCount);
    }
    for (int c = 0; c < kColumnDisplayColumnCount; ++c) {
        grid->setColumnStretch(c, 1);
        // The DTK settings content column (content.cpp) uses setAlignment(Qt::AlignLeft) and
        // children only take their sizeHint without stretching: declare a minimum width per
        // column so the card sizeHint itself spans 4 columns (4x110 + 3x20 spacing = 500,
        // as wide as the settings content area), otherwise the grid gets squeezed into two
        // columns, the row count doubles, and the card grows too tall.
        grid->setColumnMinimumWidth(c, 110);
    }
    layout->addLayout(grid);
}

// Creates the card that hosts the checkbox grid (holding multiple groups)
QWidget *createColumnDisplayCard()
{
    QWidget *widget = new QWidget();
    // The DTK settings content column uses setAlignment(Qt::AlignLeft) and children do not
    // stretch to the available width; horizontal Expanding must be declared explicitly,
    // otherwise the card stays sizeHint-wide and the 4 columns per row get squeezed
    widget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(6, 8, 6, 8);
    layout->setSpacing(8);
    return widget;
}
}  // namespace

QPair<QWidget *, QWidget *> SystemProtectionSetting::createColumnDisplayCheckHandle(QObject *obj)
{
    qCDebug(app) << "createColumnDisplayCheckHandle";
    auto option = qobject_cast<DTK_CORE_NAMESPACE::DSettingsOption *>(obj);
    if (option == nullptr) {
        return qMakePair(nullptr, nullptr);
    }

    // The three column sub-groups (processes/services/users_columns) share a single DTK
    // settings card: each sub-group renders its section title QLabel plus a grid of 4
    // checkboxes per row. To keep the option keys (setting.<xx>_columns.<col_N>, which
    // config persistence and table syncing depend on) unchanged, the settings.json
    // sub-group layout stays as is: the services/users sub-groups and all but the first
    // column option are marked "hide": true in json, DTK skips them while rendering, and
    // all checkboxes are built by the handle of the first option (proc_col_0).
    auto *settings = instance()->getDSettingPointor();
    QPointer<DTK_CORE_NAMESPACE::DSettingsGroup> topGroup =
            settings != nullptr ? settings->group(option->key().section('.', 0, 0))
                                : QPointer<DTK_CORE_NAMESPACE::DSettingsGroup>();
    if (topGroup == nullptr) {
        return qMakePair(nullptr, nullptr);
    }

    QList<QPointer<DTK_CORE_NAMESPACE::DSettingsGroup>> colGroups;
    for (auto &group : topGroup->childGroups()) {
        if (group && group->key().endsWith("_columns")) {
            colGroups.append(group);
        }
    }
    if (colGroups.isEmpty()) {
        return qMakePair(nullptr, nullptr);
    }

    // Locate which *_columns group the current option belongs to, and whether it is that
    // group's first option.
    // The group count is bounded by the section title array length; anything beyond does not
    // render (guards against adding groups in settings.json).
    const int groupCount = qMin(colGroups.size(), kColumnDisplaySectionCount);
    int ownerSection = -1;
    for (int i = 0; i < groupCount; ++i) {
        if (colGroups.at(i) && colGroups.at(i)->childOptions().value(0) == option) {
            ownerSection = i;
            break;
        }
    }
    if (ownerSection < 0) {
        // Not a group's first option (already marked "hide": true in json, DTK does not
        // render it): no row widget is created
        return qMakePair(nullptr, nullptr);
    }

    if (ownerSection > 0) {
        // Fallback: if a DTK version does not honor the group-level "hide", the services/users
        // groups would each render one row; let that group render its own section instead, to
        // avoid 19 empty rows
        qCWarning(app) << "column display group" << colGroups.at(ownerSection)->key()
                       << "was not skipped by DTK, rendering standalone card";
        QWidget *standalone = createColumnDisplayCard();
        auto *standaloneLayout = static_cast<QVBoxLayout *>(standalone->layout());
        appendColumnSection(standaloneLayout, colGroups.at(ownerSection).data(), ownerSection, standalone);
        standaloneLayout->addStretch(1);
        return qMakePair(nullptr, standalone);
    }

    // Carrier option: builds the whole card's checkbox grid (three section titles + 4
    // checkboxes per row)
    QWidget *widget = createColumnDisplayCard();
    auto *layout = static_cast<QVBoxLayout *>(widget->layout());
    for (int i = 0; i < groupCount; ++i) {
        appendColumnSection(layout, colGroups.at(i).data(), i, widget);
        if (i + 1 < groupCount) {
            layout->addSpacing(12);
        }
    }
    layout->addStretch(1);

    // The title comes from the section QLabel inside the card; return an empty label on the
    // left to avoid a duplicate title
    return qMakePair(nullptr, widget);
}

QPair<QWidget *, QWidget *> SystemProtectionSetting::createProtectionSwitchHandle(QObject *obj)
{
    qCDebug(app) << "createProtectionSwitchHandle";
    auto option = qobject_cast<DTK_CORE_NAMESPACE::DSettingsOption *>(obj);

    // 构建自定义Item
    QWidget *widget = new QWidget();
    QHBoxLayout *layout = new QHBoxLayout(widget);
    DLabel *label = new DLabel(widget);
    // 设置提示语为DTK提示语颜色
    label->setForegroundRole(DPalette::ColorType::TextTips);
    // 设置提示语字体大小，比系统标准字体小1.5号
    changeWidgetFontSizeByDiffWithSystem(label, ToolTipFontSizeDiff);
    // 设置提示语文本
    label->setText(tr("(Modifiable)"));
    layout->addWidget(label);
    layout->addStretch();

    DSwitchButton *button = new DSwitchButton(widget);
    layout->addWidget(button);
    widget->setLayout(layout);

    // 获取初始值
    button->setChecked(option->value().toBool());

    QPair<QWidget *, QWidget *> optionWidget = DSettingsWidgetFactory::createStandardItem(QByteArray(), option, widget);
    // Item操作修改Setting值
    option->connect(button, &DSwitchButton::clicked, option, [=](bool checked) {
        qCDebug(app) << "Protection switch changed to:" << checked;
        if (checked != option->value().toBool()) {
            option->setValue(checked);
        }
    });

    // 用于恢复默认时，Item的数据更新
    button->connect(option, &DSettingsOption::valueChanged, button, [=]() {
        qCDebug(app) << "Protection switch value changed, updating button state";
        if (option->value().toBool() != button->isChecked()) {
            button->setChecked(option->value().toBool());
        }
    });

    if (widget != nullptr)
        widget->deleteLater();
    return optionWidget;
}

QPair<QWidget *, QWidget *> SystemProtectionSetting::createRememberLayoutSwitchHandle(QObject *obj)
{
    qCDebug(app) << "createRememberLayoutSwitchHandle";
    auto option = qobject_cast<DTK_CORE_NAMESPACE::DSettingsOption *>(obj);

    DSwitchButton *button = new DSwitchButton();
    button->setChecked(option->value().toBool());

    QPair<QWidget *, QWidget *> optionWidget = DSettingsWidgetFactory::createStandardItem(QByteArray(), option, button);

    // Item操作修改Setting值
    option->connect(button, &DSwitchButton::clicked, option, [=](bool checked) {
        qCDebug(app) << "Remember layout switch changed to:" << checked;
        if (checked != option->value().toBool()) {
            option->setValue(checked);
        }
    });

    // 用于恢复默认时，Item的数据更新
    button->connect(option, &DSettingsOption::valueChanged, button, [=]() {
        qCDebug(app) << "Remember layout switch value changed, updating button state";
        if (option->value().toBool() != button->isChecked()) {
            button->setChecked(option->value().toBool());
        }
    });

    return optionWidget;
}

void SystemProtectionSetting::setLastValidAlarm(DLineEdit *lineEdit, DTK_CORE_NAMESPACE::DSettingsOption *option, int maxValue, int minValue, int num)
{
    qCDebug(app) << "setLastValidAlarm";
    if (num >= minValue && num <= maxValue) {
        qCDebug(app) << "setLastValidAlarm, num:" << num;
        lineEdit->setText(QString::number(num));
        option->setValue(num);
    } else {
        qCDebug(app) << "setLastValidAlarm, num is invalid, num:" << num;
        //用上次的合法值设置
        if (option->key() == AlarmCpuUsageOptionName)
            lineEdit->setText(QString::number(m_lastValidCPUValue));
        else if (option->key() == AlarmMemUsageOptionName)
            lineEdit->setText(QString::number(m_lastValidMemoryValue));
        else if (option->key() == AlarmIntervalOptionName)
            lineEdit->setText(QString::number(m_lastValidInternalValue));
        else if (option->key() == AlarmGpuUsageOptionName)
            lineEdit->setText(QString::number(m_lastValidGpuValue));
        else if (option->key() == AlarmNpuUsageOptionName)
            lineEdit->setText(QString::number(m_lastValidNpuValue));
        else if (option->key() == AlarmTemperatureOptionName)
            lineEdit->setText(QString::number(m_lastValidTempValue));
    }
}

void SystemProtectionSetting::lineEditChanged(bool focus, DLineEdit *edit, DSettingsOption *option, int maxValue, int minValue)
{
    QString key = option->key();
    qCDebug(app) << "Line edit changed for option:" << key << "focus:" << focus;
    if (focus == false && edit->lineEdit()->selectedText().isEmpty()) {
        qCDebug(app) << "Line edit changed for option:" << key << "focus:" << focus << "text:" << edit->text();
        if (edit->text().isEmpty() || edit->text().toInt() < minValue || edit->text().toInt() > maxValue) {
            qCWarning(app) << "Invalid input value:" << edit->text() << "for option:" << key;
            //如果上次设置值合法，当前输入值不合法，显示上次输入的合法值
            if (key == AlarmCpuUsageOptionName)
                setLastValidAlarm(edit, option, maxValue, minValue, m_lastValidCPUValue);
            else if (key == AlarmMemUsageOptionName)
                setLastValidAlarm(edit, option, maxValue, minValue, m_lastValidMemoryValue);
            else if (key == AlarmIntervalOptionName)
                setLastValidAlarm(edit, option, maxValue, minValue, m_lastValidInternalValue);
            else if (key == AlarmGpuUsageOptionName)
                setLastValidAlarm(edit, option, maxValue, minValue, m_lastValidGpuValue);
            else if (key == AlarmNpuUsageOptionName)
                setLastValidAlarm(edit, option, maxValue, minValue, m_lastValidNpuValue);
            else if (key == AlarmTemperatureOptionName)
                setLastValidAlarm(edit, option, maxValue, minValue, m_lastValidTempValue);
        }
        //当前输入合法
        if (key == AlarmCpuUsageOptionName) {
            m_lastValidCPUValue = edit->text().toInt();
            option->setValue(m_lastValidCPUValue);
        } else if (key == AlarmMemUsageOptionName) {
            m_lastValidMemoryValue = edit->text().toInt();
            option->setValue(m_lastValidMemoryValue);
        } else if (key == AlarmIntervalOptionName) {
            m_lastValidInternalValue = edit->text().toInt();
            option->setValue(m_lastValidInternalValue);
        } else if (key == AlarmGpuUsageOptionName) {
            m_lastValidGpuValue = edit->text().toInt();
            option->setValue(m_lastValidGpuValue);
        } else if (key == AlarmNpuUsageOptionName) {
            m_lastValidNpuValue = edit->text().toInt();
            option->setValue(m_lastValidNpuValue);
        } else if (key == AlarmTemperatureOptionName) {
            m_lastValidTempValue = edit->text().toInt();
            option->setValue(m_lastValidTempValue);
        }
    }
}

QPair<QWidget *, QWidget *> SystemProtectionSetting::createAlarmUsgaeSettingHandle(QObject *obj)
{
    qCDebug(app) << "createAlarmUsgaeSettingHandle";
    auto option = qobject_cast<DTK_CORE_NAMESPACE::DSettingsOption *>(obj);

    // 根据 option key 动态确定范围
    // CPU/Memory: 30-100, GPU/NPU: 0-100, Temperature: 0-150
    int minValue = 0;
    int maxValue = 100;
    QString key = option->key();
    if (key == AlarmCpuUsageOptionName || key == AlarmMemUsageOptionName) {
        minValue = 30;
        maxValue = 100;
    } else if (key == AlarmGpuUsageOptionName || key == AlarmNpuUsageOptionName) {
        minValue = 0;
        maxValue = 100;
    } else if (key == AlarmTemperatureOptionName) {
        minValue = 0;
        maxValue = 150;
    }

    // 构建自定义Item
    const int lineEditWidth = 60;
    const int lineEditHeight = 36;
    const int labelWidth = 300;
    const int widgetSpace = 15;

    QWidget *widget = new QWidget;
    QHBoxLayout *layout = new QHBoxLayout(widget);
    // 构建编辑框
    DLineEdit *edit = new DLineEdit(widget);
    edit->setObjectName("AlarmUsageThresholdEdit");
    edit->setAccessibleName("AlarmUsageThresholdEdit");
    edit->setFixedSize(lineEditWidth, lineEditHeight);
    edit->setClearButtonEnabled(false);
    // 为编辑框设置数字输入限制
    QIntValidator *validator = new QIntValidator(edit);
    validator->setRange(minValue, maxValue);
    edit->lineEdit()->setValidator(validator);

    // 构建提示语
    DLabel *label = new DLabel(widget);
    // 设置提示语字体大小，比系统标准字体小1.5号
    changeWidgetFontSizeByDiffWithSystem(label, ToolTipFontSizeDiff);
    // 设置提示语为DTK提示语颜色
    label->setForegroundRole(DPalette::ColorType::TextTips);

    // 设置提示语文本
    label->setText(QString(tr("Range: %1-%2")).arg(minValue).arg(maxValue));
    label->setFixedWidth(labelWidth);

    // 构建布局
    layout->addWidget(edit);
    layout->addSpacing(widgetSpace);
    layout->addWidget(label);
    layout->addStretch();
    widget->setLayout(layout);

    // 获取初始值
    edit->setText(option->value().toString());
    // 获取初始值时同步更新静态变量
    if (key == AlarmCpuUsageOptionName)
        m_lastValidCPUValue = option->value().toInt();
    else if (key == AlarmMemUsageOptionName)
        m_lastValidMemoryValue = option->value().toInt();
    else if (key == AlarmGpuUsageOptionName)
        m_lastValidGpuValue = option->value().toInt();
    else if (key == AlarmNpuUsageOptionName)
        m_lastValidNpuValue = option->value().toInt();
    else if (key == AlarmTemperatureOptionName)
        m_lastValidTempValue = option->value().toInt();

    // 修改Item同步修改Setting数据
    option->connect(edit, &DLineEdit::focusChanged, option, [=](bool onFocus) {
        lineEditChanged(onFocus, edit, option, maxValue, minValue);
    });

    option->connect(edit, &DLineEdit::textChanged, option, [=]() {
        QString text = edit->text();
        int number = text.toInt();
        edit->setText(QString::number(number));
    });

    option->connect(edit, &DLineEdit::returnPressed, option, [=]() {
        lineEditChanged(false, edit, option, maxValue, minValue);
    });

    // 用于恢复默认时，Item的数据更新
    edit->connect(option, &DSettingsOption::valueChanged, edit, [=]() {
        if (option->value().toInt() != edit->text().toInt()) {
            edit->setText(option->value().toString());
            // 恢复默认时，需要更新默认设置值
            if (key == AlarmCpuUsageOptionName)
                m_lastValidCPUValue = option->value().toInt();
            else if (key == AlarmMemUsageOptionName)
                m_lastValidMemoryValue = option->value().toInt();
            else if (key == AlarmGpuUsageOptionName)
                m_lastValidGpuValue = option->value().toInt();
            else if (key == AlarmNpuUsageOptionName)
                m_lastValidNpuValue = option->value().toInt();
            else if (key == AlarmTemperatureOptionName)
                m_lastValidTempValue = option->value().toInt();
        }
    });

    QPair<QWidget *, QWidget *> optionWidget = DSettingsWidgetFactory::createStandardItem(QByteArray(), option, widget);
    QWidget *leftWidget = optionWidget.first;

    // 获取setting指针
    auto settingPtr = SystemProtectionSetting::instance()->getDSettingPointor();
    if (settingPtr != nullptr) {
        // 初始当前监控开关状态
        QVariant swtich_value = settingPtr->getOption(AlarmStatusOptionName);
        // 初始控件的disable状态
        widget->setDisabled(!swtich_value.toBool());
        // 连接监控开关变化信号
        widget->connect(settingPtr, &DSettings::valueChanged, widget, [=](const QString &key, const QVariant &value) {
            if (key == AlarmStatusOptionName) {
                widget->setDisabled(!value.toBool());
            }
        });

        if (leftWidget != nullptr) {
            // 初始控件的disable状态
            leftWidget->setDisabled(!swtich_value.toBool());
            // 连接监控开关变化信号
            leftWidget->connect(settingPtr, &DSettings::valueChanged, leftWidget, [=](const QString &key, const QVariant &value) {
                if (key == AlarmStatusOptionName) {
                    leftWidget->setDisabled(!value.toBool());
                }
            });
        }
    }

    if (widget != nullptr)
        widget->deleteLater();
    return optionWidget;
}

QPair<QWidget *, QWidget *> SystemProtectionSetting::createAlarmIntervalSettingHandle(QObject *obj)
{
    qCDebug(app) << "createAlarmIntervalSettingHandle";
    auto option = qobject_cast<DTK_CORE_NAMESPACE::DSettingsOption *>(obj);

    // 构建自定义Item
    const int lineEditWidth = 60;
    const int lineEditHeight = 36;
    const int labelWidth = 300;
    const int widgetSpace = 15;

    QWidget *widget = new QWidget;
    QHBoxLayout *layout = new QHBoxLayout(widget);
    // 构建编辑框//
    DLineEdit *edit = new DLineEdit(widget);
    edit->setFixedSize(lineEditWidth, lineEditHeight);
    edit->setClearButtonEnabled(false);
    // 为编辑框设置数字输入限制
    QIntValidator *validator = new QIntValidator(edit);
    validator->setRange(1, 60);
    edit->lineEdit()->setValidator(validator);

    // 构建提示语
    DLabel *label = new DLabel(widget);
    // 设置提示语为DTK提示语颜色
    label->setForegroundRole(DPalette::ColorType::TextTips);
    // 设置提示语字体大小，比系统标准字体小1.5号
    changeWidgetFontSizeByDiffWithSystem(label, ToolTipFontSizeDiff);

    // 设置提示语文本
    label->setText(QString(tr("Range: %1-%2")).arg(5).arg(60));
    label->setFixedWidth(labelWidth);

    // 构建布局
    layout->addWidget(edit);
    layout->addSpacing(widgetSpace);
    layout->addWidget(label);
    layout->addStretch();
    widget->setLayout(layout);

    // 设定Item初始值//
    edit->setText(option->value().toString());

    // 获取初始值时同步更新静态变量
    m_lastValidInternalValue = option->value().toInt();
    // 修改Item同步修改Setting数据
    option->connect(edit, &DLineEdit::focusChanged, option, [=](bool onFocus) {
        lineEditChanged(onFocus, edit, option, 60, 5);
    });

    option->connect(edit, &DLineEdit::textChanged, option, [=]() {
        QString text = edit->text();
        int number = text.toInt();
        edit->setText(QString::number(number));
    });

    option->connect(edit, &DLineEdit::returnPressed, option, [=]() {
        lineEditChanged(false, edit, option, 60, 5);
    });

    // 用于恢复默认时，Item的数据更新
    edit->connect(option, &DSettingsOption::valueChanged, edit, [=]() {
        if (option->value().toInt() != edit->text().toInt()) {
            edit->setText(option->value().toString());
            if (option->key() == AlarmIntervalOptionName)
                m_lastValidInternalValue = option->value().toInt();
        }
    });

    QPair<QWidget *, QWidget *> optionWidget = DSettingsWidgetFactory::createStandardItem(QByteArray(), option, widget);
    QWidget *leftWidget = optionWidget.first;

    // 获取setting指针
    auto settingPtr = SystemProtectionSetting::instance()->getDSettingPointor();
    if (settingPtr != nullptr) {
        // 初始当前监控开关状态
        QVariant swtich_value = settingPtr->getOption(AlarmStatusOptionName);
        // 初始控件的disable状态
        widget->setDisabled(!swtich_value.toBool());
        // 连接监控开关变化信号
        widget->connect(settingPtr, &DSettings::valueChanged, widget, [=](const QString &key, const QVariant &value) {
            if (key == AlarmStatusOptionName) {
                widget->setDisabled(!value.toBool());
            }
        });

        if (leftWidget != nullptr) {
            // 初始控件的disable状态
            leftWidget->setDisabled(!swtich_value.toBool());
            // 连接监控开关变化信号
            leftWidget->connect(settingPtr, &DSettings::valueChanged, leftWidget, [=](const QString &key, const QVariant &value) {
                if (key == AlarmStatusOptionName) {
                    leftWidget->setDisabled(!value.toBool());
                }
            });
        }
    }

    if (widget != nullptr)
        widget->deleteLater();
    return optionWidget;
}

QPair<QWidget *, QWidget *> SystemProtectionSetting::createMonitorDurationComboHandle(QObject *obj)
{
    qCDebug(app) << "createMonitorDurationComboHandle";
    auto option = qobject_cast<DTK_CORE_NAMESPACE::DSettingsOption *>(obj);

    QWidget *widget = new QWidget;
    QHBoxLayout *layout = new QHBoxLayout(widget);

    QComboBox *combo = new QComboBox(widget);
    combo->setObjectName("MonitorDurationCombo");
    combo->setAccessibleName("MonitorDurationCombo");
    // 与采样频率下拉框统一宽度：QComboBox 默认按当前项内容收缩，译文长短
    // 不一时两行下拉框宽窄不一，且译文较长时（如未翻译的 "1 second"）
    // 会被截断。固定宽度取最长译项（"60 minutes" + 下拉箭头）的富余值。
    combo->setFixedWidth(kMonitorComboFixedWidth);

    // 值为秒数: 1分钟=60, 5分钟=300, 15分钟=900, 30分钟=1800, 60分钟=3600
    struct DurationEntry { const char *label; int value; };
    static const DurationEntry entries[] = {
        { QT_TRANSLATE_NOOP("QObject", "1 minute"), 60 },
        { QT_TRANSLATE_NOOP("QObject", "5 minutes"), 300 },
        { QT_TRANSLATE_NOOP("QObject", "15 minutes"), 900 },
        { QT_TRANSLATE_NOOP("QObject", "30 minutes"), 1800 },
        { QT_TRANSLATE_NOOP("QObject", "60 minutes"), 3600 },
    };
    for (const auto &e : entries) {
        combo->addItem(QObject::tr(e.label), e.value);
    }

    // 设置初始值
    int defaultValue = option->value().toInt();
    int idx = combo->findData(defaultValue);
    if (idx >= 0) {
        combo->setCurrentIndex(idx);
    }

    layout->addWidget(combo);
    layout->addStretch();
    widget->setLayout(layout);

    QPair<QWidget *, QWidget *> optionWidget = DSettingsWidgetFactory::createStandardItem(QByteArray(), option, widget);

    // combo 变化时更新 option 值
    option->connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), option, [combo, option](int index) {
        int val = combo->itemData(index).toInt();
        if (val != option->value().toInt()) {
            option->setValue(val);
        }
    });

    // 恢复默认时更新 combo
    combo->connect(option, &DSettingsOption::valueChanged, combo, [combo, option]() {
        int val = option->value().toInt();
        int idx = combo->findData(val);
        if (idx >= 0 && idx != combo->currentIndex()) {
            combo->setCurrentIndex(idx);
        }
    });

    if (widget != nullptr)
        widget->deleteLater();
    return optionWidget;
}

QPair<QWidget *, QWidget *> SystemProtectionSetting::createSampleIntervalComboHandle(QObject *obj)
{
    qCDebug(app) << "createSampleIntervalComboHandle";
    auto option = qobject_cast<DTK_CORE_NAMESPACE::DSettingsOption *>(obj);

    QWidget *widget = new QWidget;
    QHBoxLayout *layout = new QHBoxLayout(widget);

    QComboBox *combo = new QComboBox(widget);
    combo->setObjectName("SampleIntervalCombo");
    combo->setAccessibleName("SampleIntervalCombo");
    // 与监控时长下拉框统一宽度，避免译文较长时内容被截断（见上方注释）
    combo->setFixedWidth(kMonitorComboFixedWidth);

    // 值为秒数: 1秒, 2秒, 5秒
    struct IntervalEntry { const char *label; int value; };
    static const IntervalEntry entries[] = {
        { QT_TRANSLATE_NOOP("QObject", "1 second"), 1 },
        { QT_TRANSLATE_NOOP("QObject", "2 seconds"), 2 },
        { QT_TRANSLATE_NOOP("QObject", "5 seconds"), 5 },
    };
    for (const auto &e : entries) {
        combo->addItem(QObject::tr(e.label), e.value);
    }

    // 设置初始值
    int defaultValue = option->value().toInt();
    int idx = combo->findData(defaultValue);
    if (idx >= 0) {
        combo->setCurrentIndex(idx);
    }

    layout->addWidget(combo);
    layout->addStretch();
    widget->setLayout(layout);

    QPair<QWidget *, QWidget *> optionWidget = DSettingsWidgetFactory::createStandardItem(QByteArray(), option, widget);

    // combo 变化时更新 option 值
    option->connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), option, [combo, option](int index) {
        int val = combo->itemData(index).toInt();
        if (val != option->value().toInt()) {
            option->setValue(val);
        }
    });

    // 恢复默认时更新 combo
    combo->connect(option, &DSettingsOption::valueChanged, combo, [combo, option]() {
        int val = option->value().toInt();
        int idx = combo->findData(val);
        if (idx >= 0 && idx != combo->currentIndex()) {
            combo->setCurrentIndex(idx);
        }
    });

    if (widget != nullptr)
        widget->deleteLater();
    return optionWidget;
}

void SystemProtectionSetting::onMessgaeSetting(QVariant value)
{
    qCDebug(app) << "onMessgaeSetting";
    Q_UNUSED(value);
    QString genericName;
    QFile desktopFile("/usr/share/applications/deepin-system-monitor.desktop");

    // 解析desktop文件，获取当前 GenericName
    if (desktopFile.exists() && desktopFile.open(QFile::ReadOnly)) {
        qCDebug(app) << "desktopFile exists";
        QLocale locale;
        QString searchString;
        searchString = QString("GenericName[%1]").arg(locale.name());

        while (desktopFile.atEnd() == false) {
            QString line = desktopFile.readLine();
            if (line.left(searchString.size()) == searchString) {
                genericName = line.mid(searchString.size() + 1);
                genericName = genericName.trimmed();
                break;
            }
        }
        desktopFile.close();
    }

    if (genericName.isEmpty() == false) {
        qCDebug(app) << "Found generic name:" << genericName << "opening specific notification page";
        // 跳转到设置页并指定Item
        QDBusMessage showDDEControlCenterPage = QDBusMessage::createMethodCall(common::systemInfo().ControlCenterService,
                                                                               common::systemInfo().ControlCenterPath,
                                                                               common::systemInfo().ControlCenterInterface,
                                                                               "ShowPage");
        QList<QVariant> args;
        if (!common::systemInfo().isOldVersion()) {
            args << QString("notification/%1").arg(genericName);
        } else {
            args.append("notification");
            args.append(genericName);
        }

        showDDEControlCenterPage.setArguments(args);

        QDBusMessage replyMsg = QDBusConnection::sessionBus().call(showDDEControlCenterPage);

        if (replyMsg.type() == QDBusMessage::ErrorMessage) {
            qCWarning(app) << "Failed to call DDE control center DBus method, error name:" 
                       << replyMsg.errorName() << "error message:" << replyMsg.errorMessage();
            // 尝试使用通用页面
            QList<QVariant> nargs;
            nargs << QString("notification");
            showDDEControlCenterPage.setArguments(nargs);
            replyMsg = QDBusConnection::sessionBus().call(showDDEControlCenterPage);
            if (replyMsg.type() == QDBusMessage::ErrorMessage) {
                qCWarning(app) << "Finally failed to call DDE control center DBus method, error name:" 
                            << replyMsg.errorName() << "error message:" << replyMsg.errorMessage();
            }
        }

    } else {
        qCDebug(app) << "No generic name found, opening general notification page";
        // 跳转到设置页
        QDBusMessage showDDEControlCenter;
        if (!common::systemInfo().isOldVersion()) {
            showDDEControlCenter = QDBusMessage::createMethodCall(common::systemInfo().ControlCenterService,
                                                                  common::systemInfo().ControlCenterPath,
                                                                  common::systemInfo().ControlCenterInterface,
                                                                  "ShowPage");
        } else {
            showDDEControlCenter = QDBusMessage::createMethodCall("com.deepin.dde.ControlCenter",
                                                                  "/com/deepin/dde/ControlCenter",
                                                                  "com.deepin.dde.ControlCenter",
                                                                  "ShowModule");
        }

        QList<QVariant> args;
        args << "notification";
        showDDEControlCenter.setArguments(args);

        QDBusMessage replyMsg = QDBusConnection::sessionBus().call(showDDEControlCenter);

        if (replyMsg.type() == QDBusMessage::ErrorMessage) {
            qCWarning(app) << "Failed to call DDE control center DBus method, error name:" 
                       << replyMsg.errorName() << "error message:" << replyMsg.errorMessage();
        }
    }
}

void SystemProtectionSetting::onSettingItemChanged(const QString &key, const QVariant &value)
{
    qCDebug(app) << "Setting item changed - key:" << key << "value:" << value;

    // List display (column visibility) options only affect table column display and do not
    // need to notify the daemon.
    // An earlier implementation fell into the else branch and flushed one "Unknown setting
    // key" warning per action (24 column options × every action); ignore them silently here.
    if (key.contains(QStringLiteral("_columns."))) {
        return;
    }

    // 监控设置和 GPU/NPU/温度阈值设置项仅持久化，不通知守护进程
    // （数据采集与告警联动本期不实施）
    if (key == MonitorDurationOptionName) {
        // 计算最大数据点数 = 监控时长(秒) / 采样频率(秒)
        int duration = value.toInt();
        QVariant intervalVar = mDsettings->getOption(SampleIntervalOptionName);
        int interval = intervalVar.isValid() ? intervalVar.toInt() : 1;
        if (interval < 1) interval = 1;
        int maxDataCount = duration / interval;
        qCDebug(app) << "Monitor duration changed, maxDataCount =" << maxDataCount;
        emit maxDataCountChanged(maxDataCount);
        return;
    }
    if (key == SampleIntervalOptionName) {
        // 采样频率变更：通知 SystemMonitor 更新定时器间隔
        int interval = value.toInt();
        qCDebug(app) << "Sample interval changed to" << interval << "seconds";
        // 通过 QueuedConnection 在 SystemMonitor 所在线程执行
        // 测试环境可能未创建 SystemMonitorThread，需 null 检查
        auto *tm = common::core::ThreadManager::instance();
        auto *smThread = tm->thread<core::system::SystemMonitorThread>(common::core::BaseThread::kSystemMonitorThread);
        if (smThread && smThread->systemMonitorInstance()) {
            QMetaObject::invokeMethod(smThread->systemMonitorInstance(), "setSampleInterval",
                                      Qt::QueuedConnection, Q_ARG(int, interval));
        }
        // 同时更新最大数据点数
        QVariant durationVar = mDsettings->getOption(MonitorDurationOptionName);
        int duration = durationVar.isValid() ? durationVar.toInt() : 60;
        int maxDataCount = duration / interval;
        emit maxDataCountChanged(maxDataCount);
        return;
    }
    if (key == RememberLayoutOptionName) {
        // 记忆布局开关仅持久化，不触发信号或 DBus 调用
        qCDebug(app) << "Remember layout switch changed (persist only):" << value.toBool();
        return;
    }
    if (key == AlarmGpuUsageOptionName || key == AlarmNpuUsageOptionName || key == AlarmTemperatureOptionName) {
        // GPU/NPU/温度阈值设置项仅持久化，不通知守护进程（数据采集本期不实施）
        qCDebug(app) << "Threshold setting changed (persist only):" << key << value;
        return;
    }

    // 使用QProcess执行dbus操作， 此操作是为了通知daemon进程，监测功能设置数据更改
    // 在执行 DSettingsDialog "恢复默认"按钮操作时，QDBusInterFace QDBusConnection 等操作会发生调用错误
    // 错误提示 org.freedesktop.DBus.Error.UnknownMethod
    // 采用QProcess执行dbus操作，不会发生此项报错，dbus调用正常

    //QString cmd("qdbus org.deepin.SystemMonitorDaemon /org/deepin/SystemMonitorDaemon org.deepin.SystemMonitorDaemon.");
    //qdbus 改为gdbus
    QString program = "gdbus";
    QStringList arguments;
    arguments << "call" << "-e" << "-d" << "org.deepin.SystemMonitorDaemon" 
              << "-o" << "/org/deepin/SystemMonitorDaemon" 
              << "-m" << "org.deepin.SystemMonitorDaemon.";

    // 根据不同的key添加对应的方法名和参数
    if (key == AlarmStatusOptionName) {
        arguments.last().append("setSystemProtectionStatus");
        arguments << value.toString();
        // 报警总开关变化时联动详情页阈值参考线显示/隐藏
        emit thresholdVisibleChanged(value.toBool());
    } else if (key == AlarmCpuUsageOptionName) {
        arguments.last().append("setAlarmUsageOfCpu"); 
        arguments << value.toString();
        emit thresholdValueChanged(value.toInt());
    } else if (key == AlarmMemUsageOptionName) {
        arguments.last().append("setAlarmUsageOfMemory");
        arguments << value.toString();
        emit thresholdValueChanged(value.toInt());
    } else if (key == AlarmIntervalOptionName) {
        arguments.last().append("setAlarmMsgInterval");
        arguments << value.toString();
    } else if (key == AlarmLastTimeOptionName) {
        arguments.last().append("setAlarmLastTimeInterval");
        arguments << value.toString();
    } else {
        qCWarning(app) << "Unknown setting key:" << key;
        return;
    }

    QTimer::singleShot(100, this, [=]() {
        qCDebug(app) << "Executing DBus command:" << program << arguments;
        QProcess process;
        process.start(program, arguments);
        process.waitForFinished(5000);
    });
}

DSettings *SystemProtectionSetting::getDSettingPointor()
{
    // qCDebug(app) << "getDSettingPointor";
    return mDsettings;
}

void SystemProtectionSetting::regularNumber(DLineEdit *lineEdit)
{
    qCDebug(app) << "regularNumber";
    // 失去焦点时
    connect(lineEdit, &DLineEdit::focusChanged, SystemProtectionSetting::instance(), [=]() {
        if (lineEdit) {
            QString text = lineEdit->text();
            int number = text.toInt();
            lineEdit->setText(QString::number(number));
        }
    });

    // 回车按下时
    connect(lineEdit, &DLineEdit::returnPressed, SystemProtectionSetting::instance(), [=]() {
        if (lineEdit) {
            QString text = lineEdit->text();
            int number = text.toInt();
            lineEdit->setText(QString::number(number));
        }
    });
}

void SystemProtectionSetting::onUpdateNewBackend()
{
    qCDebug(app) << "onUpdateNewBackend";
    // 创建新的数据后端，应对可能的设置数据变化
    QString strConfigPath = QString("%1/%2/%3/protection.conf")
                                    .arg(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation))
                                    .arg(qApp->organizationName())
                                    .arg(qApp->applicationName());

    qCDebug(app) << "Using config path:" << strConfigPath;
    Dtk::Core::QSettingBackend *newBackend = new QSettingBackend(strConfigPath);
    // 为DSetting更新数据后端
    mDsettings->setBackend(newBackend);
    mDsettings->sync();

    // 销毁原来的数据后端
    if (mBackend != nullptr) {
        mBackend->deleteLater();
    }

    // 记录新的数据后端指针
    mBackend = newBackend;
}
