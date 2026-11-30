#include "highlighter.h"

#include <QFileInfo>
#include <QSet>

namespace {
enum State { Normal = 0, BacktickFence = 1, TildeFence = 2, BlockComment = 3 };

QTextCharFormat colored(const QColor &color, bool bold = false, bool italic = false) {
    QTextCharFormat format;
    format.setForeground(color);
    if (bold)
        format.setFontWeight(QFont::Bold);
    if (italic)
        format.setFontItalic(true);
    return format;
}
} // namespace

Highlighter::Highlighter(QTextDocument *document) : QSyntaxHighlighter(document) {}

void Highlighter::setMode(Mode mode) {
    if (mode == m_mode)
        return;
    m_mode = mode;
    rehighlight();
}

void Highlighter::setPalette(const Palette &palette) {
    m_palette = palette;
    if (m_mode != None)
        rehighlight();
}

Highlighter::Mode Highlighter::modeForPath(const QString &path, int kind) {
    if (kind == 1)
        return Markdown;
    if (kind == 2)
        return Markup;
    if (kind != 0)
        return None;
    const QFileInfo info(path);
    const QString suffix = info.suffix().toLower();
    const QString name = info.fileName().toLower();
    static const QSet<QString> markup{"xml", "svg", "xsl", "plist", "vue", "ui", "qrc", "xaml"};
    static const QSet<QString> clike{"c",    "h",   "cpp", "hpp",   "cc",   "cxx",  "hh",  "js",  "mjs", "cjs",
                                     "ts",   "tsx", "jsx", "java",  "cs",   "go",   "rs",  "swift", "kt", "kts",
                                     "scala", "css", "scss", "less", "json", "jsonc", "qml", "dart", "php", "zig",
                                     "glsl", "frag", "vert", "proto", "gradle", "groovy", "sql", "lua"};
    static const QSet<QString> script{"py",   "sh",   "bash", "zsh", "fish", "rb",   "pl",  "toml", "yaml", "yml",
                                      "conf", "ini",  "cfg",  "r",   "nix",  "cmake", "env", "desktop", "service",
                                      "pro",  "pri",  "mk",   "tf",  "properties", "gitignore", "editorconfig"};
    static const QSet<QString> scriptNames{"makefile", "dockerfile", "pkgbuild", "containerfile", ".bashrc",
                                           ".zshrc",   ".profile",   "justfile", "cmakelists.txt"};
    if (markup.contains(suffix))
        return Markup;
    if (clike.contains(suffix))
        return CLike;
    if (script.contains(suffix) || scriptNames.contains(name))
        return Script;
    return None;
}

void Highlighter::apply(const QRegularExpression &pattern, const QString &text, const QTextCharFormat &format,
                        int group) {
    for (auto it = pattern.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const qsizetype start = match.capturedStart(group), length = match.capturedLength(group);
        for (qsizetype i = start; i < start + length; ++i) {
            QTextCharFormat merged = this->format(int(i));
            merged.merge(format);
            setFormat(int(i), 1, merged);
        }
    }
}

void Highlighter::highlightBlock(const QString &text) {
    setCurrentBlockState(Normal);
    switch (m_mode) {
    case Markdown: markdown(text); break;
    case Markup: markup(text); break;
    case CLike:
    case Script: code(text); break;
    case None: break;
    }
}

