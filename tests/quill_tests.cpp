#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextList>
#include <QtTest>

#include "document.h"
#include "docx.h"
#include "formats.h"
#include "markdownwriter.h"
#include "odt.h"
#include "theme.h"
#include "translator.h"
#include "ziparchive.h"

namespace {
const char *const Sample = "# Title\n\nSome **bold**, *italic*, and `code` with a [link](https://example.com).\n\n"
                           "- one\n- two\n\n1. first\n2. second\n\n> quoted\n\n```\nfenced\ncode\n```\n\n"
                           "| A | B |\n| --- | --- |\n| 1 | 2 |\n";

QString write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return {};
    file.write(contents);
    return path;
}

QByteArray read(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
} // namespace

class QuillTests : public QObject {
    Q_OBJECT

private slots:
    // ---------------------------------------------------------------- formats

    void formatsFollowExtensions() {
        QCOMPARE(Formats::idForPath("a/notes.MD"), QString("md"));
        QCOMPARE(Formats::idForPath("report.docx"), QString("docx"));
        QCOMPARE(Formats::idForPath("page.htm"), QString("html"));
        QCOMPARE(Formats::idForPath("script.py"), QString("txt"));
        QCOMPARE(Formats::idForPath("Makefile"), QString("txt"));
        QVERIFY(Formats::byId("pdf").exportOnly);
    }

    void textKeepsEncodingAndLineEndings() {
        QString text;
        Formats::TextStyle style;
        QString error;
        QVERIFY(Formats::decodeText("\xEF\xBB\xBFone\r\ntwo\r\n", &text, &style, &error));
        QCOMPARE(text, QString("one\ntwo\n"));
        QVERIFY(style.bom);
        QVERIFY(style.crlf);
        QCOMPARE(Formats::encodeText(text, style), QByteArray("\xEF\xBB\xBFone\r\ntwo\r\n"));

        QVERIFY(Formats::decodeText("caf\xE9\n", &text, &style, &error));
        QCOMPARE(style.encoding, QString("ISO-8859-1"));
        QCOMPARE(text, QString::fromUtf8("café\n"));
        QCOMPARE(Formats::encodeText(text, style), QByteArray("caf\xE9\n"));
    }

    void binaryFilesAreRefused() {
        QString text, error;
        Formats::TextStyle style;
        QVERIFY(!Formats::decodeText(QByteArray("abc\0def", 7), &text, &style, &error));
        QVERIFY(!error.isEmpty());
    }

    void zipRoundTrips() {
        const QByteArray big(100000, 'x');
        const QByteArray archive = Zip::write({{"mimetype", "text/plain", true}, {"dir/big.txt", big}});
        QHash<QString, QByteArray> files;
        QString error;
        QVERIFY2(Zip::read(archive, &files, &error), qPrintable(error));
        QCOMPARE(files.value("mimetype"), QByteArray("text/plain"));
        QCOMPARE(files.value("dir/big.txt"), big);
        QVERIFY(archive.size() < 2000); // deflated
        QVERIFY(!Zip::read("not a zip", &files, &error));
    }

    void markdownWriterWritesWhatAPersonWould() {
        QTextDocument document;
        Formats::render(Kind::Markdown, Sample, &document);
        const QString markdown = MarkdownWriter::fromDocument(&document);
        QVERIFY(markdown.startsWith("# Title\n"));
        QVERIFY(markdown.contains("**bold**"));
        QVERIFY(markdown.contains("*italic*"));
        QVERIFY(markdown.contains("`code`"));
        QVERIFY(markdown.contains("[link](https://example.com)"));
        QVERIFY(markdown.contains("- one\n- two"));
        QVERIFY(markdown.contains("1. first\n2. second"));
        QVERIFY(markdown.contains("> quoted"));
        QVERIFY(markdown.contains("```\nfenced\ncode\n```"));
        QVERIFY(markdown.contains("| A | B |\n| --- | --- |\n| 1 | 2 |"));
    }

    void docxRoundTripsStructure() {
        QByteArray bytes;
        QString error;
        QVERIFY(Formats::encode(Kind::Markdown, Sample, "docx", &bytes, &error));
        QTextDocument document;
        QStringList warnings;
        QVERIFY2(Docx::read(bytes, &document, &warnings, &error), qPrintable(error));
        const QString markdown = MarkdownWriter::fromDocument(&document);
        QVERIFY2(markdown.startsWith("# Title"), qPrintable(markdown));
        QVERIFY(markdown.contains("**bold**"));
        QVERIFY(markdown.contains("[link](https://example.com)"));
        QVERIFY(markdown.contains("- one\n- two"));
        QVERIFY(markdown.contains("1. first"));
        QVERIFY(markdown.contains("> quoted"));
        QVERIFY(markdown.contains("```"));
        QVERIFY(markdown.contains("| 1 | 2 |"));
        QVERIFY(warnings.isEmpty());
    }

