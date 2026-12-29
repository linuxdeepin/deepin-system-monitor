// SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "animation_stackedwidget.h"
#include "ddlog.h"

#include <QPainter>
#include <QTimer>

using namespace DDLog;

AnimationStackedWidget::AnimationStackedWidget(const AnimationOri ori, QWidget *parent)
    : QStackedWidget(parent)
    , m_animationOri(ori)
    , m_Animation(new QPropertyAnimation(this, "offset"))
{
    qCDebug(app) << "AnimationStackedWidget constructor with ori:" << ori;
    setDuration(20);
    connect(m_Animation
            , &QPropertyAnimation::finished
            , this
            , &AnimationStackedWidget::animationFinished);
}

AnimationStackedWidget::~AnimationStackedWidget()
{
    // qCDebug(app) << "AnimationStackedWidget destructor";
    if (m_Animation) {
        delete m_Animation;
        m_Animation = nullptr;
    }
}

void AnimationStackedWidget::setDuration(int duration)
{
    qCDebug(app) << "setDuration:" << duration;
    m_Duration = duration;
    m_Animation->setEasingCurve(QEasingCurve::InOutQuad);
}

void AnimationStackedWidget::paintEvent(QPaintEvent *e)
{
    Q_UNUSED(e);
    if (m_IsAnimation) {
        QPainter paint(this);
        paintCurrentWidget(paint, currentIndex());
        paintNextWidget(paint, m_NextIndex);
    }
}

void AnimationStackedWidget::animationFinished()
{
    qCDebug(app) << "animationFinished";
    m_IsAnimation = false;
    this->widget(currentIndex())->show();
    setCurrentIndex(m_NextIndex);
    emit signalIsFinished();
}

void AnimationStackedWidget::setCurrent(int index)
{
    qCDebug(app) << "setCurrent with index:" << index;
    //设置移动方向
    m_moveOri = getMoveOrientation(currentIndex(), index);
    setCurrentWidget(index, getBeginValue());
}

void AnimationStackedWidget::setCurrent(QWidget *widget)
{
    qCDebug(app) << "setCurrent with widget:" << widget->objectName();
    int index = this->indexOf(widget);
    if (index < 0) {
        qCWarning(app) << "Invalid widget index:" << index;
        return;
    }

    qCDebug(app) << "Setting current widget to index:" << index;
    m_moveOri = getMoveOrientation(currentIndex(), index);
    setCurrentWidget(index, getBeginValue());
}

void AnimationStackedWidget::setCurrentWidget(int &index, int beginWidth)
{
    Q_UNUSED(beginWidth)
    qCDebug(app) << "setCurrentWidget";
    // Direct switch without animation to avoid animation-finished signal
    // reliability issues (MUL-11463: animation could get stuck with
    // m_IsAnimation permanently true, blocking all subsequent page switches)
    if (index == currentIndex()) {
        qCDebug(app) << "Index is same as current, no switch needed";
        emit signalIsFinished();
        return;
    }
    m_IsAnimation = false;
    m_NextIndex = index;
    this->widget(currentIndex())->hide();
    setCurrentIndex(index);
    this->widget(index)->show();
    emit signalIsFinished();
    qCDebug(app) << "setCurrentWidget finished, switched to index:" << index;
}

int AnimationStackedWidget::getBeginValue()
{
    qCDebug(app) << "getBeginValue";
    //存储窗口高度或宽度
    int value {0};
    //获取窗口矩阵
    QRect widgetRect = this->rect();
    switch (m_animationOri) {
    case LR: {
        qCDebug(app) << "LR";
        value = widgetRect.width();
    }
    break;
    case TB: {
        qCDebug(app) << "TB";
        value = widgetRect.height();
    }
    }
    qCDebug(app) << "Calculated begin value:" << value << "for orientation:" << m_animationOri;
    return value;
}

