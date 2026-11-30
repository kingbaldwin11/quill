#pragma once

#include <QString>

class QTextDocument;

// Clean, semantic HTML (h1, p, ul, strong, a, table...) with a small
// readable stylesheet, rather than Qt's toHtml(), which styles every
// paragraph inline and is hard to edit by hand afterwards.
namespace HtmlWriter {

QString fromDocument(const QTextDocument *document, const QString &title, const QString &css = {});
QString fromPlainText(const QString &text, const QString &title);
QString escape(const QString &text);

} // namespace HtmlWriter
