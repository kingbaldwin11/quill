#pragma once

#include <QColor>
#include <QFont>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QQuickTextDocument>

// The line-number gutter beside a source editor. It paints only the lines in
// view, straight from the editor's own text layout, so wrapped lines and
// huge files cost nothing extra.
class LineNumbers : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(qreal contentY READ contentY WRITE setContentY NOTIFY contentYChanged)
    Q_PROPERTY(qreal textTopPadding READ textTopPadding WRITE setTextTopPadding NOTIFY textTopPaddingChanged)
    Q_PROPERTY(int currentLine READ currentLine WRITE setCurrentLine NOTIFY currentLineChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor currentColor READ currentColor WRITE setCurrentColor NOTIFY colorChanged)

public:
    explicit LineNumbers(QQuickItem *parent = nullptr);

    QQuickTextDocument *document() const { return m_document; }
    void setDocument(QQuickTextDocument *document);
    qreal contentY() const { return m_contentY; }
    void setContentY(qreal y);
    qreal textTopPadding() const { return m_topPadding; }
    void setTextTopPadding(qreal padding);
    int currentLine() const { return m_currentLine; }
    void setCurrentLine(int line);
    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor currentColor() const { return m_currentColor; }
    void setCurrentColor(const QColor &color);

    void paint(QPainter *painter) override;

signals:
    void documentChanged();
    void contentYChanged();
    void textTopPaddingChanged();
    void currentLineChanged();
    void fontChanged();
    void colorChanged();

private:
    void updateWidth();

    QPointer<QQuickTextDocument> m_document;
    QMetaObject::Connection m_contents, m_layout;
    qreal m_contentY = 0;
    qreal m_topPadding = 0;
    int m_currentLine = 1;
    QFont m_font;
    QColor m_color = Qt::gray;
    QColor m_currentColor = Qt::white;
};