void Highlighter::markdown(const QString &text) {
    QTextCharFormat codeFormat = colored(m_palette.green);
    codeFormat.setBackground(m_palette.codeBackground);

    static const QRegularExpression fence(R"(^\s{0,3}(`{3,}|~{3,}))");
    const auto fenceMatch = fence.match(text);
    const int previous = previousBlockState();
    if (previous == BacktickFence || previous == TildeFence) {
        setFormat(0, int(text.size()), codeFormat);
        const bool closes = fenceMatch.hasMatch() && fenceMatch.captured(1)[0] == (previous == BacktickFence ? '`' : '~') &&
                            text.trimmed().size() == fenceMatch.captured(1).size();
        setCurrentBlockState(closes ? Normal : previous);
        return;
    }
    if (fenceMatch.hasMatch()) {
        setFormat(0, int(text.size()), codeFormat);
        setFormat(int(fenceMatch.capturedEnd(1)), int(text.size() - fenceMatch.capturedEnd(1)),
                  colored(m_palette.dim, false, true));
        setCurrentBlockState(fenceMatch.captured(1)[0] == '`' ? BacktickFence : TildeFence);
        return;
    }
    // Indented code (four spaces or a tab) outside of lists is code too.
    static const QRegularExpression indented(R"(^(    |\t)\S)");
    static const QRegularExpression heading(R"(^\s{0,3}(#{1,6})\s.*$)");
    static const QRegularExpression rule(R"(^\s{0,3}([-*_])(\s*\1){2,}\s*$)");
    static const QRegularExpression quote(R"(^\s*(>+).*$)");
    static const QRegularExpression list(R"(^\s*([-*+]|\d+[.)])\s)");
    static const QRegularExpression task(R"(^\s*[-*+]\s(\[[ xX]\]))");
    static const QRegularExpression bold(R"((\*\*|__)(?=\S)(.+?)(?<=\S)\1)");
    static const QRegularExpression italic(R"((?<![*\w])\*(?=[^\s*])([^*]+?)(?<=\S)\*(?!\*)|(?<![_\w])_(?=\S)([^_]+?)(?<=\S)_(?!\w))");
    static const QRegularExpression strike(R"(~~(?=\S)(.+?)(?<=\S)~~)");
    static const QRegularExpression link(R"(!?\[([^\]]*)\]\(([^)\s]*)(\s+"[^"]*")?\))");
    static const QRegularExpression reference(R"(^\s{0,3}\[[^\]]+\]:\s+\S+.*$)");
    static const QRegularExpression url(R"(<?https?://[^\s<>()]+>?)");
    static const QRegularExpression tag(R"(</?[A-Za-z][^>]*>)");
    static const QRegularExpression inlineCode(R"((`+)(.+?)\1)");
    static const QRegularExpression table(R"(\|)");

    if (indented.match(text).hasMatch() && !list.match(text).hasMatch()) {
        setFormat(0, int(text.size()), codeFormat);
        return;
    }
    if (rule.match(text).hasMatch()) {
        setFormat(0, int(text.size()), colored(m_palette.muted, true));
        return;
    }
    if (const auto match = heading.match(text); match.hasMatch()) {
        const int level = int(match.capturedLength(1));
        const QColor color = level <= 2 ? m_palette.accent : level <= 4 ? m_palette.blue : m_palette.cyan;
        setFormat(0, int(text.size()), colored(color, true));
        setFormat(int(match.capturedStart(1)), level, colored(m_palette.dim, true));
    }
    if (const auto match = quote.match(text); match.hasMatch()) {
        setFormat(0, int(text.size()), colored(m_palette.cyan, false, true));
        setFormat(int(match.capturedStart(1)), int(match.capturedLength(1)), colored(m_palette.dim, true));
    }
    if (reference.match(text).hasMatch()) {
        setFormat(0, int(text.size()), colored(m_palette.dim));
        return;
    }
    apply(list, text, colored(m_palette.accent, true), 1);
    apply(task, text, colored(m_palette.yellow, true), 1);
    apply(table, text, colored(m_palette.dim));

    QTextCharFormat boldFormat;
    boldFormat.setFontWeight(QFont::Bold);
    apply(bold, text, boldFormat);
    QTextCharFormat italicFormat;
    italicFormat.setFontItalic(true);
    apply(italic, text, italicFormat);
    QTextCharFormat strikeFormat = colored(m_palette.dim);
    strikeFormat.setFontStrikeOut(true);
    apply(strike, text, strikeFormat);
    apply(tag, text, colored(m_palette.muted));

    for (auto it = link.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const bool image = match.captured(0).startsWith('!');
        setFormat(int(match.capturedStart(0)), int(match.capturedLength(0)), colored(m_palette.dim));
        QTextCharFormat label = colored(image ? m_palette.magenta : m_palette.blue);
        setFormat(int(match.capturedStart(1)), int(match.capturedLength(1)), label);
        QTextCharFormat target = colored(m_palette.dim);
        target.setFontUnderline(true);
        setFormat(int(match.capturedStart(2)), int(match.capturedLength(2)), target);
    }
    for (auto it = url.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        // Inside a [label](target) the link pass already colored it.
        if (format(int(match.capturedStart())).fontUnderline())
            continue;
        QTextCharFormat f = colored(m_palette.blue);
        f.setFontUnderline(true);
        setFormat(int(match.capturedStart()), int(match.capturedLength()), f);
    }
    // Code spans win over everything inside them.
    for (auto it = inlineCode.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        setFormat(int(match.capturedStart()), int(match.capturedLength()), codeFormat);
    }
}

