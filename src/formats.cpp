#include "formats.h"

#include "docx.h"
#include "htmlwriter.h"
#include "markdownwriter.h"
#include "odt.h"
#include "richmodel.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QLocale>
#include <QPageSize>
#include <QPdfWriter>
#include <QSaveFile>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>
#include <QTextTable>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("Formats", text); }

// The display names, marked here so they reach the translation catalogs.
[[maybe_unused]] const char *const names[] = {
    QT_TRANSLATE_NOOP("Formats", "Plain text"),   QT_TRANSLATE_NOOP("Formats", "Markdown"),
    QT_TRANSLATE_NOOP("Formats", "HTML"),         QT_TRANSLATE_NOOP("Formats", "Word document"),
    QT_TRANSLATE_NOOP("Formats", "OpenDocument text"), QT_TRANSLATE_NOOP("Formats", "PDF"),
    QT_TRANSLATE_NOOP("Formats", "Rich text"),
};
} // namespace

const QList<Format> &Formats::all() {
    static const QList<Format> formats{
        {"txt", "Plain text", {"txt", "text", "log"}, Kind::Plain, true, false},
        {"md", "Markdown", {"md", "markdown", "mdown", "mkd"}, Kind::Markdown, true, false},
        {"html", "HTML", {"html", "htm", "xhtml"}, Kind::Html, true, false},
        {"docx", "Word document", {"docx"}, Kind::Rich, true, false},
        {"odt", "OpenDocument text", {"odt"}, Kind::Rich, true, false},
        {"pdf", "PDF", {"pdf"}, Kind::Rich, false, true},
    };
    return formats;
}

Format Formats::byId(const QString &id) {
    for (const auto &format : all())
        if (format.id == id)
            return format;
    return all().first();
}

QString Formats::idForPath(const QString &path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    for (const auto &format : all())
        if (format.extensions.contains(suffix))
            return format.id;
    return "txt";
}

QString Formats::displayName(const QString &id) {
    return QCoreApplication::translate("Formats", byId(id).name.toUtf8().constData());
}

QString Formats::kindName(Kind kind) {
    switch (kind) {
    case Kind::Plain: return tr("Plain text");
    case Kind::Markdown: return tr("Markdown");
    case Kind::Html: return tr("HTML");
    case Kind::Rich: return tr("Rich text");
    }
    return {};
}

QString Formats::defaultFormat(Kind kind) {
    switch (kind) {
    case Kind::Plain: return "txt";
    case Kind::Markdown: return "md";
    case Kind::Html: return "html";
    case Kind::Rich: return "docx";
    }
    return "txt";
}

QString Formats::defaultExtension(Kind kind) {
    return byId(defaultFormat(kind)).extensions.first();
}

bool Formats::isSourceKind(Kind kind) {
    return kind != Kind::Rich;
}

