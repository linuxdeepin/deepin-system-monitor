// Copyright (C) 2011 - 2026 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2022 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "toolbar.h"

#include "application.h"
#include "main_window.h"
#include "common/common.h"
#include "common/perf.h"
#include "ddlog.h"

#include <DButtonBox>
#include <DSearchEdit>
#include <DPushButton>
#include <DMenu>

#include <QDebug>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QTimer>

#define MAX_TEXT_LEN 200

using namespace common;
using namespace common::init;

// constructor
Toolbar::Toolbar(QWidget *parent)
    : DWidget(parent)
{
    qCDebug(app) << "Toolbar constructor";
    // install event filter for toolbar
    installEventFilter(this);

    // toolbar layout
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    // tab button group
    m_switchFuncTabBtnGrp = new CustomButtonBox(this);
    m_switchFuncTabBtnGrp->setObjectName("SwitchFuncTabBtnGrp");
    m_switchFuncTabBtnGrp->setAccessibleName("SwitchFuncTabBtnGrp");
    m_switchFuncTabBtnGrp->setFixedWidth(320);
    // process tab button instance
    m_procBtn = new DButtonBoxButton(
        DApplication::translate("Title.Bar.Switch", "Processes"), m_switchFuncTabBtnGrp);
    m_procBtn->setObjectName("ProcBtn");
    m_procBtn->setAccessibleName("ProcBtn");
    m_procBtn->setCheckable(true);
    m_procBtn->setChecked(true);
    m_procBtn->setFocusPolicy(Qt::TabFocus);

    DFontSizeManager::instance()->bind(m_procBtn, DFontSizeManager::T7, QFont::Medium);
    // performance monitor tab button instance
    m_perfMonitorBtn = new DButtonBoxButton(
        DApplication::translate("Title.Bar.Switch", "Performance"), m_switchFuncTabBtnGrp);
    m_perfMonitorBtn->setObjectName("PerfMonitorBtn");
    m_perfMonitorBtn->setAccessibleName("PerfMonitorBtn");
    m_perfMonitorBtn->setCheckable(true);
    m_perfMonitorBtn->setFocusPolicy(Qt::TabFocus);

    DFontSizeManager::instance()->bind(m_perfMonitorBtn, DFontSizeManager::T7, QFont::Medium);
    // service tab button instance
    m_svcBtn = new DButtonBoxButton(
        DApplication::translate("Title.Bar.Switch", "Services"), m_switchFuncTabBtnGrp);
    m_svcBtn->setObjectName("SvcBtn");
    m_svcBtn->setAccessibleName("SvcBtn");
    m_svcBtn->setCheckable(true);
    m_svcBtn->setFocusPolicy(Qt::TabFocus);

    DFontSizeManager::instance()->bind(m_svcBtn, DFontSizeManager::T7, QFont::Medium);
    // user process tab button instance
    m_accountProcBtn = new DButtonBoxButton(
        DApplication::translate("Title.Bar.Switch", "Users"), m_switchFuncTabBtnGrp);
    m_accountProcBtn->setObjectName("AccountProcBtn");
    m_accountProcBtn->setAccessibleName("AccountProcBtn");
    m_accountProcBtn->setCheckable(true);
    m_accountProcBtn->setFocusPolicy(Qt::TabFocus);

    DFontSizeManager::instance()->bind(m_accountProcBtn, DFontSizeManager::T7, QFont::Medium);
    QList<DButtonBoxButton *> list;
    list << m_procBtn << m_perfMonitorBtn << m_svcBtn << m_accountProcBtn;
    m_switchFuncTabBtnGrp->setButtonList(list, true);

    // move focus to process tab button when toolbar got focus
    setFocusProxy(m_switchFuncTabBtnGrp);

    // install event filer for both tab button to handle key press event
    m_procBtn->installEventFilter(this);
    m_perfMonitorBtn->installEventFilter(this);
    m_svcBtn->installEventFilter(this);
    m_accountProcBtn->installEventFilter(this);

    // emit button clicked signal when process or service tab button toggled
    connect(m_procBtn, &DButtonBoxButton::toggled, this, [ = ](bool checked) {
        qCDebug(app) << "process tab button toggled:" << checked;
        Q_EMIT procTabButtonClicked();
    });
    connect(m_perfMonitorBtn, &DButtonBoxButton::toggled, this, [ = ](bool checked) {
        qCDebug(app) << "performance monitor tab button toggled:" << checked;
        Q_EMIT perfMonitorTabButtonClicked();
    });
    connect(m_svcBtn, &DButtonBoxButton::toggled, this, [ = ](bool checked) {
        qCDebug(app) << "service tab button toggled:" << checked;
        Q_EMIT serviceTabButtonClicked();
    });
    connect(m_accountProcBtn, &DButtonBoxButton::toggled, this, [ = ](bool checked) {
        qCDebug(app) << "account process tab button toggled:" << checked;
        Q_EMIT accountProcTabButtonClicked();
    });
    // search text editor instance
    searchEdit = new DSearchEdit(this);
    searchEdit->setObjectName("SearchEdit");
    searchEdit->setAccessibleName("SearchEdit");
    // set the search edit text max length
    searchEdit->lineEdit()->setMaxLength(MAX_TEXT_LEN);
    searchEdit->setFixedWidth(360);
    searchEdit->setPlaceHolder(DApplication::translate("Title.Bar.Search", "Search"));

    // Performance monitor pause/export buttons (hidden by default)
    m_pauseBtn = new DPushButton(DApplication::translate("Toolbar.Perf", "Pause"), this);
    m_pauseBtn->setObjectName("PerfPauseBtn");
    m_pauseBtn->setFixedSize(64, 28);
    m_pauseBtn->setVisible(false);
    connect(m_pauseBtn, &DPushButton::clicked, this, [this]() {
        togglePause();
    });

    m_exportBtn = new DPushButton(DApplication::translate("Toolbar.Perf", "Export"), this);
    m_exportBtn->setObjectName("PerfExportBtn");
    m_exportBtn->setFixedSize(64, 28);
    m_exportBtn->setVisible(false);

    m_exportMenu = new DMenu(this);
    m_exportMenu->addAction(DApplication::translate("Toolbar.Perf", "Export CSV"));
    m_exportMenu->addAction(DApplication::translate("Toolbar.Perf", "Export PNG"));
    connect(m_exportBtn, &DPushButton::clicked, this, [this]() {
        m_exportMenu->exec(m_exportBtn->mapToGlobal(QPoint(0, m_exportBtn->height())));
    });
    connect(m_exportMenu, &DMenu::triggered, this, [this](QAction *act) {
        if (act->text().contains("CSV")) {
            Q_EMIT exportCsvRequested();
        } else if (act->text().contains("PNG")) {
            Q_EMIT exportPngRequested();
        }
    });

    // add widgets into layout
    layout->addWidget(m_switchFuncTabBtnGrp, 0, Qt::AlignLeft);
    layout->addStretch();
    layout->addWidget(searchEdit, 0, Qt::AlignHCenter);
    layout->addStretch();
    layout->addWidget(m_pauseBtn, 0, Qt::AlignVCenter);
    layout->addWidget(m_exportBtn, 0, Qt::AlignVCenter);


    // timer instance, handle search process only after timed out
    searchTimer = new QTimer(this);
    searchTimer->setSingleShot(true);
    connect(searchTimer, &QTimer::timeout, this, &Toolbar::handleSearch);

    // handle search input text changed event
    connect(searchEdit, &DSearchEdit::textChanged, this, &Toolbar::handleSearchTextChanged);

    // monitoring loading status changed signal, change button/input enabled/disabled state accordingly
    connect(gApp->mainWindow(), &MainWindow::loadingStatusChanged, this, [ = ](bool loading) {
        qCDebug(app) << "loading status changed:" << loading;
        if (loading) {
            m_procBtn->setEnabled(false);
            m_perfMonitorBtn->setEnabled(false);
            m_svcBtn->setEnabled(false);
            m_accountProcBtn->setEnabled(false);
            searchEdit->setEnabled(false);
        } else {
            m_procBtn->setEnabled(true);
            m_perfMonitorBtn->setEnabled(true);
            m_svcBtn->setEnabled(true);
            m_accountProcBtn->setEnabled(true);
            searchEdit->setEnabled(true);
        }
    });
    m_switchFuncTabBtnGrp->installEventFilter(this);
}

