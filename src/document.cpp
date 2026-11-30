#include "document.h"

#include "highlighter.h"
#include "richmodel.h"
#include "htmlwriter.h"
#include "markdownwriter.h"
#include "theme.h"

#include <QAbstractTextDocumentLayout>
#include <QCollator>
#include <QFileInfo>
#include <QFontDatabase>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextList>
#include <QTextTable>

namespace {
bool isMonospace(const QTextCharFormat &format) {
    if (format.fontFixedPitch())
        return true;
    const QString family = format.fontFamilies().toStringList().value(0).toLower();
    return family.contains("mono") || family.contains("courier");
}

QString htmlTag(int level) { return "h" + QString::number(level); }
} // namespace

Document::Document(Theme *theme, QObject *parent)
    : QObject(parent), m_theme(theme), m_own(new QTextDocument(this)), m_doc(m_own),
      m_highlighter(new Highlighter(m_own)) {
    m_statsTimer.setSingleShot(true);
    m_statsTimer.setInterval(250);
    connect(&m_statsTimer, &QTimer::timeout, this, &Document::refreshStats);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        // Editors and sync tools replace files in steps; look once they're done.
        QTimer::singleShot(250, this, &Document::checkDisk);
    });
    if (m_theme)
        connect(m_theme, &Theme::changed, this, &Document::updatePalette);
    updatePalette();
    attachDocument(m_own);
}

Document::~Document() = default;

// ------------------------------------------------------------ attachment

void Document::attachDocument(QTextDocument *document) {
    // Rich text moves over as a document copy, so nothing is lost on the way.
    QTextDocument *previousDoc = m_doc;
    const QString carried = content();
    std::unique_ptr<QTextDocument> richCopy;
    if (m_kind == Kind::Rich && previousDoc && previousDoc != document) {
        richCopy.reset(new QTextDocument);
        copyDocument(previousDoc, richCopy.get());
    }
    const bool wasModified = m_doc ? m_doc->isModified() : false;
    for (const auto &connection : m_connections)
        disconnect(connection);
    m_connections.clear();

    m_doc = document;
    m_highlighter->setDocument(m_doc);
    m_connections << connect(m_doc, &QTextDocument::modificationChanged, this, &Document::modifiedChanged);
    m_connections << connect(m_doc, &QTextDocument::contentsChanged, this, [this] {
        m_statsTimer.start();
        updateFormatState();
    });
    m_connections << connect(m_doc, &QTextDocument::blockCountChanged, this, &Document::statsChanged);
    m_connections << connect(m_doc, &QTextDocument::contentsChange, this, [this](int position, int, int added) {
        // Formatting picked with nothing selected applies to what's typed
        // next. Applied after the editor finishes its own edit.
        if (!m_hasPending || added <= 0 || position != m_pendingPosition)
            return;
        const QTextCharFormat format = m_pending;
        m_hasPending = false;
        QTimer::singleShot(0, this, [this, position, added, format] {
            if (position + added >= m_doc->characterCount())
                return;
            QTextCursor cursor(m_doc);
            cursor.setPosition(position);
            cursor.setPosition(position + added, QTextCursor::KeepAnchor);
            cursor.setCharFormat(format);
            updateFormatState();
        });
    });

    if (m_doc != m_own || !carried.isEmpty()) {
        applyContent(m_kind, carried, richCopy.get());
        m_doc->setModified(wasModified);
    }
    updateHighlighter();
    refreshStats();
    updateFormatState();
}

void Document::setTextDocument(QQuickTextDocument *document) {
    if (document == m_quick)
        return;
    m_quick = document;
    attachDocument(document && document->textDocument() ? document->textDocument() : m_own);
    emit textDocumentChanged();
}

// ------------------------------------------------------------ content

void Document::applyContent(Kind kind, const QString &content, const QTextDocument *rich) {
    const bool changed = kind != m_kind;
    m_kind = kind;
    // The editor switches between plain and rich text on this signal, which
    // rewrites what it holds; the content is set after, so it wins.
    if (changed)
        emit kindChanged();
    m_hasPending = false;
    if (Formats::isSourceKind(kind))
        m_doc->setPlainText(content);
    else if (rich)
        copyDocument(rich, m_doc);
    else
        m_doc->setHtml(content);
    if (kind == Kind::Rich)
        settleRichLayout();
    // Loading starts a fresh history: undo never goes back past the load.
    m_doc->clearUndoRedoStacks();
    updateHighlighter();
    refreshStats();
    updateFormatState();
    emit contentReplaced();
}

// Paragraphs that came without spacing (plain text, Word's defaults) get
// some room between them, quotes get their indent, and lists a modest step,
// so rich text reads like a page rather than a wall of lines.
void Document::settleRichLayout() {
    m_doc->setIndentWidth(28);
    QTextCursor cursor(m_doc);
    cursor.beginEditBlock();
    for (QTextBlock block = m_doc->begin(); block.isValid(); block = block.next()) {
        QTextBlockFormat format = block.blockFormat();
        bool changed = false;
        const bool code = format.nonBreakableLines() || format.hasProperty(QTextFormat::BlockCodeFence);
        if (!format.hasProperty(QTextFormat::BlockBottomMargin) && !block.textList() && !code) {
            format.setBottomMargin(format.headingLevel() ? 4 : 8);
            changed = true;
        }
        if (format.headingLevel() && !format.hasProperty(QTextFormat::BlockTopMargin)) {
            format.setTopMargin(12);
            changed = true;
        }
        if (format.property(QTextFormat::BlockQuoteLevel).toInt() > 0 && format.leftMargin() <= 0) {
            format.setLeftMargin(24);
            changed = true;
        }
        if (changed)
            QTextCursor(block).setBlockFormat(format);
    }
    cursor.endEditBlock();
}

void Document::setContent(Kind kind, const QString &content, const QTextDocument *rich) {
    applyContent(kind, content, rich);
    m_doc->setModified(false);
}

QString Document::content() const {
    if (!m_doc)
        return {};
    return Formats::isSourceKind(m_kind) ? m_doc->toPlainText() : m_doc->toHtml();
}

bool Document::isEmptyUntitled() const {
    return m_path.isEmpty() && !modified() && m_doc->isEmpty();
}

bool Document::loadFile(const QString &path, QString *error) {
    Formats::Loaded loaded;
    if (!Formats::load(path, &loaded, error))
        return false;
    m_style = loaded.style;
    emit textStyleChanged();
    setPath(QFileInfo(path).absoluteFilePath());
    setFormatId(loaded.formatId);
    setContent(loaded.kind, loaded.content, loaded.document.get());
    if (!loaded.warnings.isEmpty())
        setMessage(loaded.warnings.join(' '));
    else
        clearMessage();
    watch();
    return true;
}

void Document::setUntitled(Kind kind, int number) {
    m_untitled = number;
    setFormatId(Formats::defaultFormat(kind));
    setContent(kind, {});
    emit pathChanged();
}

