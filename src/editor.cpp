#include "editor.h"

#include <QPainter>
#include <QTextBlock>
#include <QWheelEvent>

// The gutter is a child widget laid over the editor's left margin.
class Gutter : public QWidget {
public:
    explicit Gutter(Editor *editor) : QWidget(editor), m_editor(editor) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

protected:
    void paintEvent(QPaintEvent *event) override { m_editor->paintGutter(event); }

private:
    Editor *m_editor;
};

Editor::Editor(QWidget *parent) : QPlainTextEdit(parent), m_gutter(new Gutter(this)) {
    connect(this, &QPlainTextEdit::blockCountChanged, this, &Editor::refreshGutter);
    connect(this, &QPlainTextEdit::updateRequest, this, &Editor::scrollGutter);
    connect(this, &QPlainTextEdit::cursorPositionChanged, m_gutter, qOverload<>(&QWidget::update));
    refreshGutter();
}

void Editor::setGutterColors(const QColor &idle, const QColor &current) {
    m_idle = idle;
    m_current = current;
    m_gutter->update();
}

// Wide enough for the largest line number, never narrower than two digits so
// the text does not jump when a note passes line 9.
int Editor::gutterWidth() const {
    int digits = 2;
    for (int lines = blockCount(); lines >= 100; lines /= 10)
        ++digits;
    return 16 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits + 6;
}

void Editor::refreshGutter() {
    setViewportMargins(gutterWidth(), 0, 0, 0);
    const QRect area = contentsRect();
    m_gutter->setGeometry(area.left(), area.top(), gutterWidth(), area.height());
    m_gutter->update();
}

void Editor::scrollGutter(const QRect &rect, int dy) {
    if (dy)
        m_gutter->scroll(0, dy);
    else
        m_gutter->update(0, rect.y(), m_gutter->width(), rect.height());
    if (rect.contains(viewport()->rect()))
        refreshGutter();
}

void Editor::resizeEvent(QResizeEvent *event) {
    QPlainTextEdit::resizeEvent(event);
    refreshGutter();
}

void Editor::paintGutter(QPaintEvent *event) {
    QPainter painter(m_gutter);
    painter.fillRect(event->rect(), palette().base());
    painter.setFont(font());

    const int currentBlock = textCursor().blockNumber();
    QTextBlock block = firstVisibleBlock();
    int number = block.blockNumber();
    qreal top = blockBoundingGeometry(block).translated(contentOffset()).top();
    qreal bottom = top + blockBoundingRect(block).height();
    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            painter.setPen(number == currentBlock ? m_current : m_idle);
            painter.drawText(0, int(top), m_gutter->width() - 6, fontMetrics().height(), Qt::AlignRight,
                             QString::number(number + 1));
        }
        block = block.next();
        top = bottom;
        bottom = top + blockBoundingRect(block).height();
        ++number;
    }
}

void Editor::wheelEvent(QWheelEvent *event) {
    if (event->modifiers() & Qt::ControlModifier) {
        if (event->angleDelta().y() != 0)
            emit zoomRequested(event->angleDelta().y() > 0 ? 1 : -1);
        event->accept();
        return;
    }
    QPlainTextEdit::wheelEvent(event);
}
