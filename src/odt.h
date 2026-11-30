#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

class QTextDocument;

// OpenDocument Text (.odt). Reading parses content.xml and its styles into a
// QTextDocument; writing goes through Qt's own ODF writer.
namespace Odt {

bool read(const QByteArray &bytes, QTextDocument *document, QStringList *warnings, QString *error);
bool write(const QTextDocument *document, QByteArray *bytes, QString *error);

} // namespace Odt