AnimationStackedWidget::MoveOrientation AnimationStackedWidget::getMoveOrientation(const int currIndex, const int nextIndex)
{
    qCDebug(app) << "getMoveOrientation";
    MoveOrientation moveOri{LeftToRight};
    if (nextIndex < currIndex) {
        qCDebug(app) << "nextIndex < currIndex";
        switch (m_animationOri) {
        case LR: {
            qCDebug(app) << "LR";
            moveOri = LeftToRight;
        }
        break;
        case TB: {
            qCDebug(app) << "TB";
            moveOri = TopToBottom;
        }
        break;
        }
    } else if (nextIndex > currIndex) {
        qCDebug(app) << "nextIndex > currIndex";
        switch (m_animationOri) {
        case LR: {
            qCDebug(app) << "LR";
            moveOri = RightToLeft;
        }
        break;
        case TB: {
            qCDebug(app) << "TB";
            moveOri = BottomToTop;
        }
        break;
        }
    }
    qCDebug(app) << "Calculated move orientation:" << moveOri << "from" << currIndex << "to" << nextIndex;
    return moveOri;
}

void AnimationStackedWidget::paintCurrentWidget(QPainter &paint, int currentIndex)
{
    // qCDebug(app) << "paintCurrentWidget";
    //获得当前页面的Widget
    QWidget *currentWidget = widget(currentIndex);
    QPixmap currentPixmap(currentWidget->size());

    //将当前窗口绘制到pixmap中
    currentWidget->render(&currentPixmap);
    QRect widgetRect = this->rect();
    //绘制当前的Widget
    double value = m_offset;
    //窗口宽度
    const int widgetWidth = widgetRect.width();
    //窗口高度
    const int widgetHeigth = widgetRect.height();
    QRectF targetRect;
    QRectF sourceRect;
    switch (m_moveOri) {
    case LeftToRight: {
        targetRect = QRectF(widgetWidth - value, 0, value, widgetHeigth);
        sourceRect = QRectF(0.0, 0.0, value, widgetHeigth);
    }
    break;
    case RightToLeft: {
        targetRect = QRectF(0.0, 0.0, value, widgetHeigth);
        sourceRect = QRectF(widgetWidth - value, 0, value, widgetHeigth);
    }
    break;
    case TopToBottom: {
        targetRect = QRectF(0.0, widgetHeigth - value, widgetWidth, value);
        sourceRect = QRectF(0.0, 0.0, widgetWidth, value);
    }
    break;
    case BottomToTop: {
        targetRect = QRectF(0.0, 0.0, widgetWidth, value);
        sourceRect = QRectF(0, widgetHeigth - value, widgetWidth, value);
    }
    break;
    }
    paint.drawPixmap(targetRect,
                     currentPixmap,
                     sourceRect);
}

void AnimationStackedWidget::paintNextWidget(QPainter &paint, int nextIndex)
{
    // qCDebug(app) << "paintNextWidget";
    QWidget *nextWidget = widget(nextIndex);
    QRect widgetRect = this->rect();
    //设置下一个窗口的大小
    nextWidget->resize(widgetRect.width(), widgetRect.height());
    QPixmap nextPixmap(nextWidget->size());
    nextWidget->render(&nextPixmap);
    double value = m_offset;
    //窗口宽度
    const int widgetWidth = widgetRect.width();
    //窗口高度
    const int widgetHeigth = widgetRect.height();
    QRectF targetRect;
    QRectF sourceRect;
    switch (m_moveOri) {
    case LeftToRight: {
        targetRect = QRectF(0.0, 0.0, widgetWidth - value, widgetHeigth);
        sourceRect = QRectF(value, 0.0, widgetWidth - value, widgetHeigth);
    }
    break;
    case RightToLeft: {
        targetRect = QRectF(value, 0.0, widgetWidth - value, widgetHeigth);
        sourceRect = QRectF(0.0, 0.0, widgetWidth - value, widgetHeigth);
    }
    break;
    case TopToBottom: {
        targetRect = QRectF(0.0, 0.0, widgetWidth, widgetHeigth - value);
        sourceRect = QRectF(0.0, value,  widgetWidth, widgetHeigth - value);
    }
    break;
    case BottomToTop: {
        targetRect = QRectF(0.0, value,  widgetWidth, widgetHeigth - value);
        sourceRect = QRectF(0.0, 0.0, widgetWidth, widgetHeigth - value);
    }
    break;
    }
    paint.drawPixmap(targetRect,
                     nextPixmap,
                     sourceRect);
}

double AnimationStackedWidget::offset() const
{
    // qCDebug(app) << "offset:" << m_offset;
    return m_offset;
}

void AnimationStackedWidget::setOffset(double offset)
{
    qCDebug(app) << "setOffset:" << offset;
    m_offset = offset;
    update();
}
