#include "backend.h"

#include "document.h"
#include "filepicker.h"
#include "formats.h"
#include "htmlwriter.h"
#include "theme.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QTextDocument>
#include <QUrl>

QVariant DocumentModel::data(const QModelIndex &index, int role) const {
    if (role != DocumentRole || !index.isValid() || index.row() >= m_documents.size())
        return {};
    return QVariant::fromValue(static_cast<QObject *>(m_documents.at(index.row())));
}

void DocumentModel::insert(int index, Document *document) {
    index = qBound(0, index, int(m_documents.size()));
    beginInsertRows({}, index, index);
    m_documents.insert(index, document);
    endInsertRows();
    emit countChanged();
}

void DocumentModel::remove(int index) {
    if (index < 0 || index >= m_documents.size())
        return;
    beginRemoveRows({}, index, index);
    m_documents.removeAt(index);
    endRemoveRows();
    emit countChanged();
}

void DocumentModel::move(int from, int to) {
    if (from == to || from < 0 || to < 0 || from >= m_documents.size() || to >= m_documents.size())
        return;
    beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
    m_documents.move(from, to);
    endMoveRows();
}

Backend::Backend(Theme *theme, FilePicker *picker, QObject *parent)
    : QObject(parent), m_theme(theme), m_picker(picker), m_settings("quill", "quill") {
    m_wordWrap = m_settings.value("wordWrap", true).toBool();
    m_lineNumbers = m_settings.value("lineNumbers", true).toBool();
    m_statusBar = m_settings.value("statusBar", true).toBool();
    m_toolbar = m_settings.value("toolbar", true).toBool();
    m_preview = m_settings.value("preview", false).toBool();
    m_highlightLine = m_settings.value("highlightLine", true).toBool();
    m_zoom = qBound(0.5, m_settings.value("zoom", 1.0).toDouble(), 3.0);
    m_sourceFont = m_settings.value("sourceFont", QFontDatabase::systemFont(QFontDatabase::FixedFont).family()).toString();
    m_sourceFontSize = m_settings.value("sourceFontSize", 11).toInt();
    m_richFont = m_settings.value("richFont", QGuiApplication::font().family()).toString();
    m_richFontSize = m_settings.value("richFontSize", 12).toInt();
    m_tabWidth = m_settings.value("tabWidth", 4).toInt();
    m_recent = m_settings.value("recentFiles").toStringList();

    if (m_picker) {
        connect(m_picker, &FilePicker::opened, this, [this](const QList<QUrl> &urls) {
            QStringList paths;
            for (const auto &url : urls)
                paths << url.toLocalFile();
            openPaths(paths);
        });
        connect(m_picker, &FilePicker::saved, this, &Backend::handleSaved);
        connect(m_picker, &FilePicker::cancelled, this, [this] {
            m_quitting = false;
            m_pending.clear();
        });
        connect(m_picker, &FilePicker::failed, this, [this](const QString &message) {
            m_quitting = false;
            setNotice(message);
        });
    }
    newDocument(0);
}

Backend::~Backend() = default;

QString Backend::version() const {
#ifdef QUILL_VERSION
    return QUILL_VERSION;
#else
    return "dev";
#endif
}

QVariantList Backend::formats() const {
    QVariantList list;
    for (const auto &format : Formats::all())
        list << QVariantMap{{"id", format.id},
                            {"name", Formats::displayName(format.id)},
                            {"extension", format.extensions.first()},
                            {"kind", int(format.kind)},
                            {"exportOnly", format.exportOnly}};
    return list;
}

QString Backend::formatName(const QString &id) const {
    return Formats::displayName(id);
}

QStringList Backend::fontFamilies() const {
    return QFontDatabase::families();
}

void Backend::setCurrentIndex(int index) {
    index = qBound(0, index, m_documents.count() - 1);
    if (index == m_current)
        return;
    m_current = index;
    emit currentChanged();
}

void Backend::setZoom(qreal zoom) {
    zoom = qBound(0.5, qRound(zoom * 10) / 10.0, 3.0);
    set(m_zoom, zoom, "zoom");
}

void Backend::setFocusMode(bool on) {
    // Not saved: a focus session ends with the window.
    if (m_focusMode == on)
        return;
    m_focusMode = on;
    emit settingsChanged();
}

Document *Backend::create() {
    auto *document = new Document(m_theme, this);
    connect(document, &Document::saved, this, &Backend::addRecent);
    return document;
}

