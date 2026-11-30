#include "linenumbers.h"

#include <QAbstractTextDocumentLayout>
#include <QFontMetricsF>
#include <QPainter>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>

LineNumbers::LineNumbers(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setAntialiasing(true);
    updateWidth();
}

void LineNumbers::setDocument(QQuickTextDocument *document) {
    if (document == m_document)
        return;
    disconnect(m_contents);
    disconnect(m_layout);
    m_document = document;
    if (m_document && m_document->textDocument()) {
        QTextDocument *text = m_document->textDocument();
        m_contents = connect(text, &QTextDocument::blockCountChanged, this, [this] {
            updateWidth();
            update();
        });
        m_layout = connect(text->documentLayout(), &QAbstractTextDocumentLayout::update, this, [this] { update(); });
    }
    updateWidth();
    update();
    emit documentChanged();
}

void LineNumbers::setContentY(qreal y) {
    if (qFuzzyCompare(y, m_contentY))
        return;
    m_contentY = y;
    update();
    emit contentYChanged();
}

void LineNumbers::setTextTopPadding(qreal padding) {
    if (qFuzzyCompare(padding, m_topPadding))
        return;
    m_topPadding = padding;
    update();
    emit textTopPaddingChanged();
}

void LineNumbers::setCurrentLine(int line) {
    if (line == m_currentLine)
        return;
    m_currentLine = line;
    update();
    emit currentLineChanged();
}

void LineNumbers::setFont(const QFont &font) {
    if (font == m_font)
        return;
    m_font = font;
    updateWidth();
    update();
    emit fontChanged();
}

void LineNumbers::setColor(const QColor &color) {
    m_color = color;
    update();
    emit colorChanged();
}

void LineNumbers::setCurrentColor(const QColor &color) {
    m_currentColor = color;
    update();
    emit colorChanged();
}

void LineNumbers::updateWidth() {
    const int lines = m_document && m_document->textDocument() ? m_document->textDocument()->blockCount() : 1;
    const int digits = qMax(3, int(QString::number(lines).size()));
    const QFontMetricsF metrics(m_font);
    setImplicitWidth(std::ceil(metrics.horizontalAdvance(QString(digits, '9')) + metrics.averageCharWidth() * 2.5));
}

void LineNumbers::paint(QPainter *painter) {
    if (!m_document || !m_document->textDocument())
        return;
    QTextDocument *document = m_document->textDocument();
    QAbstractTextDocumentLayout *layout = document->documentLayout();
    painter->setFont(m_font);
    const QFontMetricsF metrics(m_font);
    const qreal right = width() - metrics.averageCharWidth() * 1.2;

    // Find the first visible block by its layout position, then walk down
    // until past the bottom of the view.
    const qreal top = m_contentY - m_topPadding;
    QTextBlock block = document->begin();
    const int hit = layout->hitTest(QPointF(0, qMax<qreal>(0, top)), Qt::FuzzyHit);
    if (hit >= 0)
        block = document->findBlock(hit);
    while (block.isValid() && block.previous().isValid() &&
           layout->blockBoundingRect(block).top() > top)
        block = block.previous();

    for (; block.isValid(); block = block.next()) {
        const QRectF rect = layout->blockBoundingRect(block);
        const qreal y = rect.top() + m_topPadding - m_contentY;
        if (y > height())
            break;
        if (!block.isVisible() || y + rect.height() < 0)
            continue;
        qreal lineTop = 0, lineHeight = metrics.height();
        if (block.layout() && block.layout()->lineCount() > 0) {
            const QTextLine first = block.layout()->lineAt(0);
            lineTop = first.y();
            lineHeight = first.height();
        }
        const int number = block.blockNumber() + 1;
        painter->setPen(number == m_currentLine ? m_currentColor : m_color);
        const QRectF target(0, y + lineTop, right, lineHeight);
        painter->drawText(target, Qt::AlignRight | Qt::AlignVCenter, QString::number(number));
    }
}