// destructor
Toolbar::~Toolbar()
{
    // qCDebug(app) << "Toolbar destructor";
}

// event filter
bool Toolbar::eventFilter(QObject *obj, QEvent *event)
{
    // qCDebug(app) << "Event filter for toolbar";
    // handle key press event
    if (event->type() == QEvent::KeyPress) {
        if (obj == this) {
            // emit press esc signal when ESC pressed inside toolbar itself
            QKeyEvent *keyEvent = dynamic_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                qCDebug(app) << "Escape key pressed in toolbar";
                searchEdit->clearEdit();
                pressEsc();
            }
        } else if (obj == searchEdit) {
            // emit press tab signal when tab pressed inside search input
            QKeyEvent *keyEvent = dynamic_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Tab) {
                qCDebug(app) << "Tab key pressed in search edit";
                pressTab();
            }
        } else if (obj == m_procBtn) {
           // set focus to service tab button when right key pressed
            auto *kev = dynamic_cast<QKeyEvent *>(event);
            if (kev->key() == Qt::Key_Right) {
                qCDebug(app) << "Right key pressed on process button";
                m_perfMonitorBtn->setFocus();
                return true;
            }
        } else if (obj == m_perfMonitorBtn) {
            // set focus to process or service tab button when left/right key pressed
            auto *kev = dynamic_cast<QKeyEvent *>(event);
            if (kev->key() == Qt::Key_Left) {
                qCDebug(app) << "Left key pressed on performance monitor button";
                m_procBtn->setFocus();
                return true;
            } else if (kev->key() == Qt::Key_Right) {
                qCDebug(app) << "Right key pressed on performance monitor button";
                m_svcBtn->setFocus();
                return true;
            }
        } else if (obj == m_svcBtn) {
            // set focus to process tab button when left key pressed
            auto *kev = dynamic_cast<QKeyEvent *>(event);
            if (kev->key() == Qt::Key_Left) {
                qCDebug(app) << "Left key pressed on service button";
                m_perfMonitorBtn->setFocus();
                return true;
            }
        } else if (obj == m_accountProcBtn) {
            // set focus to process tab button when left key pressed
            auto *kev = dynamic_cast<QKeyEvent *>(event);
            if (kev->key() == Qt::Key_Left) {
                qCDebug(app) << "Left key pressed on account process button";
                m_accountProcBtn->setFocus();
                return true;
            }
        }
    }  

    // propogate other events to base handler
    return DWidget::eventFilter(obj, event);
}