bool Document::reload() {
    if (m_path.isEmpty())
        return false;
    QString error;
    const int cursor = m_cursor;
    if (!loadFile(m_path, &error)) {
        setMessage(error, true);
        return false;
    }
    m_changedOnDisk = false;
    emit changedOnDiskChanged();
    const int position = qMin(cursor, m_doc->characterCount() - 1);
    emit selectRequested(position, position);
    return true;
}

void Document::keepMine() {
    m_changedOnDisk = false;
    emit changedOnDiskChanged();
    // The next save overwrites what's on disk, which is what keeping means.
    const QFileInfo info(m_path);
    m_savedTime = info.lastModified();
    m_savedSize = info.size();
}

QString Document::title() const {
    if (!m_path.isEmpty())
        return QFileInfo(m_path).fileName();
    if (!m_suggestedName.isEmpty())
        return m_suggestedName;
    return m_untitled > 1 ? tr("Untitled %1").arg(m_untitled) : tr("Untitled");
}

QString Document::folder() const {
    return m_path.isEmpty() ? QString() : QFileInfo(m_path).absolutePath();
}

QString Document::suggestedName() const {
    if (!m_suggestedName.isEmpty())
        return m_suggestedName;
    if (!m_path.isEmpty())
        return QFileInfo(m_path).fileName();
    // A document's first heading or line makes a better name than "Untitled".
    QString first;
    for (QTextBlock block = m_doc->begin(); block.isValid() && first.isEmpty(); block = block.next())
        first = block.text().trimmed();
    first.remove(QRegularExpression(R"(^#+\s*|<[^>]*>|[\\/:*?"<>|]+)"));
    first = first.left(40).trimmed();
    if (first.isEmpty())
        first = tr("Untitled");
    return first + '.' + Formats::byId(m_formatId).extensions.first();
}

void Document::setPath(const QString &path) {
    if (path == m_path && m_suggestedName.isEmpty())
        return;
    m_path = path;
    m_suggestedName.clear();
    updateHighlighter();
    emit pathChanged();
}

void Document::setFormatId(const QString &id) {
    if (id == m_formatId)
        return;
    m_formatId = id;
    emit formatChanged();
}

bool Document::modified() const {
    return m_doc && m_doc->isModified();
}

void Document::setCrlf(bool crlf) {
    if (crlf == m_style.crlf)
        return;
    m_style.crlf = crlf;
    m_doc->setModified(true);
    emit textStyleChanged();
}

void Document::setMessage(const QString &message, bool error) {
    m_message = message;
    m_messageIsError = error;
    emit messageChanged();
}

void Document::clearMessage() {
    if (m_message.isEmpty())
        return;
    m_message.clear();
    m_messageIsError = false;
    emit messageChanged();
}

// ------------------------------------------------------------ saving

bool Document::writeTo(const QString &path, const QString &formatId, bool exporting) {
    QByteArray bytes;
    QString error;
    const Format target = Formats::byId(formatId);
    // A text file keeps its encoding and line endings; a new or converted
    // one is UTF-8 with Unix line endings.
    Formats::TextStyle style;
    if (target.kind == m_kind && !exporting)
        style = m_style;
    QString exportTitle = QFileInfo(path).completeBaseName();
    if (!Formats::encode(m_kind, content(), formatId, &bytes, &error, style, exportTitle,
                         m_kind == Kind::Rich ? m_doc : nullptr)) {
        setMessage(error, true);
        return false;
    }
    if (!m_path.isEmpty())
        m_watcher.removePath(m_path);
    const bool ok = Formats::writeFile(path, bytes, &error);
    if (!ok) {
        setMessage(error, true);
        watch();
        return false;
    }
    return true;
}

bool Document::save() {
    if (m_path.isEmpty())
        return false;
    if (!writeTo(m_path, m_formatId, false))
        return false;
    m_doc->setModified(false);
    watch();
    clearMessage();
    emit saved(m_path);
    return true;
}

bool Document::saveAs(const QString &path, const QString &formatId) {
    const Format target = Formats::byId(formatId);
    if (target.exportOnly)
        return exportTo(path, formatId);
    if (!writeTo(path, formatId, target.kind != m_kind))
        return false;
    // The tab now is that file, so it takes on the file's kind: Markdown
    // saved as .docx keeps editing as rich text, the way it was written.
    if (target.kind != m_kind) {
        const QString converted = Formats::convert(m_kind, content(), target.kind, QFileInfo(path).completeBaseName());
        m_style = Formats::TextStyle();
        emit textStyleChanged();
        if (m_kind == Kind::Rich && target.kind != Kind::Rich) {
            // Same text the file got, straight from the live document.
            QByteArray bytes;
            QString error;
            Formats::encode(m_kind, content(), formatId, &bytes, &error, {}, QFileInfo(path).completeBaseName(), m_doc);
            QString text;
            Formats::TextStyle style;
            Formats::decodeText(bytes, &text, &style, &error);
            applyContent(target.kind, text);
        } else {
            applyContent(target.kind, converted);
        }
    }
    setFormatId(formatId);
    m_path.clear();
    setPath(QFileInfo(path).absoluteFilePath());
    m_doc->setModified(false);
    watch();
    clearMessage();
    emit saved(m_path);
    return true;
}

bool Document::exportTo(const QString &path, const QString &formatId) {
    if (!writeTo(path, formatId, true))
        return false;
    watch();
    setMessage(tr("Exported %1 as %2.").arg(QFileInfo(path).fileName(), Formats::displayName(formatId)));
    return true;
}

void Document::convertTo(int kindValue) {
    const Kind kind = Kind(qBound(0, kindValue, 3));
    if (kind == m_kind)
        return;
    const QString name = QFileInfo(title()).completeBaseName();
    QString converted;
    if (m_kind == Kind::Rich) {
        converted = kind == Kind::Plain      ? Formats::plainText(m_doc, false)
                  : kind == Kind::Markdown   ? MarkdownWriter::fromDocument(m_doc)
                                             : HtmlWriter::fromDocument(m_doc, name);
    } else {
        converted = Formats::convert(m_kind, content(), kind, name);
    }
    applyContent(kind, converted);
    m_doc->setModified(true);

    // The file on disk is still the old format, so this document no longer
    // saves into it: Save asks where, suggesting the same name.
    if (Formats::byId(m_formatId).kind != kind) {
        const QString suggested = name + '.' + Formats::defaultExtension(kind);
        setFormatId(Formats::defaultFormat(kind));
        if (!m_path.isEmpty())
            m_watcher.removePath(m_path);
        m_path.clear();
        m_suggestedName = suggested;
        updateHighlighter();
        emit pathChanged();
    }
    setMessage(tr("Converted to %1. Save to choose where it goes.").arg(Formats::kindName(kind)));
}

void Document::watch() {
    if (m_path.isEmpty())
        return;
    if (!m_watcher.files().contains(m_path))
        m_watcher.addPath(m_path);
    const QFileInfo info(m_path);
    m_savedTime = info.lastModified();
    m_savedSize = info.size();
}

