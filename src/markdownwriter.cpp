#include "markdownwriter.h"

#include "richmodel.h"

#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>

namespace {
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

QString escape(const QString &text) {
    QString out;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        const QChar before = i > 0 ? text[i - 1] : QChar(' ');
        const QChar after = i + 1 < text.size() ? text[i + 1] : QChar(' ');
        // Underscores inside words (snake_case) are literal in GFM already.
        const bool inWord = c == '_' && before.isLetterOrNumber() && after.isLetterOrNumber();
        if (QString("\\`*[]<").contains(c) || (c == '_' && !inWord))
            out += '\\';
        out += c;
    }
    return out;
}

struct Run {
    QString text;
    bool bold = false, italic = false, strike = false, underline = false, code = false;
    QString href;
    bool sameStyle(const Run &o) const {
        return bold == o.bold && italic == o.italic && strike == o.strike && underline == o.underline &&
               code == o.code && href == o.href;
    }
};

QString inlineMarkdown(const QTextBlock &block, bool heading) {
    QList<Run> runs;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid())
            continue;
        const QTextCharFormat f = fragment.charFormat();
        Run run;
        run.text = fragment.text();
        run.text.remove(QChar::ObjectReplacementCharacter);
        run.bold = f.fontWeight() >= QFont::DemiBold && !heading;
        run.italic = f.fontItalic();
        run.strike = f.fontStrikeOut();
        run.code = isMonospace(f);
        run.href = f.isAnchor() ? f.anchorHref() : QString();
        run.underline = f.fontUnderline() && run.href.isEmpty();
        if (!runs.isEmpty() && runs.last().sameStyle(run))
            runs.last().text += run.text;
        else
            runs << run;
    }
    QString out;
    for (const Run &run : runs) {
        if (run.text.isEmpty())
            continue;
        // Markers must touch the words, so spaces at the edges go outside.
        const qsizetype lead = run.text.size() - QString(run.text).remove(QRegularExpression("^\\s+")).size();
        const QString trimmed = run.text.trimmed();
        const qsizetype trail = run.text.size() - lead - trimmed.size();
        if (trimmed.isEmpty()) {
            out += run.text;
            continue;
        }
        QString text;
        if (run.code) {
            const QString ticks = trimmed.contains('`') ? "``" : "`";
            text = ticks + (ticks.size() > 1 ? " " : "") + trimmed + (ticks.size() > 1 ? " " : "") + ticks;
        } else {
            text = escape(trimmed);
        }
        text.replace(QChar::LineSeparator, "\\\n");
        if (run.underline)
            text = "<u>" + text + "</u>";
        if (run.strike)
            text = "~~" + text + "~~";
        if (run.italic)
            text = "*" + text + "*";
        if (run.bold)
            text = "**" + text + "**";
        if (!run.href.isEmpty())
            text = "[" + text + "](" + QString(run.href).replace(" ", "%20").replace(")", "%29") + ")";
        out += run.text.left(lead) + text + run.text.right(trail);
    }
    return out;
}

struct Writer {
    QStringList out;        // finished blocks, joined by blank lines
    QStringList listLines;  // the list being written
    QStringList codeLines;  // the code block being written
    QString codeLanguage;
    struct Level { const QTextList *list; int depth; int width; };
    QList<Level> levels;
    int quote = 0;

    QString quotePrefix() const { return quote ? QString(">").repeated(quote) + ' ' : QString(); }

    void add(const QString &block) {
        if (!quote) {
            out << block;
            return;
        }
        QStringList lines = block.split('\n');
        for (auto &line : lines)
            line = (quotePrefix() + line).trimmed().isEmpty() ? QString(">").repeated(quote) : quotePrefix() + line;
        // Consecutive quoted paragraphs stay one quote with a ">" line between.
        if (!out.isEmpty() && out.last().startsWith('>') && !m_newQuote)
            out.last() += "\n" + QString(">").repeated(quote) + "\n" + lines.join('\n');
        else
            out << lines.join('\n');
        m_newQuote = false;
    }
    bool m_newQuote = false;