// emit search signal only after timed out, and current search input's text same as cached one
void Toolbar::handleSearch()
{
    qCDebug(app) << "Handling search";
    if (searchEdit->text() == searchTextCache) {
        qCDebug(app) << "Search text matches cache, performing search for:" << searchTextCache;
        PERF_PRINT_BEGIN("POINT-03", QString("search(%1)").arg(searchTextCache));
        search(searchTextCache);
    }
}

// start timer when search content changed & cache current text
void Toolbar::handleSearchTextChanged()
{
    qCDebug(app) << "Search text changed to:" << searchEdit->text();
    searchTextCache = searchEdit->text();

    if (searchTimer->isActive()) {
        qCDebug(app) << "Search timer is active, stopping";
        searchTimer->stop();
    }
    searchTimer->start(50);
}

// set focus to search input
void Toolbar::focusInput()
{
    qCDebug(app) << "Focusing search input";
    if (searchEdit->text() != "") {
        qCDebug(app) << "Search input has text, selecting all";
        searchEdit->lineEdit()->selectAll();
        searchEdit->lineEdit()->setFocus();
    } else {
        qCDebug(app) << "Search input is empty, focusing only";
        searchEdit->lineEdit()->setFocus();
    }
}

// check if search input is empty
bool Toolbar::isSearchContentEmpty()
{
    qCDebug(app) << "Checking if search content is empty";
    if (searchEdit->text().isEmpty()) {
        qCDebug(app) << "Search content is empty";
        return true;
    }
    qCDebug(app) << "Search content is not empty";
    return false;
}

void Toolbar::setProcessButtonChecked(bool checked)
{
    qCDebug(app) << "Setting process button checked:" << checked;
    if (checked) {
        qCDebug(app) << "Setting process button checked";
        m_procBtn->setChecked(true);
    } else {
        qCDebug(app) << "Setting process button unchecked";
        m_procBtn->setChecked(false);
    }
}

void Toolbar::setPerfMonitorButtonChecked(bool checked)
{
    qCDebug(app) << "Setting perf monitor button checked:" << checked;
    if (checked) {
        qCDebug(app) << "Setting perf monitor button checked";
        m_perfMonitorBtn->setChecked(true);
    } else {
        qCDebug(app) << "Setting perf monitor button unchecked";
        m_perfMonitorBtn->setChecked(false);
    }
}

void Toolbar::setPerfButtonsVisible(bool visible)
{
    qCDebug(app) << "Setting perf buttons visible:" << visible;
    if (m_pauseBtn) m_pauseBtn->setVisible(visible);
    if (m_exportBtn) m_exportBtn->setVisible(visible);
}

void Toolbar::togglePause()
{
    m_perfPaused = !m_perfPaused;
    if (m_pauseBtn) {
        m_pauseBtn->setText(m_perfPaused
            ? DApplication::translate("Toolbar.Perf", "Resume")
            : DApplication::translate("Toolbar.Perf", "Pause"));
    }
    Q_EMIT pauseRequested(m_perfPaused);
}
