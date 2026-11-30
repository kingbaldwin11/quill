#include "htmlwriter.h"

#include "richmodel.h"

#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>

namespace {
const char *const Stylesheet =
    "body { max-width: 46em; margin: 2em auto; padding: 0 1em; font-family: system-ui, sans-serif;"
    " line-height: 1.6; }\n"
    "pre { background: #f4f4f4; padding: .75em 1em; overflow-x: auto; }\n"
    "code { font-family: ui-monospace, monospace; }\n"
    "blockquote { margin-left: 0; padding-left: 1em; border-left: 3px solid #ccc; color: #555; }\n"
    "table { border-collapse: collapse; }\n"
    "td, th { border: 1px solid #ccc; padding: .25em .5em; vertical-align: top; }\n";

QString page(const QString &title, const QString &body, const QString &css = {}) {
    return "<!doctype html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n"
           "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>" +
           HtmlWriter::escape(title) + "</title>\n<style>\n" + (css.isEmpty() ? QString(Stylesheet) : css) + "</style>\n</head>\n<body>\n" + body +
           "</body>\n</html>\n";
}

bool isCode(const QTextBlockFormat &format) {
    return format.nonBreakableLines() || format.hasProperty(QTextFormat::BlockCodeFence) ||
           format.hasProperty(QTextFormat::BlockCodeLanguage);
}

bool isMonospace(const QTextCharFormat &format) {
    if (format.fontFixedPitch())
        return true;
    const QString family = format.fontFamilies().toStringList().value(0).toLower();
    return family.contains("mono") || family.contains("courier");
}

QString alignment(const QTextBlockFormat &format) {
    if (!format.hasProperty(QTextFormat::BlockAlignment))
        return {};
    const Qt::Alignment a = format.alignment() & Qt::AlignHorizontal_Mask;
    const QString value = a & Qt::AlignHCenter ? "center"
                        : a & Qt::AlignRight   ? "right"
                        : a & Qt::AlignJustify ? "justify"
                                               : QString();
    return value.isEmpty() ? QString() : " style=\"text-align: " + value + "\"";
}

QString inlineHtml(const QTextBlock &block, bool heading) {
    QString out;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid())
            continue;
        const QTextCharFormat f = fragment.charFormat();
        if (f.isImageFormat()) {
            out += "<img src=\"" + HtmlWriter::escape(f.toImageFormat().name()) + "\" alt=\"\">";
            continue;
        }
        QString text = HtmlWriter::escape(fragment.text());
        text.replace(QChar::LineSeparator, "<br>\n");
        text.remove(QChar::ObjectReplacementCharacter);

        QStringList styles;
        // Links take the reader's link color, not the one an import gave them.
        if (f.hasProperty(QTextFormat::ForegroundBrush) && f.foreground().style() != Qt::NoBrush && !f.isAnchor())
            styles << "color: " + f.foreground().color().name();
        if (f.hasProperty(QTextFormat::BackgroundBrush) && f.background().style() != Qt::NoBrush)
            styles << "background-color: " + f.background().color().name();
        if (f.hasProperty(QTextFormat::FontPointSize) && f.fontPointSize() > 0)
            styles << "font-size: " + QString::number(f.fontPointSize()) + "pt";
        if (f.hasProperty(QTextFormat::FontFamilies) && !isMonospace(f) && !f.fontFamilies().toStringList().isEmpty())
            styles << "font-family: '" + f.fontFamilies().toStringList().first() + "'";
        if (!styles.isEmpty())
            text = "<span style=\"" + HtmlWriter::escape(styles.join("; ")) + "\">" + text + "</span>";
        if (isMonospace(f))
            text = "<code>" + text + "</code>";
        if (f.verticalAlignment() == QTextCharFormat::AlignSuperScript)
            text = "<sup>" + text + "</sup>";
        else if (f.verticalAlignment() == QTextCharFormat::AlignSubScript)
            text = "<sub>" + text + "</sub>";
        if (f.fontStrikeOut())
            text = "<s>" + text + "</s>";
        if (f.fontUnderline() && !f.isAnchor())
            text = "<u>" + text + "</u>";
        if (f.fontItalic())
            text = "<em>" + text + "</em>";
        if (f.fontWeight() >= QFont::DemiBold && !heading)
            text = "<strong>" + text + "</strong>";
        if (f.isAnchor() && !f.anchorHref().isEmpty())
            text = "<a href=\"" + HtmlWriter::escape(f.anchorHref()) + "\">" + text + "</a>";
        out += text;
    }
    // Neighbouring runs with the same tags close and reopen; fold them.
    static const QRegularExpression rejoin("</(strong|em|u|s|code)><\\1>");
    out.replace(rejoin, QString());
    return out;
}

struct Writer {
    QString out;
    struct OpenList {
        const QTextList *list;
        int level;
        bool ordered;
    };
    QList<OpenList> lists;
    int quote = 0;
    bool pre = false;