bool Formats::decodeText(const QByteArray &bytes, QString *text, TextStyle *style, QString *error) {
    *style = TextStyle();
    QByteArray data = bytes;
    if (data.startsWith("\xEF\xBB\xBF")) {
        style->bom = true;
        data = data.mid(3);
    } else if (data.startsWith("\xFF\xFE") || data.startsWith("\xFE\xFF")) {
        style->bom = true;
        style->encoding = data.startsWith("\xFF\xFE") ? "UTF-16LE" : "UTF-16BE";
        auto decoder = QStringDecoder(style->encoding == "UTF-16LE" ? QStringConverter::Utf16LE
                                                                    : QStringConverter::Utf16BE);
        *text = decoder(data.mid(2));
    }
    if (style->encoding == "UTF-8") {
        // NUL bytes don't occur in text; a file with them is binary, and
        // editing it as text would corrupt it on save.
        if (data.left(8192).contains('\0')) {
            *error = tr("This looks like a binary file, not text, so it wasn't opened.");
            return false;
        }
        QStringDecoder utf8(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
        *text = utf8(data);
        if (utf8.hasError()) {
            // Not valid UTF-8: older files are most often Latin-1, which can
            // decode anything, and saving writes them back the same way.
            style->encoding = "ISO-8859-1";
            *text = QString::fromLatin1(data);
        }
    }
    style->crlf = text->contains("\r\n");
    text->replace("\r\n", "\n");
    text->replace('\r', '\n');
    return true;
}

QByteArray Formats::encodeText(QString text, const TextStyle &style) {
    if (style.crlf)
        text.replace('\n', "\r\n");
    QByteArray out;
    if (style.encoding == "UTF-16LE" || style.encoding == "UTF-16BE") {
        const bool little = style.encoding == "UTF-16LE";
        QStringEncoder encoder(little ? QStringConverter::Utf16LE : QStringConverter::Utf16BE);
        out = little ? QByteArray("\xFF\xFE", 2) : QByteArray("\xFE\xFF", 2);
        out += QByteArray(encoder(text));
        return out;
    }
    if (style.encoding == "ISO-8859-1") {
        // Characters Latin-1 can't hold become '?', which is what any editor
        // does; the status bar shows the encoding so it's no surprise.
        return text.toLatin1();
    }
    if (style.bom)
        out = "\xEF\xBB\xBF";
    return out + text.toUtf8();
}

bool Formats::loadBytes(const QByteArray &bytes, const QString &formatId, Loaded *out, QString *error) {
    *out = Loaded();
    const Format format = byId(formatId);
    out->formatId = format.id;
    out->kind = format.kind;
    if (format.exportOnly) {
        *error = tr("%1 files can be exported, but not opened for editing.").arg(displayName(format.id));
        return false;
    }
    if (format.id == "docx" || format.id == "odt") {
        auto document = std::make_shared<QTextDocument>();
        const bool ok = format.id == "docx" ? Docx::read(bytes, document.get(), &out->warnings, error)
                                            : Odt::read(bytes, document.get(), &out->warnings, error);
        if (!ok)
            return false;
        out->content = document->toHtml();
        out->document = document;
        return true;
    }
    return decodeText(bytes, &out->content, &out->style, error);
}

bool Formats::load(const QString &path, Loaded *out, QString *error) {
    QFile file(path);
    if (!file.exists()) {
        *error = tr("%1 doesn't exist.").arg(path);
        return false;
    }
    if (QFileInfo(path).isDir()) {
        *error = tr("%1 is a folder, not a file.").arg(path);
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        *error = tr("Couldn't read %1: %2").arg(path, file.errorString());
        return false;
    }
    if (file.size() > 64ll * 1024 * 1024) {
        *error = tr("%1 is larger than 64 MB, too large to edit here.").arg(path);
        return false;
    }
    return loadBytes(file.readAll(), idForPath(path), out, error);
}

void Formats::render(Kind kind, const QString &content, QTextDocument *document) {
    switch (kind) {
    case Kind::Plain: document->setPlainText(content); break;
    case Kind::Markdown: {
        document->setMarkdown(content, QTextDocument::MarkdownDialectGitHub);
        // Qt's importer paints links in the palette's color at import time;
        // leave them uncolored so the reader's link color (or the theme's) applies.
        QList<QPair<int, int>> links;
        for (QTextBlock block = document->begin(); block.isValid(); block = block.next())
            for (auto it = block.begin(); !it.atEnd(); ++it)
                if (it.fragment().isValid() && it.fragment().charFormat().isAnchor())
                    links.append({it.fragment().position(), it.fragment().position() + it.fragment().length()});
        QTextCursor cursor(document);
        for (const auto &[from, to] : links) {
            cursor.setPosition(from);
            cursor.setPosition(to, QTextCursor::KeepAnchor);
            QTextCharFormat format = cursor.charFormat();
            format.clearForeground();
            cursor.setCharFormat(format);
        }
        break;
    }
    case Kind::Html:
    case Kind::Rich: document->setHtml(content); break;
    }
}

QString Formats::plainText(const QTextDocument *document, bool spaceParagraphs) {
    QStringList lines;
    QTextBlock previous;
    auto blockText = [](const QTextBlock &block) {
        QString line = block.text();
        line.replace(QChar::LineSeparator, '\n').replace(QChar::Nbsp, ' ');
        line.remove(QChar::ObjectReplacementCharacter);
        if (const QTextList *list = block.textList()) {
            const QString indent((qMax(1, list->format().indent()) - 1) * 2, ' ');
            const bool bullet = list->format().style() > QTextListFormat::ListDecimal;
            line = indent + (bullet ? QString(QChar(0x2022)) : list->itemText(block)) + ' ' + line;
        }
        return line;
    };
    auto gap = [&](const QTextBlock &block) {
        if (!previous.isValid() || !spaceParagraphs)
            return;
        const bool bothListed = block.textList() && previous.textList();
        const bool bothCode = block.blockFormat().nonBreakableLines() && previous.blockFormat().nonBreakableLines();
        if (!bothListed && !bothCode)
            lines << QString();
    };
    // Tables come out a row per line, cells separated by tabs.
    std::function<void(QTextFrame *)> walk = [&](QTextFrame *frame) {
        for (auto it = frame->begin(); !it.atEnd(); ++it) {
            if (QTextFrame *child = it.currentFrame()) {
                auto *table = qobject_cast<QTextTable *>(child);
                if (!table) {
                    walk(child);
                    continue;
                }
                if (previous.isValid())
                    lines << QString();
                for (int r = 0; r < table->rows(); ++r) {
                    QStringList cells;
                    for (int c = 0; c < table->columns(); ++c) {
                        const QTextTableCell cell = table->cellAt(r, c);
                        QStringList parts;
                        if (cell.row() == r && cell.column() == c)
                            for (const auto &block : cellBlocks(cell))
                                parts << blockText(block);
                        cells << parts.join(' ');
                    }
                    lines << cells.join('\t');
                }
                previous = QTextBlock();
                lines << QString();
            } else if (it.currentBlock().isValid()) {
                const QTextBlock block = it.currentBlock();
                gap(block);
                lines << blockText(block);
                previous = block;
            }
        }
    };
    walk(document->rootFrame());
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();
    // A blank line after a table and another before the next paragraph is one too many.
    QStringList out;
    for (const auto &line : lines)
        if (!(line.isEmpty() && !out.isEmpty() && out.last().isEmpty()))
            out << line;
    return out.join('\n') + '\n';
}

QString Formats::convert(Kind from, const QString &content, Kind to, const QString &title) {
    if (from == to)
        return content;
    QTextDocument document;
    render(from, content, &document);
    switch (to) {
    case Kind::Plain:
        return plainText(&document, from == Kind::Markdown || from == Kind::Html);
    case Kind::Markdown:
        if (from == Kind::Plain)
            return content;
        return MarkdownWriter::fromDocument(&document);
    case Kind::Html:
        if (from == Kind::Plain)
            return HtmlWriter::fromPlainText(content, title);
        return HtmlWriter::fromDocument(&document, title);
    case Kind::Rich:
        return document.toHtml();
    }
    return content;
}

bool Formats::isLossy(Kind kind, const QString &formatId) {
    if (formatId == "txt")
        return kind != Kind::Plain;
    if (formatId == "md")
        return kind == Kind::Html || kind == Kind::Rich;
    return false;
}

bool Formats::encode(Kind kind, const QString &content, const QString &formatId, QByteArray *out, QString *error,
                     const TextStyle &style, const QString &title, const QTextDocument *richDocument) {
    const Format format = byId(formatId);
    if (format.id == "txt" || format.id == "md" || format.id == "html") {
        const Kind target = format.id == "txt" ? Kind::Plain : format.id == "md" ? Kind::Markdown : Kind::Html;
        QString text;
        if (kind == Kind::Rich && richDocument && target != Kind::Rich) {
            text = target == Kind::Plain ? plainText(richDocument, false)
                 : target == Kind::Markdown ? MarkdownWriter::fromDocument(richDocument)
                                            : HtmlWriter::fromDocument(richDocument, title);
        } else {
            text = convert(kind, content, target, title);
        }
        *out = encodeText(text, style);
        return true;
    }

    // Office formats and PDF are written from a rendered document.
    std::unique_ptr<QTextDocument> owned;
    const QTextDocument *document = richDocument;
    if (kind != Kind::Rich || !document) {
        owned = std::make_unique<QTextDocument>();
        if (kind == Kind::Plain && format.id == "pdf")
            owned->setDefaultFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        render(kind, content, owned.get());
        document = owned.get();
    }
    if (format.id == "docx") {
        *out = Docx::write(document);
        return true;
    }
    if (format.id == "odt")
        return Odt::write(document, out, error);
    if (format.id == "pdf") {
        QBuffer buffer(out);
        buffer.open(QIODevice::WriteOnly);
        QPdfWriter pdf(&buffer);
        pdf.setTitle(title);
        pdf.setCreator("Quill");
        pdf.setResolution(300);
        const QLocale::Territory territory = QLocale().territory();
        const bool letter = territory == QLocale::UnitedStates || territory == QLocale::Canada ||
                            territory == QLocale::Mexico;
        pdf.setPageSize(QPageSize(letter ? QPageSize::Letter : QPageSize::A4));
        pdf.setPageMargins(QMarginsF(20, 20, 20, 20), QPageLayout::Millimeter);
        // print() lays out a copy at page size; the editor's own layout
        // (and theme colors) stay untouched.
        std::unique_ptr<QTextDocument> copy(document->clone());
        copy->print(&pdf);
        return true;
    }
    *error = tr("Unknown format %1.").arg(formatId);
    return false;
}

bool Formats::writeFile(const QString &path, const QByteArray &bytes, QString *error) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        *error = tr("Couldn't write %1: %2").arg(path, file.errorString());
        return false;
    }
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        *error = tr("Couldn't write %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}