void Document::checkDisk() {
    if (m_path.isEmpty())
        return;
    const QFileInfo info(m_path);
    if (!info.exists()) {
        setMessage(tr("%1 was deleted or moved on disk. Save to write it again.").arg(info.fileName()), true);
        m_doc->setModified(true);
        return;
    }
    // A replace drops the watch; put it back.
    if (!m_watcher.files().contains(m_path))
        m_watcher.addPath(m_path);
    if (info.lastModified() == m_savedTime && info.size() == m_savedSize)
        return;
    if (!modified()) {
        reload();
        setMessage(tr("Reloaded: %1 changed on disk.").arg(info.fileName()));
        return;
    }
    m_changedOnDisk = true;
    emit changedOnDiskChanged();
}

// ------------------------------------------------------------ theme + highlighting

void Document::updateHighlighter() {
    m_highlighter->setMode(Highlighter::modeForPath(m_path.isEmpty() ? m_suggestedName : m_path, int(m_kind)));
}

void Document::updatePalette() {
    Highlighter::Palette palette;
    if (m_theme) {
        palette = {m_theme->accent(), m_theme->muted(), m_theme->dimForeground(), m_theme->red(), m_theme->green(),
                   m_theme->yellow(), m_theme->blue(), m_theme->magenta(), m_theme->cyan(), m_theme->orange(),
                   m_theme->lighterBackground()};
    } else {
        palette = {QColor("#FFD60A"), Qt::darkGray, Qt::gray, Qt::red, Qt::green, Qt::yellow, Qt::blue,
                   Qt::magenta, Qt::cyan, QColor("orange"), QColor("#222")};
    }
    m_highlighter->setPalette(palette);
}

// ------------------------------------------------------------ cursor + stats

void Document::setCursorPosition(int position) {
    if (position == m_cursor)
        return;
    m_cursor = position;
    if (m_hasPending && position != m_pendingPosition)
        QTimer::singleShot(0, this, [this] {
            if (m_cursor != m_pendingPosition) {
                m_hasPending = false;
                updateFormatState();
            }
        });
    updateFormatState();
    emit cursorChanged();
}

void Document::setSelectionStart(int position) {
    if (position == m_selectionStart)
        return;
    m_selectionStart = position;
    updateFormatState();
    emit cursorChanged();
}

void Document::setSelectionEnd(int position) {
    if (position == m_selectionEnd)
        return;
    m_selectionEnd = position;
    updateFormatState();
    emit cursorChanged();
}

int Document::line() const {
    return m_doc->findBlock(m_cursor).blockNumber() + 1;
}

int Document::column() const {
    const QTextBlock block = m_doc->findBlock(m_cursor);
    return m_cursor - block.position() + 1;
}

int Document::lineCount() const {
    return m_doc->blockCount();
}

int Document::positionOfLine(int line) const {
    const QTextBlock block = m_doc->findBlockByNumber(qBound(1, line, m_doc->blockCount()) - 1);
    return block.position();
}

void Document::refreshStats() {
    const QString text = m_doc->toPlainText();
    static const QRegularExpression word(R"([\p{L}\p{N}][\p{L}\p{N}'’_-]*)");
    int words = 0;
    for (auto it = word.globalMatch(text); it.hasNext(); it.next())
        ++words;
    m_words = words;
    m_characters = int(text.size());
    emit statsChanged();
}

QTextCursor Document::selectionCursor() const {
    QTextCursor cursor(m_doc);
    const int last = m_doc->characterCount() - 1;
    const int start = qBound(0, qMin(m_selectionStart, m_selectionEnd), last);
    const int end = qBound(0, qMax(m_selectionStart, m_selectionEnd), last);
    if (start == end) {
        cursor.setPosition(qBound(0, m_cursor, last));
        return cursor;
    }
    // Keep the anchor where the user started, so the selection's direction survives.
    if (m_cursor == start) {
        cursor.setPosition(end);
        cursor.setPosition(start, QTextCursor::KeepAnchor);
    } else {
        cursor.setPosition(start);
        cursor.setPosition(end, QTextCursor::KeepAnchor);
    }
    return cursor;
}

QString Document::currentLineText() const {
    return m_doc->findBlock(m_cursor).text();
}

void Document::replaceCurrentLine(const QString &text) {
    const QTextBlock block = m_doc->findBlock(m_cursor);
    QTextCursor cursor(block);
    cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    cursor.insertText(text);
    emit selectRequested(cursor.position(), cursor.position());
}

QString Document::selectedText() const {
    return selectionCursor().selectedText().replace(QChar::ParagraphSeparator, '\n');
}

void Document::updateFormatState() {
    QTextCharFormat state;
    int alignment = AlignLeft, heading = 0, list = NoList;
    if (m_kind == Kind::Rich && m_doc) {
        QTextCursor cursor = selectionCursor();
        if (cursor.hasSelection()) {
            // The format of the selection's first character, as word
            // processors show it.
            QTextCursor first(m_doc);
            first.setPosition(cursor.selectionStart() + 1);
            state = first.charFormat();
        } else {
            state = m_hasPending ? m_pending : cursor.charFormat();
        }
        const QTextBlockFormat block = cursor.blockFormat();
        const Qt::Alignment a = block.alignment() & Qt::AlignHorizontal_Mask;
        alignment = a & Qt::AlignHCenter ? AlignCenter : a & Qt::AlignRight ? AlignRight
                  : a & Qt::AlignJustify ? AlignJustify : AlignLeft;
        heading = block.headingLevel();
        if (const QTextList *l = cursor.currentList())
            list = l->format().style() <= QTextListFormat::ListDecimal ? Numbers : Bullets;
    } else if (m_doc) {
        // In source, the line's own prefix says what it is.
        const QString text = m_doc->findBlock(m_cursor).text();
        static const QRegularExpression headingLine(R"(^\s{0,3}(#{1,6})\s)");
        static const QRegularExpression bullet(R"(^\s*[-*+]\s)");
        static const QRegularExpression number(R"(^\s*\d+[.)]\s)");
        if (m_kind == Kind::Markdown) {
            const auto match = headingLine.match(text);
            heading = match.hasMatch() ? int(match.capturedLength(1)) : 0;
            list = bullet.match(text).hasMatch() ? Bullets : number.match(text).hasMatch() ? Numbers : NoList;
        }
    }
    if (state != m_state || alignment != m_alignment || heading != m_heading || list != m_list) {
        m_state = state;
        m_alignment = alignment;
        m_heading = heading;
        m_list = list;
        emit formatStateChanged();
    }
}

bool Document::code() const { return isMonospace(m_state); }

QString Document::fontFamily() const {
    const QStringList families = m_state.fontFamilies().toStringList();
    return families.isEmpty() ? m_doc->defaultFont().family() : families.first();
}