void Highlighter::markup(const QString &text, int from) {
    const QTextCharFormat comment = colored(m_palette.muted, false, true);
    int start = from;
    if (previousBlockState() == BlockComment && from == 0) {
        const qsizetype end = text.indexOf("-->");
        if (end < 0) {
            setFormat(0, int(text.size()), comment);
            setCurrentBlockState(BlockComment);
            return;
        }
        setFormat(0, int(end + 3), comment);
        start = int(end + 3);
    }
    static const QRegularExpression tagName(R"(</?([A-Za-z][\w:.-]*))");
    static const QRegularExpression attribute(R"(\s([A-Za-z_:][\w:.-]*)\s*=)");
    static const QRegularExpression value(R"re(=\s*("[^"]*"|'[^']*'))re");
    static const QRegularExpression entity(R"(&[#\w]+;)");
    static const QRegularExpression doctype(R"(<![A-Za-z][^>]*>|<\?[^>]*\?>)");
    static const QRegularExpression bracket(R"(</?|/?>)");

    const QString part = text.mid(start);
    QString masked = QString(start, ' ') + part;
    // Within tags only: color brackets, names, attributes, and values.
    static const QRegularExpression wholeTag(R"(<[^>]*>?)");
    for (auto it = wholeTag.globalMatch(masked, start); it.hasNext();) {
        const auto match = it.next();
        if (match.captured(0).startsWith("<!--"))
            continue;
        const QString tag = match.captured(0);
        const int offset = int(match.capturedStart());
        auto applyIn = [&](const QRegularExpression &re, const QTextCharFormat &f, int group) {
            for (auto t = re.globalMatch(tag); t.hasNext();) {
                const auto m = t.next();
                setFormat(offset + int(m.capturedStart(group)), int(m.capturedLength(group)), f);
            }
        };
        applyIn(bracket, colored(m_palette.dim), 0);
        applyIn(tagName, colored(m_palette.blue, true), 1);
        applyIn(attribute, colored(m_palette.yellow), 1);
        applyIn(value, colored(m_palette.green), 1);
    }
    apply(entity, masked, colored(m_palette.magenta));
    apply(doctype, masked, colored(m_palette.muted, true));

    // Comments last, so they cover whatever looked like tags inside them.
    qsizetype at = text.indexOf("<!--", start);
    while (at >= 0) {
        const qsizetype end = text.indexOf("-->", at + 4);
        if (end < 0) {
            setFormat(int(at), int(text.size() - at), comment);
            setCurrentBlockState(BlockComment);
            return;
        }
        setFormat(int(at), int(end + 3 - at), comment);
        at = text.indexOf("<!--", end + 3);
    }
}

void Highlighter::code(const QString &text) {
    const bool clike = m_mode == CLike;
    const QTextCharFormat comment = colored(m_palette.dim, false, true);
    static const QRegularExpression strings(R"re("(?:[^"\\]|\\.)*"?|'(?:[^'\\]|\\.)*'?|`(?:[^`\\]|\\.)*`?)re");
    static const QRegularExpression numbers(R"(\b(0[xX][0-9a-fA-F_]+|\d[\d_]*(\.\d+)?([eE][+-]?\d+)?)\b)");
    static const QRegularExpression keywords(
        R"(\b(if|else|elif|for|while|do|return|function|fn|func|def|class|struct|enum|interface|trait|impl|)"
        R"(import|from|export|const|let|var|mut|static|public|private|protected|new|delete|true|false|null|nil|)"
        R"(None|True|False|self|this|void|int|char|bool|float|double|auto|switch|case|break|continue|default|)"
        R"(try|catch|except|finally|throw|raise|with|as|in|is|not|and|or|lambda|yield|async|await|match|pub|use|)"
        R"(mod|package|type|extends|implements|namespace|using|template|typename|sizeof|then|fi|esac|done|local|)"
        R"(echo|export|unsafe|where|loop|go|defer|chan|select|override|virtual|final|extern|inline|signed|)"
        R"(unsigned|long|short|string|end|begin|require|module|include|define)\b)");
    static const QRegularExpression scriptKeys(R"(^\s*\[[^\]]+\]\s*$|^\s*[\w.-]+\s*(?==|:\s))");
    static const QRegularExpression preprocessor(R"(^\s*#\s*\w+)");

    apply(numbers, text, colored(m_palette.orange));
    apply(keywords, text, colored(m_palette.magenta, true));
    if (!clike)
        apply(scriptKeys, text, colored(m_palette.blue));
    else
        apply(preprocessor, text, colored(m_palette.cyan));

    // Strings, then comments, skipping comment markers that sit in strings.
    QList<QPair<qsizetype, qsizetype>> stringRanges;
    int start = 0;
    if (clike && previousBlockState() == BlockComment) {
        const qsizetype end = text.indexOf("*/");
        if (end < 0) {
            setFormat(0, int(text.size()), comment);
            setCurrentBlockState(BlockComment);
            return;
        }
        setFormat(0, int(end + 2), comment);
        start = int(end + 2);
    }
    for (auto it = strings.globalMatch(text, start); it.hasNext();) {
        const auto match = it.next();
        // A lone apostrophe in a comment or prose isn't a string in scripts.
        if (!clike && match.captured(0).size() == 1)
            continue;
        stringRanges.append({match.capturedStart(), match.capturedEnd()});
        setFormat(int(match.capturedStart()), int(match.capturedLength()), colored(m_palette.green));
    }
    auto inString = [&](qsizetype at) {
        for (const auto &range : stringRanges)
            if (at >= range.first && at < range.second)
                return true;
        return false;
    };
    for (qsizetype i = start; i < text.size(); ++i) {
        if (inString(i))
            continue;
        if (clike && text.mid(i, 2) == "//") {
            setFormat(int(i), int(text.size() - i), comment);
            return;
        }
        if (clike && text.mid(i, 2) == "/*") {
            const qsizetype end = text.indexOf("*/", i + 2);
            if (end < 0) {
                setFormat(int(i), int(text.size() - i), comment);
                setCurrentBlockState(BlockComment);
                return;
            }
            setFormat(int(i), int(end + 2 - i), comment);
            i = end + 1;
            continue;
        }
        if (!clike && text[i] == '#' && (i == 0 || text[i - 1].isSpace())) {
            setFormat(int(i), int(text.size() - i), comment);
            return;
        }
        if (!clike && text[i] == ';' && text.left(i).trimmed().isEmpty()) {
            setFormat(int(i), int(text.size() - i), comment);
            return;
        }
    }
}