Document *Backend::newDocument(int kind) {
    auto *document = create();
    document->setUntitled(Kind(qBound(0, kind, 3)), ++m_untitledCounter);
    const int index = m_documents.count() ? m_current + 1 : 0;
    m_documents.insert(index, document);
    m_current = -1;
    setCurrentIndex(index);
    emit documentOpened(document);
    return document;
}

QString Backend::urlToPath(const QString &url) const {
    const QUrl u(url);
    return u.isLocalFile() ? u.toLocalFile() : url;
}

void Backend::openPaths(const QStringList &paths) {
    QStringList problems;
    for (const QString &raw : paths) {
        if (raw.isEmpty())
            continue;
        const QString path = QFileInfo(urlToPath(raw)).absoluteFilePath();
        // Already open: go to it.
        bool found = false;
        for (int i = 0; i < m_documents.count(); ++i)
            if (m_documents.at(i)->path() == path) {
                setCurrentIndex(i);
                found = true;
                break;
            }
        if (found)
            continue;

        auto *document = create();
        QString error;
        if (!document->loadFile(path, &error)) {
            problems << error;
            delete document;
            continue;
        }
        // An untouched "Untitled" tab gives way to the opened file.
        Document *replace = m_documents.count() == 1 && m_documents.at(0)->isEmptyUntitled() ? m_documents.at(0)
                                                                                               : nullptr;
        const int index = m_documents.count() ? m_current + 1 : 0;
        m_documents.insert(index, document);
        m_current = -1;
        setCurrentIndex(index);
        if (replace) {
            m_documents.remove(m_documents.indexOf(replace));
            replace->deleteLater();
            m_current = -1;
            setCurrentIndex(m_documents.indexOf(document));
        }
        addRecent(path);
        emit documentOpened(document);
    }
    if (!problems.isEmpty())
        setNotice(problems.join('\n'));
}

void Backend::openDialog() {
    if (!m_picker) {
        setNotice(tr("No file chooser is available."));
        return;
    }
    QString folder = current() ? current()->folder() : QString();
    if (folder.isEmpty())
        folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (!QDir(folder).exists())
        folder = QDir::homePath();
    m_picker->openFiles(folder);
}

void Backend::saveDialog(Document *document, const QString &purpose, const QString &formatId) {
    if (!document)
        return;
    if (!m_picker) {
        setNotice(tr("No file chooser is available."));
        return;
    }
    m_pending = document;
    QString folder = document->folder();
    if (folder.isEmpty())
        folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (!QDir(folder).exists())
        folder = QDir::homePath();

    const bool exporting = purpose == "export";
    QString format = formatId.isEmpty() ? (exporting ? QString("pdf") : document->formatId()) : formatId;
    QString name = QFileInfo(document->suggestedName()).completeBaseName();
    if (name.isEmpty())
        name = tr("Untitled");
    // Keep a source file's own extension (.py, .conf) on Save As.
    QString extension = Formats::byId(format).extensions.first();
    if (!exporting && format == "txt" && !document->path().isEmpty() && !QFileInfo(document->path()).suffix().isEmpty())
        extension = QFileInfo(document->path()).suffix();

    QStringList ids;
    for (const auto &f : Formats::all())
        if (exporting || !f.exportOnly)
            ids << f.id;
    m_picker->saveFile(purpose, QUrl::fromLocalFile(folder + "/" + name + "." + extension), ids, format);
}

void Backend::handleSaved(const QString &purpose, const QUrl &url, const QString &filterFormat) {
    Document *document = m_pending;
    m_pending.clear();
    if (!document)
        return;
    QString path = url.toLocalFile();
    if (path.isEmpty()) {
        setNotice(tr("Quill can only save to local files."));
        return;
    }
    // The extension decides the format; with none, the chosen filter does,
    // and its extension is added.
    QString formatId;
    if (QFileInfo(path).suffix().isEmpty()) {
        formatId = filterFormat.isEmpty() ? Formats::defaultFormat(document->kindValue()) : filterFormat;
        path += "." + Formats::byId(formatId).extensions.first();
    } else {
        formatId = Formats::idForPath(path);
    }
    if (purpose == "export" && !Formats::byId(formatId).exportOnly && filterFormat == "pdf")
        formatId = "pdf";
    saveAs(document, path, formatId, purpose);
}

void Backend::saveAs(Document *document, const QString &path, const QString &formatId, const QString &rawPurpose) {
    if (!document)
        return;
    const bool confirmed = rawPurpose.startsWith("confirmed-");
    const QString purpose = confirmed ? rawPurpose.mid(10) : rawPurpose;
    if (!confirmed && document->isLossy(formatId)) {
        emit confirmLossy(document, path, formatId, purpose);
        return;
    }
    bool ok;
    if (purpose == "export") {
        ok = document->exportTo(path, formatId);
    } else {
        ok = document->saveAs(path, formatId);
    }
    if (!ok) {
        m_quitting = false;
        return;
    }
    if (purpose == "close")
        closeDocument(document);
    if (m_quitting)
        saveAllAndQuit();
}

