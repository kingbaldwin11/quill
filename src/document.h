#pragma once

#include <QColor>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTimer>
#include <functional>

#include "formats.h"

class Highlighter;
class Theme;
class QTextDocument;

// One open file (or untitled document): its text, how it's edited, where it
// saves, and every editing command the menus offer. QML hands it the
// editor's QQuickTextDocument and keeps it told where the cursor is; the
// document works on the QTextDocument directly and asks QML to move the
// selection with selectRequested().
class Document : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument WRITE setTextDocument NOTIFY textDocumentChanged)
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QString title READ title NOTIFY pathChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY pathChanged)
    Q_PROPERTY(QString formatId READ formatId NOTIFY formatChanged)
    Q_PROPERTY(QString formatName READ formatName NOTIFY formatChanged)
    Q_PROPERTY(int kind READ kind NOTIFY kindChanged)
    Q_PROPERTY(QString kindName READ kindName NOTIFY kindChanged)
    Q_PROPERTY(bool rich READ rich NOTIFY kindChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY modifiedChanged)
    Q_PROPERTY(QString encoding READ encoding NOTIFY textStyleChanged)
    Q_PROPERTY(bool crlf READ crlf WRITE setCrlf NOTIFY textStyleChanged)
    Q_PROPERTY(int cursorPosition READ cursorPosition WRITE setCursorPosition NOTIFY cursorChanged)
    Q_PROPERTY(int selectionStart READ selectionStart WRITE setSelectionStart NOTIFY cursorChanged)
    Q_PROPERTY(int selectionEnd READ selectionEnd WRITE setSelectionEnd NOTIFY cursorChanged)
    Q_PROPERTY(int line READ line NOTIFY cursorChanged)
    Q_PROPERTY(int column READ column NOTIFY cursorChanged)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY statsChanged)
    Q_PROPERTY(int characterCount READ characterCount NOTIFY statsChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY statsChanged)
    Q_PROPERTY(bool bold READ bold NOTIFY formatStateChanged)
    Q_PROPERTY(bool italic READ italic NOTIFY formatStateChanged)
    Q_PROPERTY(bool underline READ underline NOTIFY formatStateChanged)
    Q_PROPERTY(bool strikeOut READ strikeOut NOTIFY formatStateChanged)
    Q_PROPERTY(bool code READ code NOTIFY formatStateChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY formatStateChanged)
    Q_PROPERTY(qreal fontSize READ fontSize NOTIFY formatStateChanged)
    Q_PROPERTY(QColor textColor READ textColor NOTIFY formatStateChanged)
    Q_PROPERTY(int alignment READ alignment NOTIFY formatStateChanged)
    Q_PROPERTY(int headingLevel READ headingLevel NOTIFY formatStateChanged)
    Q_PROPERTY(int listStyle READ listStyle NOTIFY formatStateChanged)
    Q_PROPERTY(QString linkHref READ linkHref NOTIFY formatStateChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(bool messageIsError READ messageIsError NOTIFY messageChanged)
    Q_PROPERTY(bool changedOnDisk READ changedOnDisk NOTIFY changedOnDiskChanged)
    Q_PROPERTY(QString suggestedName READ suggestedName NOTIFY pathChanged)

public:
    enum Alignment { AlignLeft, AlignCenter, AlignRight, AlignJustify };
    Q_ENUM(Alignment)
    enum ListStyle { NoList, Bullets, Numbers };
    Q_ENUM(ListStyle)

    explicit Document(Theme *theme = nullptr, QObject *parent = nullptr);
    ~Document() override;

    // ---- content and file
    bool loadFile(const QString &path, QString *error);
    void setUntitled(Kind kind, int number);
    void setContent(Kind kind, const QString &content, const QTextDocument *rich = nullptr);
    QString content() const;
    QTextDocument *document() const { return m_doc; }
    // Tests and the CLI work without an editor; QML attaches the editor's.
    void attachDocument(QTextDocument *document);

    QQuickTextDocument *textDocument() const { return m_quick; }
    void setTextDocument(QQuickTextDocument *document);
    QString path() const { return m_path; }
    QString title() const;
    QString folder() const;
    QString suggestedName() const;
    QString formatId() const { return m_formatId; }
    QString formatName() const { return Formats::displayName(m_formatId); }
    int kind() const { return int(m_kind); }
    Kind kindValue() const { return m_kind; }
    QString kindName() const { return Formats::kindName(m_kind); }
    bool rich() const { return m_kind == Kind::Rich; }
    bool modified() const;
    QString encoding() const { return m_style.encoding; }
    bool crlf() const { return m_style.crlf; }
    void setCrlf(bool crlf);
    bool isEmptyUntitled() const;

    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAs(const QString &path, const QString &formatId);
    Q_INVOKABLE bool exportTo(const QString &path, const QString &formatId);
    Q_INVOKABLE void convertTo(int kind);
    Q_INVOKABLE bool reload();
    Q_INVOKABLE void keepMine();
    Q_INVOKABLE bool isLossy(const QString &formatId) const { return Formats::isLossy(m_kind, formatId); }
    Q_INVOKABLE void clearMessage();
    void setMessage(const QString &message, bool error = false);

    // ---- cursor, as QML reports it
    int cursorPosition() const { return m_cursor; }
    void setCursorPosition(int position);
    int selectionStart() const { return m_selectionStart; }
    void setSelectionStart(int position);
    int selectionEnd() const { return m_selectionEnd; }
    void setSelectionEnd(int position);
    int line() const;
    int column() const;
    Q_INVOKABLE int positionOfLine(int line) const;

    int wordCount() const { return m_words; }
    int characterCount() const { return m_characters; }
    int lineCount() const;

    // ---- formatting state at the cursor (rich text)
    bool bold() const { return m_state.fontWeight() >= QFont::DemiBold; }
    bool italic() const { return m_state.fontItalic(); }
    bool underline() const { return m_state.fontUnderline() && !m_state.isAnchor(); }
    bool strikeOut() const { return m_state.fontStrikeOut(); }
    bool code() const;
    QString fontFamily() const;
    qreal fontSize() const;
    QColor textColor() const;
    int alignment() const { return m_alignment; }
    int headingLevel() const { return m_heading; }
    int listStyle() const { return m_list; }
    QString linkHref() const { return m_state.anchorHref(); }
    QString message() const { return m_message; }
    bool messageIsError() const { return m_messageIsError; }
    bool changedOnDisk() const { return m_changedOnDisk; }

    // ---- formatting commands: real formatting in rich text, the markup
    // for it in Markdown and HTML source.
    Q_INVOKABLE void toggleBold();
    Q_INVOKABLE void toggleItalic();
    Q_INVOKABLE void toggleUnderline();
    Q_INVOKABLE void toggleStrikeOut();
    Q_INVOKABLE void toggleCode();
    Q_INVOKABLE void setFontFamily(const QString &family);
    Q_INVOKABLE void setFontSize(qreal size);
    Q_INVOKABLE void growFont(int steps);
    Q_INVOKABLE void setTextColor(const QColor &color);
    Q_INVOKABLE void setHighlight(const QColor &color);
    Q_INVOKABLE void setAlignment(int alignment);
    Q_INVOKABLE void setHeading(int level);
    Q_INVOKABLE void toggleList(int style);
    Q_INVOKABLE void toggleQuote();
    Q_INVOKABLE void indent();
    Q_INVOKABLE void outdent();
    Q_INVOKABLE void clearFormatting();
    Q_INVOKABLE void insertLink(const QString &url, const QString &text);
    Q_INVOKABLE void insertHorizontalRule();
    Q_INVOKABLE void insertTable(int rows, int columns);
    Q_INVOKABLE void insertText(const QString &text);
    Q_INVOKABLE void pastePlain(const QString &text);
    Q_INVOKABLE void transformCase(int mode); // 0 upper, 1 lower, 2 title
    Q_INVOKABLE void duplicateLines();
    Q_INVOKABLE void deleteLines();
    Q_INVOKABLE void moveLines(int direction);
    Q_INVOKABLE void sortLines();
    Q_INVOKABLE void joinLines();
    Q_INVOKABLE void trimTrailingWhitespace();
    Q_INVOKABLE QString selectedText() const;
    Q_INVOKABLE QString currentLineText() const;
    Q_INVOKABLE void replaceCurrentLine(const QString &text);

    // ---- find and replace
    Q_INVOKABLE bool find(const QString &text, bool backward, bool caseSensitive, bool wholeWords, bool regex);
    Q_INVOKABLE int countMatches(const QString &text, bool caseSensitive, bool wholeWords, bool regex) const;
    Q_INVOKABLE bool replace(const QString &text, const QString &replacement, bool caseSensitive, bool wholeWords,
                             bool regex);
    Q_INVOKABLE int replaceAll(const QString &text, const QString &replacement, bool caseSensitive, bool wholeWords,
                               bool regex);
    Q_INVOKABLE bool isValidPattern(const QString &pattern) const;

signals:
    void textDocumentChanged();
    void pathChanged();
    void formatChanged();
    void kindChanged();
    void modifiedChanged();
    void textStyleChanged();
    void cursorChanged();
    void statsChanged();
    void formatStateChanged();
    void messageChanged();
    void changedOnDiskChanged();
    void contentReplaced();
    void saved(const QString &path);
    void selectRequested(int start, int end);

private:
    void setPath(const QString &path);
    void setFormatId(const QString &id);
    void applyContent(Kind kind, const QString &content, const QTextDocument *rich = nullptr);
    void settleRichLayout();
    bool writeTo(const QString &path, const QString &formatId, bool exporting);
    void watch();
    void checkDisk();
    void updateHighlighter();
    void updatePalette();
    void updateFormatState();
    void refreshStats();
    QTextCursor selectionCursor() const;
    // Rich text: changes the character format over the selection, or holds
    // it for the next typed text when nothing is selected.
    void modifyCharFormat(const std::function<void(QTextCharFormat &)> &change);
    // Source text: wraps the selection in markers, or unwraps it.
    void wrapSelection(const QString &open, const QString &close);
    // Source text: adds or removes a prefix on each selected line.
    void prefixLines(const std::function<QString(const QString &line, int index)> &change);
    void editLines(const std::function<QStringList(const QStringList &lines)> &change);
    QTextCursor findFrom(const QString &text, const QTextCursor &from, bool backward, bool caseSensitive,
                         bool wholeWords, bool regex) const;

    Theme *m_theme;
    QTextDocument *m_own;
    QTextDocument *m_doc;
    QPointer<QQuickTextDocument> m_quick;
    Highlighter *m_highlighter;
    QString m_path;
    QString m_formatId = "txt";
    Kind m_kind = Kind::Plain;
    Formats::TextStyle m_style;
    int m_untitled = 0;
    QString m_suggestedName;

    int m_cursor = 0, m_selectionStart = 0, m_selectionEnd = 0;
    QTextCharFormat m_state;
    int m_alignment = AlignLeft, m_heading = 0, m_list = NoList;
    QTextCharFormat m_pending;
    bool m_hasPending = false;
    int m_pendingPosition = -1;

    int m_words = 0, m_characters = 0;
    QTimer m_statsTimer;

    QString m_message;
    bool m_messageIsError = false;

    QFileSystemWatcher m_watcher;
    QDateTime m_savedTime;
    qint64 m_savedSize = -1;
    bool m_changedOnDisk = false;
    QList<QMetaObject::Connection> m_connections;
};
