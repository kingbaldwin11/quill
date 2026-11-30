#pragma once

#include <QColor>
#include <QRegularExpression>
#include <QSyntaxHighlighter>

// Syntax colors for the source kinds, drawn from the Omarchy palette:
// Markdown structure, HTML/XML tags, and a light, language-agnostic pass for
// code (strings, numbers, comments, keywords) picked by file extension.
class Highlighter : public QSyntaxHighlighter {
    Q_OBJECT

public:
    enum Mode { None, Markdown, Markup, CLike, Script };

    struct Palette {
        QColor accent, muted, dim, red, green, yellow, blue, magenta, cyan, orange, codeBackground;
    };

    explicit Highlighter(QTextDocument *document);

    void setMode(Mode mode);
    Mode mode() const { return m_mode; }
    void setPalette(const Palette &palette);

    static Mode modeForPath(const QString &path, int kind);

protected:
    void highlightBlock(const QString &text) override;

private:
    void markdown(const QString &text);
    void markup(const QString &text, int from = 0);
    void code(const QString &text);
    void apply(const QRegularExpression &pattern, const QString &text, const QTextCharFormat &format, int group = 0);

    Mode m_mode = None;
    Palette m_palette;
};