    void odtRoundTripsStructure() {
        QByteArray bytes;
        QString error;
        QVERIFY(Formats::encode(Kind::Markdown, Sample, "odt", &bytes, &error));
        QHash<QString, QByteArray> files;
        QVERIFY(Zip::read(bytes, &files, &error));
        QVERIFY(files.value("content.xml").contains("<text:h"));
        QTextDocument document;
        QVERIFY2(Odt::read(bytes, &document, nullptr, &error), qPrintable(error));
        const QString markdown = MarkdownWriter::fromDocument(&document);
        QVERIFY2(markdown.startsWith("# Title"), qPrintable(markdown));
        QVERIFY(markdown.contains("1. first"));
        QVERIFY(markdown.contains("| A | B |"));
    }

    void convertsToPlainTextAndHtml() {
        const QString plain = Formats::convert(Kind::Markdown, Sample, Kind::Plain);
        QVERIFY(plain.startsWith("Title\n\n"));
        QVERIFY(plain.contains(QString(QChar(0x2022)) + " one"));
        QVERIFY(plain.contains("1. first"));
        QVERIFY(plain.contains("A\tB"));
        QVERIFY(!plain.contains("**"));

        const QString html = Formats::convert(Kind::Markdown, Sample, Kind::Html, "Notes");
        QVERIFY(html.contains("<title>Notes</title>"));
        QVERIFY(html.contains("<h1>Title</h1>"));
        QVERIFY(html.contains("<strong>bold</strong>"));
        QVERIFY(html.contains("<a href=\"https://example.com\">link</a>"));
        QVERIFY(html.contains("<ol>"));
        QVERIFY(html.contains("<pre><code>fenced\ncode</code></pre>"));
    }

    void pdfExports() {
        QByteArray bytes;
        QString error;
        QVERIFY(Formats::encode(Kind::Markdown, Sample, "pdf", &bytes, &error));
        QVERIFY(bytes.startsWith("%PDF"));
    }

    void lossinessIsReported() {
        QVERIFY(Formats::isLossy(Kind::Rich, "txt"));
        QVERIFY(Formats::isLossy(Kind::Rich, "md"));
        QVERIFY(!Formats::isLossy(Kind::Markdown, "docx"));
        QVERIFY(!Formats::isLossy(Kind::Plain, "md"));
    }

    // ---------------------------------------------------------------- documents

