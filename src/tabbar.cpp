#include "tabbar.h"

#include <QAbstractButton>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QWheelEvent>

namespace {

// Paints nothing until its tab is hovered, then a cross; a modified tab shows
// a dot in the same place while idle.
class CloseButton : public QAbstractButton {
public:
    explicit CloseButton(TabBar *bar) : QAbstractButton(bar), m_bar(bar) {
        setFixedSize(18, 18);
        setCursor(Qt::ArrowCursor);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
        connect(this, &QAbstractButton::clicked, this, [this] { emit m_bar->tabCloseRequested(tab()); });
    }

protected:
    void paintEvent(QPaintEvent *) override {
        const bool tabHovered = m_bar->hoveredTab() == tab() || underMouse();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPointF c = QRectF(rect()).center();
        if (tabHovered) {
            p.setPen(QPen(underMouse() ? m_bar->hoverColor() : m_bar->idleColor(), 1.4, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(c + QPointF(-3.5, -3.5), c + QPointF(3.5, 3.5));
            p.drawLine(c + QPointF(-3.5, 3.5), c + QPointF(3.5, -3.5));
        } else if (TabBar::isModified(m_bar, tab())) {
            p.setPen(Qt::NoPen);
            p.setBrush(m_bar->idleColor());
            p.drawEllipse(c, 2.5, 2.5);
        }
    }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }

private:
    int tab() const { return m_bar->tabAt(geometry().center()); }
    TabBar *m_bar;
};

}

TabBar::TabBar(QWidget *parent) : QTabBar(parent) {
    setMovable(true);
    setExpanding(false);
    setDrawBase(false);
    setDocumentMode(true);
    setElideMode(Qt::ElideRight);
    setUsesScrollButtons(true);
    setMouseTracking(true);
    setFocusPolicy(Qt::NoFocus);
    setSelectionBehaviorOnRemove(QTabBar::SelectPreviousTab);
}

void TabBar::setColors(const QColor &idle, const QColor &hover) {
    m_idle = idle;
    m_hover = hover;
    for (int i = 0; i < count(); ++i)
        refreshButton(i);
}

void TabBar::installButton(int index) { setTabButton(index, QTabBar::RightSide, new CloseButton(this)); }

void TabBar::refreshButton(int index) {
    if (index >= 0 && index < count())
        if (QWidget *button = tabButton(index, QTabBar::RightSide))
            button->update();
}

void TabBar::setHovered(int index) {
    if (index == m_hoveredTab)
        return;
    const int old = m_hoveredTab;
    m_hoveredTab = index;
    refreshButton(old);
    refreshButton(index);
}

void TabBar::mouseMoveEvent(QMouseEvent *event) {
    setHovered(tabAt(event->position().toPoint()));
    QTabBar::mouseMoveEvent(event);
}

void TabBar::leaveEvent(QEvent *event) {
    setHovered(-1);
    QTabBar::leaveEvent(event);
}

void TabBar::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::MiddleButton) {
        const int index = tabAt(event->position().toPoint());
        if (index >= 0)
            emit tabCloseRequested(index);
        return;
    }
    QTabBar::mouseReleaseEvent(event);
}

void TabBar::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && tabAt(event->position().toPoint()) < 0) {
        emit newTabRequested();
        return;
    }
    QTabBar::mouseDoubleClickEvent(event);
}

// The wheel moves the strip of tabs, a tab per notch, and never changes the
// current note (Qt's default). QTabBar has no public scroll position, so this
// presses its own scroll buttons, which only exist while the tabs overflow.
void TabBar::wheelEvent(QWheelEvent *event) {
    const QPoint delta = event->angleDelta();
    const int amount = qAbs(delta.x()) > qAbs(delta.y()) ? delta.x() : delta.y();
    event->accept();
    if (amount == 0)
        return;
    // Touchpads send many small deltas: add them up until they make a notch.
    if ((amount > 0) != (m_wheelRemainder > 0))
        m_wheelRemainder = 0;
    m_wheelRemainder += amount;

    QList<QToolButton *> buttons = findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly);
    if (buttons.size() < 2)
        return;
    std::sort(buttons.begin(), buttons.end(), [](QToolButton *a, QToolButton *b) { return a->x() < b->x(); });
    QToolButton *towardStart = buttons.first(), *towardEnd = buttons.last();
    for (; qAbs(m_wheelRemainder) >= 120; m_wheelRemainder -= m_wheelRemainder > 0 ? 120 : -120) {
        QToolButton *button = m_wheelRemainder > 0 ? towardStart : towardEnd;
        if (button->isVisible() && button->isEnabled())
            button->click();
    }
}
