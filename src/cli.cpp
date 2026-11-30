// The command layout follows Hype's cli.cpp (MIT, David Heinemeier Hansson).
#include "cli.h"

#include "formats.h"
#include "richmodel.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextBlock>
#include <QTextDocument>
#include <cstdio>

namespace {
void print(FILE *stream, const QString &text) { fprintf(stream, "%s\n", qPrintable(text)); }
void print(const QJsonObject &object) { fprintf(stdout, "%s", QJsonDocument(object).toJson().constData()); }

int fail(bool json, const QString &message) {
    if (json)
        fprintf(stderr, "%s", QJsonDocument(QJsonObject{{"ok", false}, {"error", message}}).toJson().constData());
    else
        print(stderr, "quill: " + message);
    return 1;
}

struct Command {
    QCommandLineParser parser;
    QCommandLineOption json{"json", "Print the result as JSON"};
    Command(const QString &name, const QString &description) {
        parser.setApplicationDescription(description);
        parser.addHelpOption();
        parser.addOption(json);
        parser.addPositionalArgument(name, description, name);
    }
    QString argument(int index) const { return parser.positionalArguments().value(index); }
};

int convert(const QStringList &arguments) {
    Command command("convert", "Convert a document to another format.");
    command.parser.addPositionalArgument("input", "File to read (.txt, .md, .html, .docx, .odt, or any text)");
    command.parser.addPositionalArgument("output", "File to write; its extension picks the format");
    QCommandLineOption to({"t", "to"}, "Output format when the extension doesn't say: txt, md, html, docx, odt, pdf",
                          "format");
    QCommandLineOption force({"f", "force"}, "Overwrite the output if it exists");
    command.parser.addOption(to);
    command.parser.addOption(force);
    command.parser.process(arguments);
    const bool json = command.parser.isSet(command.json);

    const QString input = command.argument(1), output = command.argument(2);
    if (input.isEmpty() || output.isEmpty())
        return fail(json, "Usage: quill convert <input> <output> [--to format]");
    QString formatId = command.parser.value(to);
    if (formatId.isEmpty()) {
        const QString suffix = QFileInfo(output).suffix().toLower();
        bool known = false;
        for (const auto &format : Formats::all())
            known = known || format.extensions.contains(suffix);
        if (!known && suffix.isEmpty())
            return fail(json, "The output has no extension; say the format with --to.");
        formatId = Formats::idForPath(output);
    } else {
        bool valid = false;
        for (const auto &format : Formats::all())
            valid = valid || format.id == formatId;
        if (!valid)
            return fail(json, "Unknown format " + formatId + ". Run quill formats to list them.");
    }
    if (QFileInfo(input).absoluteFilePath() == QFileInfo(output).absoluteFilePath())
        return fail(json, "Input and output are the same file; Quill never overwrites the original.");
    if (QFileInfo::exists(output) && !command.parser.isSet(force))
        return fail(json, output + " already exists. Pass --force to overwrite it.");

    Formats::Loaded loaded;
    QString error;
    if (!Formats::load(input, &loaded, &error))
        return fail(json, error);
    QByteArray bytes;
    if (!Formats::encode(loaded.kind, loaded.content, formatId, &bytes, &error, {}, QFileInfo(output).completeBaseName(),
                         loaded.document.get()))
        return fail(json, error);
    if (!Formats::writeFile(output, bytes, &error))
        return fail(json, error);

    if (json) {
        print(QJsonObject{{"ok", true},
                          {"input", QFileInfo(input).absoluteFilePath()},
                          {"output", QFileInfo(output).absoluteFilePath()},
                          {"from", loaded.formatId},
                          {"to", formatId},
                          {"bytes", qint64(bytes.size())},
                          {"warnings", QJsonArray::fromStringList(loaded.warnings)}});
    } else {
        for (const auto &warning : loaded.warnings)
            print(stderr, "quill: warning: " + warning);
        print(stdout, "Wrote " + output + " (" + Formats::displayName(formatId) + ")");
    }
    return 0;
}

int formats(const QStringList &arguments) {
    Command command("formats", "List the formats Quill reads and writes.");
    command.parser.process(arguments);
    QJsonArray list;
    for (const auto &format : Formats::all()) {
        if (command.parser.isSet(command.json)) {
            list.append(QJsonObject{{"id", format.id},
                                    {"name", format.name},
                                    {"extensions", QJsonArray::fromStringList(format.extensions)},
                                    {"read", format.readable},
                                    {"write", true},
                                    {"editAs", Formats::kindName(format.kind)}});
        } else {
            print(stdout, QString("%1  %2  %3%4")
                              .arg(format.id, -5)
                              .arg(format.name, -18)
                              .arg("." + format.extensions.join(" ."), -26)
                              .arg(format.readable ? "read, write" : "write only"));
        }
    }
    if (command.parser.isSet(command.json))
        print(QJsonObject{{"formats", list}});
    else
        print(stdout, "\nAny other file opens as plain text.");
    return 0;
}

int info(const QStringList &arguments) {
    Command command("info", "Describe a document: format, encoding, lines, words.");
    command.parser.addPositionalArgument("file", "Document to describe");
    command.parser.process(arguments);
    const bool json = command.parser.isSet(command.json);
    const QString path = command.argument(1);
    if (path.isEmpty())
        return fail(json, "Usage: quill info <file>");
    Formats::Loaded loaded;
    QString error;
    if (!Formats::load(path, &loaded, &error))
        return fail(json, error);
    QTextDocument document;
    if (loaded.document)
        copyDocument(loaded.document.get(), &document);
    else
        Formats::render(loaded.kind, loaded.content, &document);
    const QString text = Formats::isSourceKind(loaded.kind) ? loaded.content : document.toPlainText();
    static const QRegularExpression word(R"([\p{L}\p{N}][\p{L}\p{N}'’_-]*)");
    int words = 0;
    for (auto it = word.globalMatch(document.toPlainText()); it.hasNext(); it.next())
        ++words;
    int headings = 0;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next())
        headings += block.blockFormat().headingLevel() > 0;
    const int lines = text.isEmpty() ? 0 : int(text.count('\n')) + (text.endsWith('\n') ? 0 : 1);
    if (json) {
        print(QJsonObject{{"path", QFileInfo(path).absoluteFilePath()},
                          {"format", loaded.formatId},
                          {"editAs", Formats::kindName(loaded.kind)},
                          {"encoding", Formats::isSourceKind(loaded.kind) ? loaded.style.encoding : QString()},
                          {"lineEndings", loaded.style.crlf ? "CRLF" : "LF"},
                          {"lines", lines},
                          {"words", words},
                          {"characters", int(document.toPlainText().size())},
                          {"headings", headings},
                          {"warnings", QJsonArray::fromStringList(loaded.warnings)}});
    } else {
        print(stdout, QString("%1\n  format:     %2\n  encoding:   %3, %4\n  lines:      %5\n  words:      %6\n"
                              "  characters: %7\n  headings:   %8")
                          .arg(path, Formats::displayName(loaded.formatId), loaded.style.encoding,
                               loaded.style.crlf ? "CRLF" : "LF")
                          .arg(lines)
                          .arg(words)
                          .arg(document.toPlainText().size())
                          .arg(headings));
        for (const auto &warning : loaded.warnings)
            print(stdout, "  warning:    " + warning);
    }
    return 0;
}

