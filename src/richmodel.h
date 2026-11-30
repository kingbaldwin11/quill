#pragma once

#include <QList>
#include <QString>
#include <QTextCharFormat>
#include <memory>

class QTextDocument;

// What the .docx and .odt readers parse into before it becomes a
// QTextDocument: paragraphs of formatted runs, and tables of them. Both
// readers share the one builder, so lists, headings, and tables come out the
// same whichever office format they came from.
struct RichRun {
    QString text;
    QTextCharFormat format;
};

struct RichTable;

struct RichParagraph {
    QList<RichRun> runs;
    int heading = 0;
    bool hasAlignment = false;
    Qt::Alignment alignment;
    // A list item when listLevel > 0; items sharing listKey and level number
    // on together, even with other paragraphs between them.
    QString listKey;
    int listLevel = 0;
    bool ordered = false;
    int indent = 0;
    bool code = false;
    bool quote = false;
};

struct RichBlock {
    RichParagraph paragraph;
    std::shared_ptr<RichTable> table;
};

struct RichTable {
    // rows, then cells, then the cell's paragraphs.
    QList<QList<QList<RichBlock>>> rows;
};

void buildRichDocument(const QList<RichBlock> &blocks, QTextDocument *document);

class QTextBlock;
class QTextTableCell;
// The paragraphs worth writing out of a table cell. Qt's Markdown import
// leaves an empty paragraph in the first cell, which would otherwise come out
// as a blank line in it.
QList<QTextBlock> cellBlocks(const QTextTableCell &cell);
// Replaces everything in `to` with `from`, block formats included (quotes,
// code blocks, headings), which a trip through HTML would lose.
void copyDocument(const QTextDocument *from, QTextDocument *to);
