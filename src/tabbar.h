#pragma once

#include <QColor>
#include <QTabBar>

// Browser-style tabs: a cross on the hovered tab, a dot on a modified one,
// middle click closes, double click on the empty bar asks for a new tab.
class TabBar : public QTabBar {
    Q_OBJECT

public:
    explicit TabBar(QWidget *parent = nullptr);

    void setColors(const QColor &idle, const QColor &hover);
    QColor idleColor() const { return m_idle; }
    QColor hoverColor() const { return m_hover; }
    int hoveredTab() const { return m_hoveredTab; }
    void setModified(int index, bool modified) { setTabData(index, modified); }
    static bool isModified(const QTabBar *bar, int index) { return bar->tabData(index).toBool(); }
    void installButton(int index);
    void clearHover() { setHovered(-1); }

signals:
    void newTabRequested();

protected:
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void setHovered(int index);
    void refreshButton(int index);

    QColor m_idle{"#888888"}, m_hover{"#ffffff"};
    int m_hoveredTab = -1;
    int m_wheelRemainder = 0;
};