bool Backend::save(Document *document) {
    if (!document)
        return false;
    if (document->path().isEmpty()) {
        saveDialog(document, "save");
        return false;
    }
    return document->save();
}

void Backend::saveAndClose(Document *document) {
    if (!document)
        return;
    if (document->path().isEmpty()) {
        saveDialog(document, "close");
        return;
    }
    if (document->save())
        closeDocument(document);
}

bool Backend::saveAll() {
    bool all = true;
    for (Document *document : m_documents.documents())
        if (document->modified() && !document->path().isEmpty())
            all = document->save() && all;
    return all;
}

void Backend::closeDocument(Document *document) {
    const int index = m_documents.indexOf(document);
    if (index < 0)
        return;
    if (m_documents.count() == 1) {
        // Always keep one document open, like any editor window.
        newDocument(0);
    }
    const int at = m_documents.indexOf(document);
    m_documents.remove(at);
    document->deleteLater();
    m_current = -1;
    setCurrentIndex(qMin(at, m_documents.count() - 1));
}

void Backend::closeOthers(Document *keep) {
    for (Document *document : QList<Document *>(m_documents.documents()))
        if (document != keep && !document->modified())
            closeDocument(document);
    setCurrentIndex(m_documents.indexOf(keep));
}

void Backend::moveDocument(int from, int to) {
    Document *active = current();
    m_documents.move(from, to);
    m_current = -1;
    setCurrentIndex(m_documents.indexOf(active));
}

int Backend::modifiedCount() const {
    int count = 0;
    for (const Document *document : m_documents.documents())
        count += document->modified();
    return count;
}

void Backend::saveAllAndQuit() {
    m_quitting = true;
    for (Document *document : m_documents.documents()) {
        if (!document->modified())
            continue;
        if (document->path().isEmpty()) {
            // One dialog at a time; the save's completion comes back here.
            setCurrentIndex(m_documents.indexOf(document));
            saveDialog(document, "save");
            return;
        }
        if (!document->save()) {
            m_quitting = false;
            setCurrentIndex(m_documents.indexOf(document));
            return;
        }
    }
    m_quitting = false;
    emit quitReady();
}

void Backend::addRecent(const QString &path) {
    m_recent.removeAll(path);
    m_recent.prepend(path);
    while (m_recent.size() > 12)
        m_recent.removeLast();
    m_settings.setValue("recentFiles", m_recent);
    emit recentFilesChanged();
}

void Backend::clearRecent() {
    m_recent.clear();
    m_settings.setValue("recentFiles", m_recent);
    emit recentFilesChanged();
}

void Backend::setNotice(const QString &notice) {
    m_notice = notice;
    emit noticeChanged();
}

void Backend::clearNotice() {
    setNotice({});
}

void Backend::copyPath(Document *document) const {
    if (document && !document->path().isEmpty())
        QGuiApplication::clipboard()->setText(document->path());
}

void Backend::openFolder(Document *document) const {
    if (document && !document->folder().isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(document->folder()));
}

QString Backend::clipboardText() const {
    return QGuiApplication::clipboard()->text();
}

QString Backend::previewHtml(int kind, const QString &source) const {
    if (kind == int(Kind::Html))
        return source;
    QTextDocument document;
    Formats::render(Kind::Markdown, source, &document);
    // Only what Qt's rich text understands: colors, backgrounds, margins.
    const QString css = QString("a { color: %1; }\n"
                                "code { font-family: monospace; background-color: %2; color: %3; }\n"
                                "pre { font-family: monospace; background-color: %2; margin: 10px 0; padding: 8px; }\n"
                                "blockquote { color: %4; margin-left: 18px; }\n"
                                "h1, h2 { color: %5; }\n"
                                "td, th { padding: 4px 8px; }\n"
                                "table { border-color: %6; }\n")
                            .arg(m_theme->blue(), m_theme->lighterBackground(), m_theme->green(), m_theme->dimForeground(),
                                 m_theme->brightForeground(), m_theme->muted());
    QString html = HtmlWriter::fromDocument(&document, {}, css);
    // Qt draws table borders from the table's own attributes.
    html.replace("<table>", "<table border=\"1\" cellspacing=\"0\" cellpadding=\"6\">");
    return html;
}