    void closeLists(int toSize = 0) {
        while (lists.size() > toSize) {
            out += lists.last().ordered ? "</ol>\n" : "</ul>\n";
            lists.removeLast();
        }
    }
    void closePre() {
        if (pre)
            out += "</code></pre>\n";
        pre = false;
    }

    void block(const QTextBlock &block) {
        const QTextBlockFormat format = block.blockFormat();
        const bool code = isCode(format);
        const QTextList *list = block.textList();
        const int quoteLevel = format.property(QTextFormat::BlockQuoteLevel).toInt();

        if (!code)
            closePre();
        if (quoteLevel != quote) {
            closePre();
            closeLists();
            for (; quote < quoteLevel; ++quote)
                out += "<blockquote>\n";
            for (; quote > quoteLevel; --quote)
                out += "</blockquote>\n";
        }
        if (list) {
            const int level = list->format().indent();
            while (!lists.isEmpty() && (lists.last().level > level ||
                                        (lists.last().level == level && lists.last().list != list)))
                closeLists(int(lists.size()) - 1);
            if (lists.isEmpty() || lists.last().level < level) {
                const bool ordered = list->format().style() <= QTextListFormat::ListDecimal;
                out += ordered ? "<ol>\n" : "<ul>\n";
                lists.append({list, level, ordered});
            }
            out += "<li>" + inlineHtml(block, false) + "</li>\n";
            return;
        }
        closeLists();

        if (code) {
            out += pre ? "\n" : "<pre><code" + (!format.stringProperty(QTextFormat::BlockCodeLanguage).isEmpty()
                                                      ? " class=\"language-" +
                                                            HtmlWriter::escape(format.stringProperty(
                                                                QTextFormat::BlockCodeLanguage)) + "\""
                                                      : QString()) + ">";
            pre = true;
            out += HtmlWriter::escape(block.text().replace(QChar::LineSeparator, '\n'));
            return;
        }
        if (format.hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth)) {
            out += "<hr>\n";
            return;
        }
        const int heading = format.headingLevel();
        if (heading >= 1 && heading <= 6) {
            const QString tag = "h" + QString::number(heading);
            out += "<" + tag + alignment(format) + ">" + inlineHtml(block, true) + "</" + tag + ">\n";
            return;
        }
        const QString content = inlineHtml(block, false);
        out += "<p" + alignment(format) + ">" + (content.isEmpty() ? "<br>" : content) + "</p>\n";
    }

    void table(QTextTable *table) {
        closePre();
        closeLists();
        for (; quote > 0; --quote)
            out += "</blockquote>\n";
        out += "<table>\n";
        for (int r = 0; r < table->rows(); ++r) {
            out += "<tr>";
            for (int c = 0; c < table->columns(); ++c) {
                const QTextTableCell cell = table->cellAt(r, c);
                if (cell.row() != r || cell.column() != c)
                    continue;
                QString attributes;
                if (cell.columnSpan() > 1)
                    attributes += " colspan=\"" + QString::number(cell.columnSpan()) + "\"";
                if (cell.rowSpan() > 1)
                    attributes += " rowspan=\"" + QString::number(cell.rowSpan()) + "\"";
                QStringList paragraphs;
                for (const auto &block : cellBlocks(cell))
                    paragraphs << inlineHtml(block, false);
                out += "<td" + attributes + ">" + paragraphs.join("<br>") + "</td>";
            }
            out += "</tr>\n";
        }
        out += "</table>\n";
    }

    void frame(QTextFrame *frame) {
        for (auto it = frame->begin(); !it.atEnd(); ++it) {
            if (QTextFrame *child = it.currentFrame()) {
                if (auto *t = qobject_cast<QTextTable *>(child))
                    table(t);
                else
                    this->frame(child);
            } else if (it.currentBlock().isValid()) {
                block(it.currentBlock());
            }
        }
    }

    void finish() {
        closePre();
        closeLists();
        for (; quote > 0; --quote)
            out += "</blockquote>\n";
    }
};
} // namespace

QString HtmlWriter::escape(const QString &text) {
    return text.toHtmlEscaped();
}

QString HtmlWriter::fromDocument(const QTextDocument *document, const QString &title, const QString &css) {
    Writer writer;
    writer.frame(document->rootFrame());
    writer.finish();
    // A document's trailing empty paragraphs are just where the cursor was.
    static const QRegularExpression trailing("(<p><br></p>\\n)+$");
    writer.out.remove(trailing);
    return page(title, writer.out, css);
}

QString HtmlWriter::fromPlainText(const QString &text, const QString &title) {
    // Blank lines separate paragraphs; single line breaks are kept.
    QString body;
    static const QRegularExpression blank("\\n[ \\t]*\\n");
    for (const QString &paragraph : text.split(blank, Qt::SkipEmptyParts)) {
        QString escaped = escape(paragraph.trimmed());
        escaped.replace('\n', "<br>\n");
        body += "<p>" + escaped + "</p>\n";
    }
    return page(title, body);
}