    void savesAtomicallyKeepingLineEndings() {
        QTemporaryDir dir;
        const QString path = write(dir.filePath("notes.txt"), "a\r\nb\r\n");
        Document document;
        QString error;
        QVERIFY(document.loadFile(path, &error));
        QVERIFY(document.crlf());
        QTextCursor(document.document()).insertText("start ");
        QVERIFY(document.modified());
        QVERIFY(document.save());
        QVERIFY(!document.modified());
        QCOMPARE(read(path), QByteArray("start a\r\nb\r\n"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList{"notes.txt"});
    }

    void saveAsAnotherFormatConvertsTheTab() {
        QTemporaryDir dir;
        const QString path = write(dir.filePath("notes.md"), Sample);
        Document document;
        QString error;
        QVERIFY(document.loadFile(path, &error));
        QCOMPARE(document.kind(), int(Kind::Markdown));
        const QString docx = dir.filePath("notes.docx");
        QVERIFY(document.saveAs(docx, "docx"));
        QCOMPARE(document.kind(), int(Kind::Rich));
        QCOMPARE(document.path(), docx);
        QCOMPARE(read(path), QByteArray(Sample)); // the original is untouched
        QVERIFY(read(docx).startsWith("PK"));
    }

    void exportLeavesTheDocumentAlone() {
        QTemporaryDir dir;
        const QString path = write(dir.filePath("notes.md"), Sample);
        Document document;
        QString error;
        QVERIFY(document.loadFile(path, &error));
        QVERIFY(document.exportTo(dir.filePath("notes.pdf"), "pdf"));
        QCOMPARE(document.kind(), int(Kind::Markdown));
        QCOMPARE(document.path(), QFileInfo(path).absoluteFilePath());
        QVERIFY(read(dir.filePath("notes.pdf")).startsWith("%PDF"));
    }

    void convertingInPlaceAsksWhereToSave() {
        QTemporaryDir dir;
        const QString path = write(dir.filePath("notes.md"), Sample);
        Document document;
        QString error;
        QVERIFY(document.loadFile(path, &error));
        document.convertTo(int(Kind::Rich));
        QCOMPARE(document.kind(), int(Kind::Rich));
        QVERIFY(document.path().isEmpty());
        QCOMPARE(document.suggestedName(), QString("notes.docx"));
        QVERIFY(!document.save()); // no path: the window asks
        QCOMPARE(read(path), QByteArray(Sample));
    }

    void markdownCommandsEditMarkup() {
        Document document;
        document.setContent(Kind::Markdown, "hello world");
        document.setSelectionStart(6);
        document.setSelectionEnd(11);
        document.setCursorPosition(11);
        document.toggleBold();
        QCOMPARE(document.content(), QString("hello **world**"));
        document.setSelectionStart(8);
        document.setSelectionEnd(13);
        document.toggleBold();
        QCOMPARE(document.content(), QString("hello world"));
        document.setSelectionStart(0);
        document.setSelectionEnd(0);
        document.setCursorPosition(0);
        document.setHeading(2);
        QCOMPARE(document.content(), QString("## hello world"));
        document.toggleList(1);
        QCOMPARE(document.content(), QString("- ## hello world"));
    }

    void richCommandsFormat() {
        Document document;
        document.setContent(Kind::Rich, "<p>hello world</p>");
        document.setSelectionStart(0);
        document.setSelectionEnd(5);
        document.setCursorPosition(5);
        document.toggleBold();
        QVERIFY(document.bold());
        QTextCursor cursor(document.document());
        cursor.setPosition(2);
        QCOMPARE(cursor.charFormat().fontWeight(), int(QFont::Bold));
        cursor.setPosition(8);
        QVERIFY(cursor.charFormat().fontWeight() < QFont::DemiBold);
        document.setHeading(1);
        QCOMPARE(document.document()->begin().blockFormat().headingLevel(), 1);
        document.toggleList(2);
        QVERIFY(document.document()->begin().textList());
    }

    void findAndReplace() {
        Document document;
        document.setContent(Kind::Plain, "cat Cat cat\ncatalog");
        QCOMPARE(document.countMatches("cat", false, false, false), 4);
        QCOMPARE(document.countMatches("cat", true, false, false), 3);
        QCOMPARE(document.countMatches("cat", false, true, false), 3);
        QCOMPARE(document.countMatches("c.t", false, false, true), 4);
        QCOMPARE(document.replaceAll("(c)at", "\\1og", false, true, true), 3);
        QCOMPARE(document.content(), QString("cog Cog cog\ncatalog"));
        document.document()->undo();
        QCOMPARE(document.content(), QString("cat Cat cat\ncatalog")); // one undo step
    }

    void lineCommands() {
        Document document;
        document.setContent(Kind::Plain, "b\na\nc");
        document.setSelectionStart(0);
        document.setSelectionEnd(5);
        document.setCursorPosition(5);
        document.sortLines();
        QCOMPARE(document.content(), QString("a\nb\nc"));
        document.setSelectionStart(0);
        document.setSelectionEnd(0);
        document.setCursorPosition(0);
        document.duplicateLines();
        QCOMPARE(document.content(), QString("a\na\nb\nc"));
        document.moveLines(1);
        QCOMPARE(document.content(), QString("a\na\nb\nc"));
    }

    // ---------------------------------------------------------------- theme

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
        QVERIFY(!theme.light());
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml",
              "mode = \"light\"\naccent = \"#112233\"\nbackground = \"#FAF4ED\"\nforeground = \"#575279\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
        QCOMPARE(theme.background(), QString("#faf4ed"));
        QVERIFY(theme.light());
        // Colors the theme leaves out are derived from the ones it has.
        QVERIFY(QColor(theme.darkBackground()).isValid());
        QVERIFY(theme.darkBackground() != theme.background());
    }

    void themeFollowsChanges() {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#111111\"\n");
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#111111"));
        // A theme switch replaces the file rather than editing it.
        QFile::remove(dir.path() + "/theme/colors.toml");
        write(dir.path() + "/theme/colors.toml", "accent = \"#222222\"\n");
        QTRY_COMPARE(theme.accent(), QString("#222222"));
    }

    void themeFollowsHyprlandRounding() {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        QVERIFY(!write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n").isEmpty());
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        write(response, "{\"int\":0}");
        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        write(response, "{\"int\":6}");
        QTRY_COMPARE(theme.radius(), 6);
    }

    // ---------------------------------------------------------------- translator

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n words": {"one": "%n word", "other": "%n words"}})");
        write(dir.path() + "/ru.json",
              R"({"%n words": {"one": "%n слово", "few": "%n слова", "many": "%n слов", "other": "%n слова"}})");
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n words", nullptr, 21), QString("%n слово"));
        QCOMPARE(translator.translate("Main", "%n words", nullptr, 25), QString("%n слов"));
    }

    void bundledCatalogsAreValidJson() {
        const QDir catalogs(QFINDTESTDATA("../src/i18n"));
        QVERIFY(catalogs.exists());
        for (const auto &name : catalogs.entryList({"*.json"})) {
            QJsonParseError error;
            QJsonDocument::fromJson(read(catalogs.filePath(name)), &error);
            QVERIFY2(error.error == QJsonParseError::NoError, qPrintable(name + ": " + error.errorString()));
        }
    }
};

QTEST_MAIN(QuillTests)
#include "quill_tests.moc"
