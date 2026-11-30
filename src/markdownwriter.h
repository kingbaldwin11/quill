#pragma once

#include <QString>

class QTextDocument;

// GitHub-flavored Markdown from a QTextDocument: headings, emphasis, code
// spans and fenced blocks, quotes, nested lists, links, tables, and rules.
// Qt's toMarkdown() leaves code fences open across tables and pads list
// markers; this writes what a person would.
namespace MarkdownWriter {

QString fromDocument(const QTextDocument *document);

} // namespace MarkdownWriter
