#pragma once

#include <QAbstractListModel>
#include <QObject>
#include <QPointer>
#include <QSettings>
#include <QVariantList>

#include "document.h"

class FilePicker;
class Theme;

// The open documents, as a model so the tab bar and editors add and remove
// one delegate at a time instead of rebuilding (and losing undo history).
class DocumentModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles { DocumentRole = Qt::UserRole + 1 };
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_documents.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{DocumentRole, "document"}}; }

    int count() const { return int(m_documents.size()); }
    Document *at(int index) const { return m_documents.value(index); }
    int indexOf(Document *document) const { return int(m_documents.indexOf(document)); }
    const QList<Document *> &documents() const { return m_documents; }
    void insert(int index, Document *document);
    void remove(int index);
    void move(int from, int to);

signals:
    void countChanged();

private:
    QList<Document *> m_documents;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(DocumentModel *documents READ documents CONSTANT)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentChanged)
    Q_PROPERTY(Document *current READ current NOTIFY currentChanged)
    Q_PROPERTY(QStringList recentFiles READ recentFiles NOTIFY recentFilesChanged)
    Q_PROPERTY(QVariantList formats READ formats CONSTANT)
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(bool wordWrap READ wordWrap WRITE setWordWrap NOTIFY settingsChanged)
    Q_PROPERTY(bool lineNumbers READ lineNumbers WRITE setLineNumbers NOTIFY settingsChanged)
    Q_PROPERTY(bool statusBar READ statusBar WRITE setStatusBar NOTIFY settingsChanged)
    Q_PROPERTY(bool toolbar READ toolbar WRITE setToolbar NOTIFY settingsChanged)
    Q_PROPERTY(bool preview READ preview WRITE setPreview NOTIFY settingsChanged)
    Q_PROPERTY(bool highlightLine READ highlightLine WRITE setHighlightLine NOTIFY settingsChanged)
    Q_PROPERTY(bool focusMode READ focusMode WRITE setFocusMode NOTIFY settingsChanged)
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY settingsChanged)
    Q_PROPERTY(QString sourceFont READ sourceFont WRITE setSourceFont NOTIFY settingsChanged)
    Q_PROPERTY(int sourceFontSize READ sourceFontSize WRITE setSourceFontSize NOTIFY settingsChanged)
    Q_PROPERTY(QString richFont READ richFont WRITE setRichFont NOTIFY settingsChanged)
    Q_PROPERTY(int richFontSize READ richFontSize WRITE setRichFontSize NOTIFY settingsChanged)
    Q_PROPERTY(int tabWidth READ tabWidth WRITE setTabWidth NOTIFY settingsChanged)
    Q_PROPERTY(QStringList fontFamilies READ fontFamilies CONSTANT)

