#pragma once

#include <QColor>
#include <QPlainTextEdit>

// A plain editor with a line-number gutter. Ctrl+wheel zoom is reported, not
// applied, because the window owns the font size (shared by every tab and
// remembered).
class Editor : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit Editor(QWidget *parent = nullptr);

    void setGutterColors(const QColor &idle, const QColor &current);
    // Call after the document or the font changed.
    void refreshGutter();

signals:
    void zoomRequested(int steps);

protected:
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    friend class Gutter;
    int gutterWidth() const;
    void paintGutter(QPaintEvent *event);
    void scrollGutter(const QRect &rect, int dy);

    QWidget *m_gutter;
    QColor m_idle{"#888888"}, m_current{"#ffffff"};
};
