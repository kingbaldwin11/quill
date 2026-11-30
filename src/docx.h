#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

class QTextDocument;

// Word documents (.docx, Office Open XML), read into and written from a
// QTextDocument: paragraphs, headings, bold/italic/underline/strike, fonts,
// sizes, colors, highlights, alignment, lists, links, and tables. Images and
// other embedded objects are reported as warnings rather than dropped
// silently.
namespace Docx {

bool read(const QByteArray &bytes, QTextDocument *document, QStringList *warnings, QString *error);
QByteArray write(const QTextDocument *document);

} // namespace Docx
