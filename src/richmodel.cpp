#include "richmodel.h"

#include <QHash>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocumentFragment>
#include <QTextDocument>
#include <QTextList>
#include <QTextTable>

namespace {
struct Builder {
    QTextDocument *document;
    QHash<QString, QTextList *> lists;

    void paragraph(const RichParagraph &p, QTextCursor &cursor, bool &first) {
        QTextBlockFormat block;
        if (p.heading)
            block.setHeadingLevel(p.heading);
        if (p.hasAlignment)
            block.setAlignment(p.alignment);
        if (p.indent > 0 && p.listLevel == 0)
            block.setIndent(p.indent);
        if (p.code)
            block.setNonBreakableLines(true);
        if (p.quote)
            block.setProperty(QTextFormat::BlockQuoteLevel, 1);

        // Headings get the same weight and size steps Qt gives <h1>..<h6>,
        // so they look and export like headings typed in the editor.
        QTextCharFormat base;
        if (p.heading) {
            base.setFontWeight(QFont::Bold);
            base.setProperty(QTextFormat::FontSizeAdjustment, qMax(-2, 4 - p.heading));
        }
        if (p.code) {
            base.setFontFixedPitch(true);
            base.setFontFamilies(QStringList{"monospace"});
        }

        if (first) {
            cursor.setBlockFormat(block);
            cursor.setBlockCharFormat(base);
            first = false;
        } else {
            cursor.insertBlock(block, base);
        }

        if (p.listLevel > 0) {
            const QString key = p.listKey + '/' + QString::number(p.listLevel);
            if (auto *list = lists.value(key)) {
                list->add(cursor.block());
            } else {
                QTextListFormat format;
                format.setStyle(p.ordered ? QTextListFormat::ListDecimal
                                : p.listLevel == 1 ? QTextListFormat::ListDisc
                                : p.listLevel == 2 ? QTextListFormat::ListCircle
                                                   : QTextListFormat::ListSquare);
                format.setIndent(p.listLevel);
                lists.insert(key, cursor.createList(format));
            }
        }

        for (const auto &run : p.runs) {
            if (run.text.isEmpty())
                continue;
            QTextCharFormat format = base;
            format.merge(run.format);
            cursor.insertText(run.text, format);
        }
    }

    void table(const RichTable &t, QTextCursor &cursor, bool &first) {
        int columns = 0;
        for (const auto &row : t.rows)
            columns = qMax(columns, int(row.size()));
        if (t.rows.isEmpty() || columns == 0)
            return;
        if (!first)
            cursor.insertBlock();
        QTextTableFormat format;
        format.setBorder(1);
        format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
        format.setBorderCollapse(true);
        format.setCellPadding(4);
        format.setCellSpacing(0);
        format.setWidth(QTextLength(QTextLength::PercentageLength, 100));
        QTextTable *table = cursor.insertTable(int(t.rows.size()), columns, format);
        for (int r = 0; r < t.rows.size(); ++r)
            for (int c = 0; c < t.rows[r].size(); ++c) {
                QTextCursor cell = table->cellAt(r, c).firstCursorPosition();
                bool cellFirst = true;
                for (const auto &block : t.rows[r][c])
                    paragraph(block.paragraph, cell, cellFirst);
            }
        // A table is always followed by a block; the next paragraph fills it.
        cursor = QTextCursor(document);
        cursor.movePosition(QTextCursor::End);
        first = true;
    }
};
} // namespace

void buildRichDocument(const QList<RichBlock> &blocks, QTextDocument *document) {
    document->clear();
    Builder builder{document, {}};
    QTextCursor cursor(document);
    cursor.beginEditBlock();
    bool first = true;
    for (const auto &block : blocks) {
        if (block.table)
            builder.table(*block.table, cursor, first);
        else
            builder.paragraph(block.paragraph, cursor, first);
    }
    cursor.endEditBlock();
}

QList<QTextBlock> cellBlocks(const QTextTableCell &cell) {
    QList<QTextBlock> blocks, filled;
    for (auto it = cell.begin(); !it.atEnd(); ++it)
        if (it.currentBlock().isValid())
            blocks << it.currentBlock();
    for (const auto &block : blocks)
        if (!block.text().trimmed().isEmpty())
            filled << block;
    return filled.isEmpty() && !blocks.isEmpty() ? QList<QTextBlock>{blocks.first()} : filled;
}

void copyDocument(const QTextDocument *from, QTextDocument *to) {
    to->clear();
    QTextCursor cursor(to);
    cursor.insertFragment(QTextDocumentFragment(from));
    // The fragment's first block merges into the empty one already there;
    // give it the source's first block format back.
    QTextCursor first(to);
    first.setBlockFormat(from->begin().blockFormat());
    if (from->begin().textList() == nullptr && first.currentList())
        first.currentList()->remove(first.block());
}