qreal Document::fontSize() const {
    if (m_state.hasProperty(QTextFormat::FontPointSize) && m_state.fontPointSize() > 0)
        return m_state.fontPointSize();
    const QFont font = m_doc->defaultFont();
    return font.pointSizeF() > 0 ? font.pointSizeF() : font.pixelSize() * 0.75;
}

QColor Document::textColor() const {
    return m_state.hasProperty(QTextFormat::ForegroundBrush) ? m_state.foreground().color() : QColor();
}

// ------------------------------------------------------------ formatting helpers

void Document::modifyCharFormat(const std::function<void(QTextCharFormat &)> &change) {
    QTextCursor cursor = selectionCursor();
    if (!cursor.hasSelection()) {
        QTextCharFormat format = m_hasPending ? m_pending : cursor.charFormat();
        change(format);
        m_pending = format;
        m_hasPending = true;
        m_pendingPosition = cursor.position();
        updateFormatState();
        return;
    }
    const int start = cursor.selectionStart(), end = cursor.selectionEnd();
    // Each fragment keeps the properties not being changed (a bold toggle
    // leaves sizes and colors alone). Ranges are gathered first, since
    // changing formats splits and merges the fragments being walked.
    struct Range { int from, to; QTextCharFormat format; };
    QList<Range> ranges;
    for (QTextBlock block = m_doc->findBlock(start); block.isValid() && block.position() <= end; block = block.next())
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            const int from = qMax(start, fragment.position());
            const int to = qMin(end, fragment.position() + fragment.length());
            if (!fragment.isValid() || from >= to)
                continue;
            QTextCharFormat format = fragment.charFormat();
            change(format);
            ranges.append({from, to, format});
        }
    cursor.beginEditBlock();
    for (const auto &range : ranges) {
        QTextCursor part(m_doc);
        part.setPosition(range.from);
        part.setPosition(range.to, QTextCursor::KeepAnchor);
        part.setCharFormat(range.format);
    }
    cursor.endEditBlock();
    updateFormatState();
}

