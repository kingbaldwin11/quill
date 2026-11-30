#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <memory>

class QTextDocument;

// How a document is edited. Plain, Markdown, and Html are edited as source
// text; Rich is edited as formatted text (bold you see, not ** you type).
enum class Kind { Plain = 0, Markdown = 1, Html = 2, Rich = 3 };

struct Format {
    QString id;             // txt, md, html, docx, odt, pdf
    QString name;           // English; Formats::displayName translates it
    QStringList extensions; // first is the default
    Kind kind;              // how a file of this format opens
    bool readable;
    bool exportOnly;        // PDF: written, never opened or saved into
};

namespace Formats {

const QList<Format> &all();
Format byId(const QString &id);
// The format a path's extension says, or "txt" for anything else, which
// covers source code, config, logs, and other plain text.
QString idForPath(const QString &path);
QString displayName(const QString &id);
QString kindName(Kind kind);
QString defaultExtension(Kind kind);
QString defaultFormat(Kind kind);
bool isSourceKind(Kind kind);

// Text files keep their encoding, byte-order mark, and line endings across a
// save, so editing a CRLF or Latin-1 file doesn't rewrite every line.
struct TextStyle {
    QString encoding = "UTF-8";
    bool bom = false;
    bool crlf = false;
};
bool decodeText(const QByteArray &bytes, QString *text, TextStyle *style, QString *error);
QByteArray encodeText(QString text, const TextStyle &style);

struct Loaded {
    Kind kind = Kind::Plain;
    QString formatId = "txt";
    QString content; // source text, or Qt HTML for Rich
    // Office files keep their parsed document too: HTML can't carry quotes
    // and code blocks through, a QTextDocument can.
    std::shared_ptr<QTextDocument> document;
    TextStyle style;
    QStringList warnings;
};
bool load(const QString &path, Loaded *out, QString *error);
bool loadBytes(const QByteArray &bytes, const QString &formatId, Loaded *out, QString *error);

// Content is a kind plus a string: source text for the source kinds, Qt
// HTML for Rich. Every conversion goes through a QTextDocument.
void render(Kind kind, const QString &content, QTextDocument *document);
QString convert(Kind from, const QString &content, Kind to, const QString &title = {});
// Plain text of rendered content: list markers kept, paragraphs spaced.
QString plainText(const QTextDocument *document, bool spaceParagraphs);

// The bytes of a file in formatId. richDocument, when given, is the live
// document for Rich content and saves a round trip through HTML.
bool encode(Kind kind, const QString &content, const QString &formatId, QByteArray *out, QString *error,
            const TextStyle &style = {}, const QString &title = {}, const QTextDocument *richDocument = nullptr);
// Written beside the target and renamed over it, so a failed save never
// leaves half a file.
bool writeFile(const QString &path, const QByteArray &bytes, QString *error);
// Whether writing kind content as formatId throws formatting away.
bool isLossy(Kind kind, const QString &formatId);

} // namespace Formats