public:
    explicit Backend(Theme *theme, FilePicker *picker, QObject *parent = nullptr);
    ~Backend() override;

    DocumentModel *documents() { return &m_documents; }
    int currentIndex() const { return m_current; }
    void setCurrentIndex(int index);
    Document *current() const { return m_documents.at(m_current); }
    QStringList recentFiles() const { return m_recent; }
    QVariantList formats() const;
    QString notice() const { return m_notice; }
    QString version() const;

    Q_INVOKABLE Document *newDocument(int kind = 0);
    Q_INVOKABLE void openPaths(const QStringList &paths);
    Q_INVOKABLE void openDialog();
    // purpose: "save", "export", or "close" (save, then close the tab).
    Q_INVOKABLE void saveDialog(Document *document, const QString &purpose, const QString &formatId = {});
    Q_INVOKABLE bool save(Document *document);
    Q_INVOKABLE void saveAndClose(Document *document);
    Q_INVOKABLE void saveAs(Document *document, const QString &path, const QString &formatId, const QString &purpose);
    Q_INVOKABLE void closeDocument(Document *document);
    Q_INVOKABLE void closeOthers(Document *keep);
    Q_INVOKABLE void moveDocument(int from, int to);
    Q_INVOKABLE int modifiedCount() const;
    Q_INVOKABLE void saveAllAndQuit();
    Q_INVOKABLE bool saveAll();
    Q_INVOKABLE void cancelQuit() { m_quitting = false; }
    Q_INVOKABLE void clearRecent();
    Q_INVOKABLE void clearNotice();
    Q_INVOKABLE QString formatName(const QString &id) const;
    Q_INVOKABLE QString urlToPath(const QString &url) const;
    Q_INVOKABLE void copyPath(Document *document) const;
    Q_INVOKABLE void openFolder(Document *document) const;
    Q_INVOKABLE QString clipboardText() const;
    // The preview pane's HTML for Markdown or HTML source, styled in the theme.
    Q_INVOKABLE QString previewHtml(int kind, const QString &source) const;

    bool wordWrap() const { return m_wordWrap; }
    void setWordWrap(bool on) { set(m_wordWrap, on, "wordWrap"); }
    bool lineNumbers() const { return m_lineNumbers; }
    void setLineNumbers(bool on) { set(m_lineNumbers, on, "lineNumbers"); }
    bool statusBar() const { return m_statusBar; }
    void setStatusBar(bool on) { set(m_statusBar, on, "statusBar"); }
    bool toolbar() const { return m_toolbar; }
    void setToolbar(bool on) { set(m_toolbar, on, "toolbar"); }
    bool preview() const { return m_preview; }
    void setPreview(bool on) { set(m_preview, on, "preview"); }
    bool highlightLine() const { return m_highlightLine; }
    void setHighlightLine(bool on) { set(m_highlightLine, on, "highlightLine"); }
    bool focusMode() const { return m_focusMode; }
    void setFocusMode(bool on);
    qreal zoom() const { return m_zoom; }
    void setZoom(qreal zoom);
    QString sourceFont() const { return m_sourceFont; }
    void setSourceFont(const QString &family) { set(m_sourceFont, family, "sourceFont"); }
    int sourceFontSize() const { return m_sourceFontSize; }
    void setSourceFontSize(int size) { set(m_sourceFontSize, qBound(6, size, 72), "sourceFontSize"); }
    QString richFont() const { return m_richFont; }
    void setRichFont(const QString &family) { set(m_richFont, family, "richFont"); }
    int richFontSize() const { return m_richFontSize; }
    void setRichFontSize(int size) { set(m_richFontSize, qBound(6, size, 72), "richFontSize"); }
    int tabWidth() const { return m_tabWidth; }
    void setTabWidth(int width) { set(m_tabWidth, qBound(1, width, 16), "tabWidth"); }
    QStringList fontFamilies() const;

signals:
    void currentChanged();
    void recentFilesChanged();
    void noticeChanged();
    void settingsChanged();
    // QML asks before a save that drops formatting, then calls saveAs again
    // with purpose prefixed "confirmed-".
    void confirmLossy(Document *document, const QString &path, const QString &formatId, const QString &purpose);
    void quitReady();
    void documentOpened(Document *document);

private:
    template <typename T> void set(T &field, const T &value, const char *key) {
        if (field == value)
            return;
        field = value;
        m_settings.setValue(key, value);
        emit settingsChanged();
    }
    void addRecent(const QString &path);
    void setNotice(const QString &notice);
    void handleSaved(const QString &purpose, const QUrl &url, const QString &formatId);
    Document *create();

    Theme *m_theme;
    FilePicker *m_picker;
    QSettings m_settings;
    DocumentModel m_documents;
    int m_current = 0;
    int m_untitledCounter = 0;
    QStringList m_recent;
    QString m_notice;
    QPointer<Document> m_pending;
    bool m_quitting = false;

    bool m_wordWrap = true, m_lineNumbers = true, m_statusBar = true, m_toolbar = true, m_preview = false,
         m_highlightLine = true, m_focusMode = false;
    qreal m_zoom = 1.0;
    QString m_sourceFont, m_richFont;
    int m_sourceFontSize = 11, m_richFontSize = 12, m_tabWidth = 4;
};