void Document::wrapSelection(const QString &open, const QString &close) {
    QTextCursor cursor = selectionCursor();
    const int start = cursor.selectionStart(), end = cursor.selectionEnd();
    const QString all = m_doc->toPlainText();
    cursor.beginEditBlock();
    if (start != end && all.mid(start - open.size(), open.size()) == open && all.mid(end, close.size()) == close &&
        start >= open.size()) {
        // Already wrapped from outside: unwrap.
        QTextCursor c(m_doc);
        c.setPosition(end);
        c.setPosition(end + int(close.size()), QTextCursor::KeepAnchor);
        c.removeSelectedText();
        c.setPosition(start - int(open.size()));
        c.setPosition(start, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        cursor.endEditBlock();
        emit selectRequested(start - int(open.size()), end - int(open.size()));
        return;
    }
    const QString selected = all.mid(start, end - start);
    if (selected.size() >= open.size() + close.size() && selected.startsWith(open) && selected.endsWith(close)) {
        const QString inner = selected.mid(open.size(), selected.size() - open.size() - close.size());
        cursor.insertText(inner);
        cursor.endEditBlock();
        emit selectRequested(start, start + int(inner.size()));
        return;
    }
    cursor.insertText(open + selected + close);
    cursor.endEditBlock();
    emit selectRequested(start + int(open.size()), start + int(open.size() + selected.size()));
}

void Document::prefixLines(const std::function<QString(const QString &line, int index)> &change) {
    editLines([&](const QStringList &lines) {
        QStringList out;
        for (int i = 0; i < lines.size(); ++i)
            out << change(lines[i], i);
        return out;
    });
}

// Replaces the whole lines the selection touches, as one undo step, and
// selects the result.
void Document::editLines(const std::function<QStringList(const QStringList &lines)> &change) {
    QTextCursor cursor = selectionCursor();
    int start = cursor.selectionStart(), end = cursor.selectionEnd();
    // A selection ending at the very start of a line doesn't include it.
    if (end > start && m_doc->findBlock(end).position() == end)
        --end;
    const QTextBlock first = m_doc->findBlock(start), last = m_doc->findBlock(end);
    QTextCursor lines(m_doc);
    lines.setPosition(first.position());
    lines.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
    const QStringList before = lines.selectedText().split(QChar::ParagraphSeparator);
    const QStringList after = change(before);
    const QString text = after.join('\n');
    lines.beginEditBlock();
    lines.insertText(text);
    lines.endEditBlock();
    if (before.size() == 1 && after.size() == 1 && m_selectionStart == m_selectionEnd) {
        // One line, no selection: keep the cursor where it was in the text.
        const int shift = int(after.first().size() - before.first().size());
        const int position = qBound(first.position(), m_cursor + shift, first.position() + int(text.size()));
        emit selectRequested(position, position);
    } else {
        emit selectRequested(first.position(), first.position() + int(text.size()));
    }
}

// ------------------------------------------------------------ formatting commands

void Document::toggleBold() {
    if (m_kind == Kind::Rich)
        modifyCharFormat([on = !bold()](QTextCharFormat &f) { f.setFontWeight(on ? QFont::Bold : QFont::Normal); });
    else if (m_kind == Kind::Markdown)
        wrapSelection("**", "**");
    else if (m_kind == Kind::Html)
        wrapSelection("<strong>", "</strong>");
}

void Document::toggleItalic() {
    if (m_kind == Kind::Rich)
        modifyCharFormat([on = !italic()](QTextCharFormat &f) { f.setFontItalic(on); });
    else if (m_kind == Kind::Markdown)
        wrapSelection("*", "*");
    else if (m_kind == Kind::Html)
        wrapSelection("<em>", "</em>");
}

void Document::toggleUnderline() {
    if (m_kind == Kind::Rich)
        modifyCharFormat([on = !underline()](QTextCharFormat &f) { f.setFontUnderline(on); });
    else if (m_kind == Kind::Markdown || m_kind == Kind::Html)
        wrapSelection("<u>", "</u>"); // Markdown has no underline; HTML in it is allowed
}

void Document::toggleStrikeOut() {
    if (m_kind == Kind::Rich)
        modifyCharFormat([on = !strikeOut()](QTextCharFormat &f) { f.setFontStrikeOut(on); });
    else if (m_kind == Kind::Markdown)
        wrapSelection("~~", "~~");
    else if (m_kind == Kind::Html)
        wrapSelection("<s>", "</s>");
}

void Document::toggleCode() {
    if (m_kind == Kind::Rich) {
        modifyCharFormat([on = !code()](QTextCharFormat &f) {
            f.setFontFixedPitch(on);
            if (on)
                f.setFontFamilies(QStringList{"monospace"});
            else
                f.clearProperty(QTextFormat::FontFamilies);
        });
    } else if (m_kind == Kind::Markdown) {
        if (selectedText().contains('\n'))
            wrapSelection("```\n", "\n```");
        else
            wrapSelection("`", "`");
    } else if (m_kind == Kind::Html) {
        wrapSelection("<code>", "</code>");
    }
}

void Document::setFontFamily(const QString &family) {
    if (m_kind != Kind::Rich)
        return;
    modifyCharFormat([family](QTextCharFormat &f) {
        f.setFontFamilies(QStringList{family});
        f.setFontFixedPitch(QFontDatabase::isFixedPitch(family));
    });
}

void Document::setFontSize(qreal size) {
    if (m_kind != Kind::Rich || size <= 0)
        return;
    modifyCharFormat([size](QTextCharFormat &f) {
        f.setFontPointSize(size);
        f.clearProperty(QTextFormat::FontSizeAdjustment);
    });
}

void Document::growFont(int steps) {
    static const QList<qreal> sizes{6, 7, 8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 32, 36, 48, 60, 72, 96};
    const qreal current = fontSize();
    qreal next = current;
    if (steps > 0) {
        for (const qreal s : sizes)
            if (s > current + 0.01) { next = s; break; }
    } else {
        for (auto it = sizes.crbegin(); it != sizes.crend(); ++it)
            if (*it < current - 0.01) { next = *it; break; }
    }
    setFontSize(next);
}

void Document::setTextColor(const QColor &color) {
    if (m_kind == Kind::Rich) {
        modifyCharFormat([color](QTextCharFormat &f) {
            if (color.isValid() && color.alpha() > 0)
                f.setForeground(color);
            else
                f.clearForeground();
        });
    } else if (m_kind == Kind::Html || m_kind == Kind::Markdown) {
        if (color.isValid() && color.alpha() > 0)
            wrapSelection("<span style=\"color: " + color.name() + "\">", "</span>");
    }
}

void Document::setHighlight(const QColor &color) {
    if (m_kind == Kind::Rich) {
        modifyCharFormat([color](QTextCharFormat &f) {
            if (color.isValid() && color.alpha() > 0)
                f.setBackground(color);
            else
                f.clearBackground();
        });
    } else if (m_kind == Kind::Html || m_kind == Kind::Markdown) {
        if (color.isValid() && color.alpha() > 0)
            wrapSelection("<mark style=\"background: " + color.name() + "\">", "</mark>");
    }
}

void Document::setAlignment(int alignment) {
    if (m_kind != Kind::Rich)
        return;
    QTextBlockFormat format;
    format.setAlignment(alignment == AlignCenter  ? Qt::AlignHCenter
                        : alignment == AlignRight ? Qt::AlignRight
                        : alignment == AlignJustify ? Qt::AlignJustify
                                                    : Qt::AlignLeft | Qt::AlignAbsolute);
    QTextCursor cursor = selectionCursor();
    cursor.mergeBlockFormat(format);
    updateFormatState();
}

void Document::setHeading(int level) {
    level = qBound(0, level, 6);
    if (m_kind == Kind::Markdown) {
        static const QRegularExpression existing(R"(^\s{0,3}#{1,6}\s*)");
        prefixLines([level](const QString &line, int) {
            QString text = line;
            text.remove(existing);
            return level ? QString(level, '#') + ' ' + text : text;
        });
        return;
    }
    if (m_kind == Kind::Html) {
        static const QRegularExpression existing(R"(^\s*<(h[1-6]|p)>(.*)</\1>\s*$)");
        prefixLines([level](const QString &line, int) {
            const auto match = existing.match(line);
            const QString inner = match.hasMatch() ? match.captured(2) : line;
            return level ? "<" + htmlTag(level) + ">" + inner + "</" + htmlTag(level) + ">" : "<p>" + inner + "</p>";
        });
        return;
    }
    if (m_kind != Kind::Rich)
        return;
    QTextCursor cursor = selectionCursor();
    const int start = cursor.selectionStart(), end = cursor.selectionEnd();
    cursor.beginEditBlock();
    for (QTextBlock block = m_doc->findBlock(start); block.isValid() && block.position() <= end; block = block.next()) {
        QTextCursor c(block);
        QTextBlockFormat format = block.blockFormat();
        format.setHeadingLevel(level);
        c.setBlockFormat(format);
        // Heading size and weight, like Qt's own <h1>..<h6>.
        auto apply = [level](QTextCharFormat &f) {
            if (level) {
                f.setFontWeight(QFont::Bold);
                f.setProperty(QTextFormat::FontSizeAdjustment, qMax(-2, 4 - level));
                f.clearProperty(QTextFormat::FontPointSize);
            } else {
                f.clearProperty(QTextFormat::FontWeight);
                f.clearProperty(QTextFormat::FontSizeAdjustment);
            }
        };
        QTextCharFormat blockChar = c.blockCharFormat();
        apply(blockChar);
        c.setBlockCharFormat(blockChar);
        QList<std::tuple<int, int, QTextCharFormat>> ranges;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid())
                continue;
            QTextCharFormat f = fragment.charFormat();
            apply(f);
            ranges.append({fragment.position(), fragment.position() + fragment.length(), f});
        }
        for (const auto &[from, to, f] : ranges) {
            QTextCursor part(m_doc);
            part.setPosition(from);
            part.setPosition(to, QTextCursor::KeepAnchor);
            part.setCharFormat(f);
        }
    }
    cursor.endEditBlock();
    updateFormatState();
}

void Document::toggleList(int style) {
    if (m_kind == Kind::Markdown || m_kind == Kind::Plain) {
        static const QRegularExpression marker(R"(^(\s*)([-*+]|\d+[.)])\s+)");
        const QStringList lines = selectedText().isEmpty() ? QStringList{m_doc->findBlock(m_cursor).text()}
                                                           : QStringList();
        Q_UNUSED(lines);
        // Off when every touched line already has this kind of marker.
        bool allMarked = true;
        {
            QTextCursor cursor = selectionCursor();
            int end = cursor.selectionEnd();
            if (end > cursor.selectionStart() && m_doc->findBlock(end).position() == end)
                --end;
            for (QTextBlock b = m_doc->findBlock(cursor.selectionStart()); b.isValid() && b.position() <= end; b = b.next()) {
                const auto match = marker.match(b.text());
                const bool numbered = match.hasMatch() && match.captured(2)[0].isDigit();
                if (!match.hasMatch() || numbered != (style == Numbers))
                    allMarked = false;
            }
        }
        prefixLines([style, allMarked](const QString &line, int index) {
            const auto match = marker.match(line);
            const QString indent = match.hasMatch() ? match.captured(1) : QString();
            const QString text = match.hasMatch() ? line.mid(match.capturedEnd()) : line;
            if (allMarked)
                return indent + text;
            return indent + (style == Numbers ? QString::number(index + 1) + ". " : QString("- ")) + text;
        });
        return;
    }
    if (m_kind == Kind::Html) {
        const bool numbered = style == Numbers;
        editLines([numbered](const QStringList &lines) {
            QStringList out{numbered ? "<ol>" : "<ul>"};
            for (const auto &line : lines)
                out << "  <li>" + line.trimmed() + "</li>";
            out << (numbered ? "</ol>" : "</ul>");
            return out;
        });
        return;
    }
    QTextCursor cursor = selectionCursor();
    cursor.beginEditBlock();
    QTextList *list = cursor.currentList();
    const QTextListFormat::Style wanted = style == Numbers ? QTextListFormat::ListDecimal : QTextListFormat::ListDisc;
    const bool sameKind = list && ((list->format().style() <= QTextListFormat::ListDecimal) == (style == Numbers));
    if (list && sameKind) {
        // Take the touched paragraphs out of the list.
        const int start = cursor.selectionStart(), end = cursor.selectionEnd();
        for (QTextBlock b = m_doc->findBlock(start); b.isValid() && b.position() <= end; b = b.next()) {
            if (QTextList *l = b.textList()) {
                l->remove(b);
                QTextCursor c(b);
                QTextBlockFormat f = b.blockFormat();
                f.setIndent(0);
                c.setBlockFormat(f);
            }
        }
    } else if (list) {
        QTextListFormat format = list->format();
        format.setStyle(wanted);
        list->setFormat(format);
    } else {
        QTextListFormat format;
        format.setStyle(wanted);
        format.setIndent(1);
        cursor.createList(format);
    }
    cursor.endEditBlock();
    updateFormatState();
}