// As Hype does: one shared copy, linked into Claude Code, found directly by Codex.
int skill(const QStringList &arguments) {
    Command command("skill", "Print the agent skill, or install it for your coding agents with: skill install.");
    command.parser.addPositionalArgument("install", "Copy to ~/.agents/skills/quill and link into ~/.claude/skills",
                                         "[install]");
    command.parser.process(arguments);
    QFile bundled(":/skill.md");
    if (!bundled.open(QIODevice::ReadOnly))
        return 1;
    const QByteArray text = bundled.readAll();
    if (command.argument(1).isEmpty()) {
        fputs(text.constData(), stdout);
        return 0;
    }
    if (command.argument(1) != "install")
        return fail(false, "Use quill skill to print the skill, or quill skill install.");
    const QDir home = QDir::home();
    const QString directory = home.filePath(".agents/skills/quill");
    QSaveFile file(directory + "/SKILL.md");
    if (!QDir().mkpath(directory) || !file.open(QIODevice::WriteOnly) || file.write(text) < 0 || !file.commit())
        return fail(false, "Could not write " + file.fileName());
    print(stdout, "Installed " + file.fileName());
    if (!home.exists(".claude"))
        return 0;
    const QString link = home.filePath(".claude/skills/quill");
    const QFileInfo existing(link);
    if (existing.isSymLink())
        QFile::remove(link);
    else if (existing.exists())
        return fail(false, link + " exists and is not a link; leaving it alone.");
    if (!home.mkpath(".claude/skills") || !QFile::link("../../.agents/skills/quill", link))
        return fail(false, "Could not link " + link);
    print(stdout, "Linked " + link);
    return 0;
}

int help(const QStringList &arguments) {
    const QString topic = arguments.value(2);
    if (isCliCommand(topic) && topic != "help")
        return runCli({arguments[0], topic, "--help"});
    print(stdout, "Usage: quill [file...]\n       quill <command> [options]\n\n" + cliSummary());
    return 0;
}
} // namespace

QString cliSummary() {
    return "Editor:\n"
           "  [open] [file...]                Open files in the editor\n\n"
           "Commands that need no display (quill help <command> for options):\n"
           "  convert <input> <output>        Convert between txt, md, html, docx, odt, and pdf\n"
           "  formats                         List the formats\n"
           "  info <file>                     Format, encoding, lines, and words of a file\n"
           "  skill [install]                 Print the skill for coding agents, or install it";
}

bool isCliCommand(const QString &word) {
    return QStringList{"convert", "formats", "info", "skill", "help"}.contains(word);
}

int runCli(const QStringList &arguments) {
    const QString command = arguments.value(1);
    return command == "convert"   ? convert(arguments)
           : command == "formats" ? formats(arguments)
           : command == "info"    ? info(arguments)
           : command == "skill"   ? skill(arguments)
                                  : help(arguments);
}