    void flushList() {
        if (!listLines.isEmpty())
            add(listLines.join('\n'));
        listLines.clear();
        levels.clear();
    }
    void flushCode() {
        while (!codeLines.isEmpty() && codeLines.last().trimmed().isEmpty())
            codeLines.removeLast();
        if (codeLines.isEmpty())
            return;
        QString fence = "```";
        while (codeLines.join('\n').contains(fence))
            fence += '`';
        add(fence + codeLanguage + "\n" + codeLines.join('\n') + "\n" + fence);
        codeLines.clear();
        codeLanguage.clear();
    }

    void block(const QTextBlock &block) {
        const QTextBlockFormat format = block.blockFormat();
        const int quoteLevel = format.property(QTextFormat::BlockQuoteLevel).toInt();
        const bool code = isCode(format);
        const QTextList *list = block.textList();

        if (!code)
            flushCode();
        if (!list)
            flushList();
        if (quoteLevel != quote) {
            flushCode();
            flushList();
            quote = quoteLevel;
            m_newQuote = true;
        }
        if (code) {
            if (codeLines.isEmpty())
                codeLanguage = format.stringProperty(QTextFormat::BlockCodeLanguage);
            codeLines << block.text().replace(QChar::LineSeparator, '\n');
            return;
        }
        if (list) {
            const int depth = qMax(1, list->format().indent());
            // A different top-level list is a new block, a blank line apart.
            if (depth == 1 && !levels.isEmpty() && levels.first().list != list)
                flushList();
            while (!levels.isEmpty() && levels.last().depth > depth)
                levels.removeLast();
            if (!levels.isEmpty() && levels.last().depth == depth && levels.last().list != list)
                levels.removeLast();
            int indent = 0;
            for (const auto &level : levels)
                if (level.depth < depth)
                    indent += level.width;
            const bool ordered = list->format().style() <= QTextListFormat::ListDecimal;
            const QString marker = ordered ? QString::number(list->itemNumber(block) + 1) + ". " : QString("- ");
            if (levels.isEmpty() || levels.last().depth < depth)
                levels.append({list, depth, int(marker.size())});
            QString text = inlineMarkdown(block, false);
            text.replace("\\\n", "\\\n" + QString(indent + marker.size(), ' '));
            listLines << QString(indent, ' ') + marker + text;
            return;
        }
        if (format.hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth)) {
            add("---");
            return;
        }
        const int heading = format.headingLevel();
        const QString text = inlineMarkdown(block, heading > 0);
        if (text.trimmed().isEmpty())
            return;
        if (heading >= 1 && heading <= 6) {
            add(QString(heading, '#') + ' ' + text);
            return;
        }
        // A paragraph that starts like a list or heading needs that escaped.
        static const QRegularExpression looksLikeSyntax(R"(^(#{1,6}\s|[-+]\s|\d+[.)]\s|>))");
        add(looksLikeSyntax.match(text).hasMatch() ? '\\' + text : text);
    }

    void table(QTextTable *table) {
        flushCode();
        flushList();
        quote = 0;
        QStringList lines;
        for (int r = 0; r < table->rows(); ++r) {
            QStringList cells;
            for (int c = 0; c < table->columns(); ++c) {
                const QTextTableCell cell = table->cellAt(r, c);
                QStringList parts;
                if (cell.row() == r && cell.column() == c)
                    for (const auto &b : cellBlocks(cell))
                        parts << inlineMarkdown(b, false).replace('|', "\\|").replace("\\\n", "<br>");
                // A header cell is bold by default in Qt; Markdown says that with its row.
                QString text = parts.join("<br>");
                if (r == 0 && text.startsWith("**") && text.endsWith("**") && text.size() > 4)
                    text = text.mid(2, text.size() - 4);
                cells << (text.isEmpty() ? QString(" ") : text);
            }
            lines << "| " + cells.join(" | ") + " |";
            if (r == 0)
                lines << "|" + QStringList(QList<QString>(table->columns(), " --- ")).join("|") + "|";
        }
        add(lines.join('\n'));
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
};
} // namespace

QString MarkdownWriter::fromDocument(const QTextDocument *document) {
    Writer writer;
    writer.frame(document->rootFrame());
    writer.flushCode();
    writer.flushList();
    return writer.out.join("\n\n") + "\n";
}