void Document::toggleQuote() {
    if (m_kind == Kind::Markdown || m_kind == Kind::Plain) {
        bool allQuoted = true;
        for (const auto &line : selectedText().isEmpty() ? QStringList{m_doc->findBlock(m_cursor).text()}
                                                          : selectedText().split('\n'))
            allQuoted = allQuoted && line.startsWith('>');
        prefixLines([allQuoted](const QString &line, int) {
            if (allQuoted)
                return line.startsWith("> ") ? line.mid(2) : line.mid(1);
            return "> " + line;
        });
    } else if (m_kind == Kind::Html) {
        wrapSelection("<blockquote>", "</blockquote>");
    } else {
        QTextCursor cursor = selectionCursor();
        const bool quoted = cursor.blockFormat().property(QTextFormat::BlockQuoteLevel).toInt() > 0;
        QTextBlockFormat format;
        format.setProperty(QTextFormat::BlockQuoteLevel, quoted ? 0 : 1);
        format.setLeftMargin(quoted ? 0 : 24);
        cursor.mergeBlockFormat(format);
    }
}

void Document::indent() {
    if (m_kind != Kind::Rich) {
        prefixLines([](const QString &line, int) { return "    " + line; });
        return;
    }
    QTextCursor cursor = selectionCursor();
    cursor.beginEditBlock();
    if (QTextList *list = cursor.currentList()) {
        QTextListFormat format = list->format();
        format.setIndent(format.indent() + 1);
        if (format.style() > QTextListFormat::ListDecimal)
            format.setStyle(format.indent() == 2 ? QTextListFormat::ListCircle : QTextListFormat::ListSquare);
        cursor.createList(format);
    } else {
        QTextBlockFormat format = cursor.blockFormat();
        format.setIndent(format.indent() + 1);
        cursor.mergeBlockFormat(format);
    }
    cursor.endEditBlock();
}

void Document::outdent() {
    if (m_kind != Kind::Rich) {
        prefixLines([](const QString &line, int) {
            if (line.startsWith('\t'))
                return line.mid(1);
            int spaces = 0;
            while (spaces < 4 && spaces < line.size() && line[spaces] == ' ')
                ++spaces;
            return line.mid(spaces);
        });
        return;
    }
    QTextCursor cursor = selectionCursor();
    cursor.beginEditBlock();
    if (QTextList *list = cursor.currentList()) {
        QTextListFormat format = list->format();
        if (format.indent() > 1) {
            format.setIndent(format.indent() - 1);
            if (format.style() > QTextListFormat::ListDecimal)
                format.setStyle(format.indent() == 1 ? QTextListFormat::ListDisc : QTextListFormat::ListCircle);
            cursor.createList(format);
        } else {
            const int start = cursor.selectionStart(), end = cursor.selectionEnd();
            for (QTextBlock b = m_doc->findBlock(start); b.isValid() && b.position() <= end; b = b.next())
                if (QTextList *l = b.textList())
                    l->remove(b);
            QTextBlockFormat f = cursor.blockFormat();
            f.setIndent(0);
            cursor.setBlockFormat(f);
        }
    } else {
        QTextBlockFormat format = cursor.blockFormat();
        format.setIndent(qMax(0, format.indent() - 1));
        cursor.mergeBlockFormat(format);
    }
    cursor.endEditBlock();
}

void Document::clearFormatting() {
    if (m_kind == Kind::Markdown) {
        // Strips inline markup from the selection.
        QTextCursor cursor = selectionCursor();
        if (!cursor.hasSelection())
            return;
        QString text = selectedText();
        static const QRegularExpression markup(R"(\*\*|__|~~|(?<!\w)[*_`](?!\s)|(?<!\s)[*_`](?!\w)|</?[a-zA-Z][^>]*>)");
        text.remove(markup);
        const int start = cursor.selectionStart();
        cursor.insertText(text);
        emit selectRequested(start, start + int(text.size()));
        return;
    }
    if (m_kind == Kind::Html) {
        QTextCursor cursor = selectionCursor();
        if (!cursor.hasSelection())
            return;
        QString text = selectedText();
        static const QRegularExpression tags(R"(</?[a-zA-Z][^>]*>)");
        text.remove(tags);
        const int start = cursor.selectionStart();
        cursor.insertText(text);
        emit selectRequested(start, start + int(text.size()));
        return;
    }
    if (m_kind != Kind::Rich)
        return;
    QTextCursor cursor = selectionCursor();
    if (!cursor.hasSelection()) {
        m_pending = QTextCharFormat();
        m_hasPending = true;
        m_pendingPosition = cursor.position();
        updateFormatState();
        return;
    }
    cursor.beginEditBlock();
    cursor.setCharFormat(QTextCharFormat());
    cursor.endEditBlock();
    updateFormatState();
}

void Document::insertLink(const QString &url, const QString &label) {
    const QString text = label.isEmpty() ? url : label;
    QTextCursor cursor = selectionCursor();
    if (m_kind == Kind::Markdown) {
        const int start = cursor.selectionStart();
        const QString link = "[" + text + "](" + url + ")";
        cursor.insertText(link);
        emit selectRequested(start + int(link.size()), start + int(link.size()));
        return;
    }
    if (m_kind == Kind::Html || m_kind == Kind::Plain) {
        const int start = cursor.selectionStart();
        const QString link = m_kind == Kind::Plain ? url
                                                   : "<a href=\"" + url.toHtmlEscaped() + "\">" + text + "</a>";
        cursor.insertText(link);
        emit selectRequested(start + int(link.size()), start + int(link.size()));
        return;
    }
    cursor.beginEditBlock();
    QTextCharFormat format = cursor.charFormat();
    if (url.isEmpty()) {
        // An empty address removes the link from the selection.
        modifyCharFormat([](QTextCharFormat &f) {
            f.setAnchor(false);
            f.clearProperty(QTextFormat::AnchorHref);
            f.setFontUnderline(false);
            f.clearForeground();
        });
        cursor.endEditBlock();
        return;
    }
    format.setAnchor(true);
    format.setAnchorHref(url);
    format.setFontUnderline(true);
    if (m_theme)
        format.setForeground(QColor(m_theme->blue()));
    cursor.insertText(text, format);
    cursor.endEditBlock();
    // Typing after a link shouldn't extend it.
    QTextCharFormat plain = format;
    plain.setAnchor(false);
    plain.clearProperty(QTextFormat::AnchorHref);
    plain.setFontUnderline(false);
    plain.clearForeground();
    m_pending = plain;
    m_hasPending = true;
    m_pendingPosition = cursor.position();
    emit selectRequested(cursor.position(), cursor.position());
}

void Document::insertHorizontalRule() {
    QTextCursor cursor = selectionCursor();
    if (m_kind == Kind::Markdown || m_kind == Kind::Plain) {
        const bool atLineStart = cursor.positionInBlock() == 0;
        cursor.insertText(QString(atLineStart ? "" : "\n") + (m_kind == Kind::Markdown ? "\n---\n\n" : QString(40, '-') + "\n"));
    } else if (m_kind == Kind::Html) {
        cursor.insertText("<hr>\n");
    } else {
        cursor.beginEditBlock();
        cursor.insertHtml("<hr>");
        cursor.insertBlock(QTextBlockFormat(), QTextCharFormat());
        cursor.endEditBlock();
    }
    emit selectRequested(cursor.position(), cursor.position());
}

void Document::insertTable(int rows, int columns) {
    rows = qBound(1, rows, 50);
    columns = qBound(1, columns, 20);
    QTextCursor cursor = selectionCursor();
    if (m_kind == Kind::Markdown) {
        QStringList lines;
        QStringList header, rule, empty;
        for (int c = 0; c < columns; ++c) {
            header << tr("Column %1").arg(c + 1);
            rule << "---";
            empty << "   ";
        }
        lines << "| " + header.join(" | ") + " |" << "| " + rule.join(" | ") + " |";
        for (int r = 1; r < rows; ++r)
            lines << "| " + empty.join(" | ") + " |";
        cursor.insertText((cursor.positionInBlock() ? "\n\n" : "") + lines.join('\n') + "\n");
    } else if (m_kind == Kind::Html) {
        QString html = "<table>\n";
        for (int r = 0; r < rows; ++r) {
            html += "  <tr>";
            for (int c = 0; c < columns; ++c)
                html += r == 0 ? "<th></th>" : "<td></td>";
            html += "</tr>\n";
        }
        cursor.insertText(html + "</table>\n");
    } else if (m_kind == Kind::Rich) {
        QTextTableFormat format;
        format.setBorder(1);
        format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
        format.setBorderCollapse(true);
        format.setCellPadding(6);
        format.setCellSpacing(0);
        format.setWidth(QTextLength(QTextLength::PercentageLength, 100));
        if (m_theme)
            format.setBorderBrush(QColor(m_theme->muted()));
        QTextTable *table = cursor.insertTable(rows, columns, format);
        const int position = table->cellAt(0, 0).firstCursorPosition().position();
        emit selectRequested(position, position);
        return;
    }
    emit selectRequested(cursor.position(), cursor.position());
}

void Document::insertText(const QString &text) {
    QTextCursor cursor = selectionCursor();
    cursor.insertText(text);
    emit selectRequested(cursor.position(), cursor.position());
}

void Document::pastePlain(const QString &text) {
    QTextCursor cursor = selectionCursor();
    QTextCharFormat format = cursor.charFormat();
    if (m_kind == Kind::Rich)
        cursor.insertText(text, format);
    else
        cursor.insertText(text);
    emit selectRequested(cursor.position(), cursor.position());
}

void Document::transformCase(int mode) {
    QTextCursor cursor = selectionCursor();
    if (!cursor.hasSelection()) {
        cursor.select(QTextCursor::WordUnderCursor);
        if (!cursor.hasSelection())
            return;
    }
    const int start = cursor.selectionStart(), end = cursor.selectionEnd();
    QString text = cursor.selectedText();
    if (mode == 0) {
        text = text.toUpper();
    } else if (mode == 1) {
        text = text.toLower();
    } else {
        bool startOfWord = true;
        for (QChar &c : text) {
            c = startOfWord ? c.toUpper() : c.toLower();
            startOfWord = !c.isLetterOrNumber() && c != '\'' && c != QChar(0x2019);
        }
    }
    // Character by character, so rich formatting stays on each letter.
    cursor.beginEditBlock();
    for (int i = 0; i < text.size(); ++i) {
        QTextCursor c(m_doc);
        c.setPosition(start + i);
        c.setPosition(start + i + 1, QTextCursor::KeepAnchor);
        if (c.selectedText() != QString(text[i])) {
            QTextCursor after(m_doc);
            after.setPosition(start + i + 1);
            const QTextCharFormat format = after.charFormat();
            c.insertText(QString(text[i]), format);
        }
    }
    cursor.endEditBlock();
    emit selectRequested(start, end);
}

void Document::duplicateLines() {
    editLines([](const QStringList &lines) { return lines + lines; });
}

void Document::deleteLines() {
    QTextCursor cursor = selectionCursor();
    int end = cursor.selectionEnd();
    if (end > cursor.selectionStart() && m_doc->findBlock(end).position() == end)
        --end;
    const QTextBlock first = m_doc->findBlock(cursor.selectionStart()), last = m_doc->findBlock(end);
    QTextCursor c(m_doc);
    if (last.next().isValid()) {
        c.setPosition(first.position());
        c.setPosition(last.next().position(), QTextCursor::KeepAnchor);
    } else if (first.previous().isValid()) {
        c.setPosition(first.previous().position() + first.previous().length() - 1);
        c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
    } else {
        c.setPosition(first.position());
        c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
    }
    c.removeSelectedText();
    emit selectRequested(c.position(), c.position());
}

void Document::moveLines(int direction) {
    QTextCursor cursor = selectionCursor();
    int end = cursor.selectionEnd();
    const bool hadSelection = cursor.hasSelection();
    if (end > cursor.selectionStart() && m_doc->findBlock(end).position() == end)
        --end;
    QTextBlock first = m_doc->findBlock(cursor.selectionStart()), last = m_doc->findBlock(end);
    if ((direction < 0 && !first.previous().isValid()) || (direction > 0 && !last.next().isValid()))
        return;
    const int column = m_cursor - m_doc->findBlock(m_cursor).position();
    const QTextBlock other = direction < 0 ? first.previous() : last.next();
    const QTextBlock top = direction < 0 ? other : first;
    const QTextBlock bottom = direction < 0 ? last : other;
    QTextCursor c(m_doc);
    c.setPosition(top.position());
    c.setPosition(bottom.position() + bottom.length() - 1, QTextCursor::KeepAnchor);
    QStringList lines = c.selectedText().split(QChar::ParagraphSeparator);
    if (direction < 0)
        lines.append(lines.takeFirst());
    else
        lines.prepend(lines.takeLast());
    c.beginEditBlock();
    c.insertText(lines.join('\n'));
    c.endEditBlock();
    const int moved = int(last.blockNumber() - first.blockNumber()) + 1;
    const int newFirst = first.blockNumber() + (direction < 0 ? -1 : 1);
    const QTextBlock start = m_doc->findBlockByNumber(newFirst);
    const QTextBlock stop = m_doc->findBlockByNumber(newFirst + moved - 1);
    if (hadSelection)
        emit selectRequested(start.position(), stop.position() + stop.length() - 1);
    else
        emit selectRequested(start.position() + qMin(column, start.length() - 1),
                             start.position() + qMin(column, start.length() - 1));
}

void Document::sortLines() {
    editLines([](QStringList lines) {
        QCollator collator;
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(lines.begin(), lines.end(), collator);
        return lines;
    });
}

void Document::joinLines() {
    editLines([](const QStringList &lines) {
        QStringList parts;
        for (const auto &line : lines)
            parts << line.trimmed();
        return QStringList{parts.join(' ')};
    });
}

void Document::trimTrailingWhitespace() {
    if (m_kind == Kind::Rich)
        return;
    static const QRegularExpression trailing(R"([ \t]+$)");
    QTextCursor cursor(m_doc);
    cursor.beginEditBlock();
    for (QTextBlock block = m_doc->begin(); block.isValid(); block = block.next()) {
        const auto match = trailing.match(block.text());
        if (!match.hasMatch())
            continue;
        QTextCursor c(m_doc);
        c.setPosition(block.position() + int(match.capturedStart()));
        c.setPosition(block.position() + int(match.capturedEnd()), QTextCursor::KeepAnchor);
        c.removeSelectedText();
    }
    cursor.endEditBlock();
}

// ------------------------------------------------------------ find and replace

bool Document::isValidPattern(const QString &pattern) const {
    return QRegularExpression(pattern).isValid();
}

QTextCursor Document::findFrom(const QString &text, const QTextCursor &from, bool backward, bool caseSensitive,
                               bool wholeWords, bool regex) const {
    if (text.isEmpty())
        return {};
    QTextDocument::FindFlags flags;
    if (backward)
        flags |= QTextDocument::FindBackward;
    if (caseSensitive)
        flags |= QTextDocument::FindCaseSensitively;
    if (wholeWords)
        flags |= QTextDocument::FindWholeWords;
    if (regex) {
        QRegularExpression expression(text, caseSensitive ? QRegularExpression::NoPatternOption
                                                           : QRegularExpression::CaseInsensitiveOption);
        if (!expression.isValid())
            return {};
        return m_doc->find(expression, from, flags);
    }
    return m_doc->find(text, from, flags);
}

bool Document::find(const QString &text, bool backward, bool caseSensitive, bool wholeWords, bool regex) {
    QTextCursor from(m_doc);
    const int start = qMin(m_selectionStart, m_selectionEnd), end = qMax(m_selectionStart, m_selectionEnd);
    from.setPosition(qBound(0, backward ? start : (start == end ? m_cursor : end), m_doc->characterCount() - 1));
    QTextCursor found = findFrom(text, from, backward, caseSensitive, wholeWords, regex);
    // An empty regex match where we stand would find itself forever.
    if (!found.isNull() && found.selectionStart() == found.selectionEnd() && found.position() == from.position()) {
        from.movePosition(backward ? QTextCursor::PreviousCharacter : QTextCursor::NextCharacter);
        found = findFrom(text, from, backward, caseSensitive, wholeWords, regex);
    }
    if (found.isNull()) {
        // Wrap around.
        from.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
        found = findFrom(text, from, backward, caseSensitive, wholeWords, regex);
        if (found.isNull())
            return false;
    }
    if (backward)
        emit selectRequested(found.selectionEnd(), found.selectionStart());
    else
        emit selectRequested(found.selectionStart(), found.selectionEnd());
    return true;
}

int Document::countMatches(const QString &text, bool caseSensitive, bool wholeWords, bool regex) const {
    if (text.isEmpty())
        return 0;
    int count = 0;
    QTextCursor from(m_doc);
    while (count < 100000) {
        const QTextCursor found = findFrom(text, from, false, caseSensitive, wholeWords, regex);
        if (found.isNull())
            break;
        ++count;
        from = found;
        if (found.selectionStart() == found.selectionEnd() && !from.movePosition(QTextCursor::NextCharacter))
            break;
        from.clearSelection();
    }
    return count;
}

bool Document::replace(const QString &text, const QString &replacement, bool caseSensitive, bool wholeWords,
                       bool regex) {
    // Replace the selection when it is a match, then move to the next one.
    QTextCursor selection = selectionCursor();
    if (selection.hasSelection()) {
        QTextCursor from(m_doc);
        from.setPosition(selection.selectionStart());
        const QTextCursor found = findFrom(text, from, false, caseSensitive, wholeWords, regex);
        if (!found.isNull() && found.selectionStart() == selection.selectionStart() &&
            found.selectionEnd() == selection.selectionEnd()) {
            QString value = replacement;
            if (regex) {
                QRegularExpression expression(text, caseSensitive ? QRegularExpression::NoPatternOption
                                                                   : QRegularExpression::CaseInsensitiveOption);
                value = found.selectedText().replace(expression, replacement);
            }
            QTextCursor c = found;
            c.insertText(value);
            m_selectionStart = m_selectionEnd = m_cursor = c.position();
        }
    }
    return find(text, false, caseSensitive, wholeWords, regex);
}

int Document::replaceAll(const QString &text, const QString &replacement, bool caseSensitive, bool wholeWords,
                         bool regex) {
    if (text.isEmpty())
        return 0;
    QRegularExpression expression(text, caseSensitive ? QRegularExpression::NoPatternOption
                                                       : QRegularExpression::CaseInsensitiveOption);
    int count = 0;
    QTextCursor edit(m_doc);
    edit.beginEditBlock();
    QTextCursor from(m_doc);
    while (count < 100000) {
        QTextCursor found = findFrom(text, from, false, caseSensitive, wholeWords, regex);
        if (found.isNull())
            break;
        const bool empty = found.selectionStart() == found.selectionEnd();
        const QString value = regex ? found.selectedText().replace(expression, replacement) : replacement;
        found.insertText(value);
        ++count;
        from = found;
        if (empty && !from.movePosition(QTextCursor::NextCharacter))
            break;
    }
    edit.endEditBlock();
    if (count)
        setMessage(tr("Replaced %n matches.", "", count));
    return count;
}
