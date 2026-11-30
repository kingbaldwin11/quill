#include "odt.h"

#include "richmodel.h"
#include "ziparchive.h"

#include <QBuffer>
#include <QColor>
#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>
#include <QXmlStreamReader>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("Odt", text); }

QString attribute(const QXmlStreamReader &x, const QString &name) {
    for (const auto &a : x.attributes())
        if (a.name() == name)
            return a.value().toString();
    return {};
}

// "12pt", "0.5in", "1cm" → points; anything else (percentages) is ignored.
double points(const QString &value) {
    static const QRegularExpression length(R"(^([0-9.]+)(pt|in|cm|mm|px)$)");
    const auto match = length.match(value.trimmed());
    if (!match.hasMatch())
        return 0;
    const double n = match.captured(1).toDouble();
    const QString unit = match.captured(2);
    return unit == "pt" ? n : unit == "in" ? n * 72 : unit == "cm" ? n * 72 / 2.54 : unit == "mm" ? n * 72 / 25.4 : n * 0.75;
}

struct Style {
    QString parent;
    QTextCharFormat text;
    bool hasAlignment = false;
    Qt::Alignment alignment;
    int outline = 0;
    bool code = false;
    bool quote = false;
};

struct Reader {
    QHash<QString, Style> styles;
    QHash<QString, QHash<int, bool>> listStyles; // name → level → ordered
    QSet<QString> warnings;
    int listCounter = 0;

    void readStyles(const QByteArray &xml) {
        QXmlStreamReader x(xml);
        QString current, list;
        while (!x.atEnd()) {
            x.readNext();
            if (x.isEndElement() && x.name() == u"list-style")
                list.clear();
            if (!x.isStartElement())
                continue;
            const auto name = x.name();
            if (name == u"style") {
                current = attribute(x, "name");
                Style style;
                style.parent = attribute(x, "parent-style-name");
                style.outline = attribute(x, "default-outline-level").toInt();
                const QString display = (attribute(x, "display-name") + ' ' + current).toLower();
                style.code = display.contains("preformatted") || display.contains("source");
                style.quote = display.contains("quotation");
                styles.insert(current, style);
            } else if (name == u"list-style") {
                list = attribute(x, "name");
            } else if ((name == u"list-level-style-number" || name == u"list-level-style-bullet") && !list.isEmpty()) {
                listStyles[list][attribute(x, "level").toInt()] = name == u"list-level-style-number";
            } else if (name == u"text-properties" && !current.isEmpty()) {
                QTextCharFormat &f = styles[current].text;
                const QString weight = attribute(x, "font-weight");
                if (weight == "bold" || weight.toInt() >= 600)
                    f.setFontWeight(QFont::Bold);
                else if (weight == "normal")
                    f.setFontWeight(QFont::Normal);
                const QString style = attribute(x, "font-style");
                if (!style.isEmpty())
                    f.setFontItalic(style == "italic" || style == "oblique");
                const QString underline = attribute(x, "text-underline-style");
                if (!underline.isEmpty())
                    f.setFontUnderline(underline != "none");
                const QString strike = attribute(x, "text-line-through-style");
                if (!strike.isEmpty())
                    f.setFontStrikeOut(strike != "none");
                if (const double size = points(attribute(x, "font-size")); size > 0)
                    f.setFontPointSize(size);
                QString family = attribute(x, "font-family");
                if (family.isEmpty())
                    family = attribute(x, "font-name");
                family.remove('\'');
                if (!family.isEmpty())
                    f.setFontFamilies(QStringList{family});
                const QString color = attribute(x, "color");
                if (QColor(color).isValid() && color.compare("#000000") != 0)
                    f.setForeground(QColor(color));
                const QString background = attribute(x, "background-color");
                if (QColor(background).isValid() && background.compare("#ffffff", Qt::CaseInsensitive) != 0)
                    f.setBackground(QColor(background));
                const QString position = attribute(x, "text-position");
                if (position.startsWith("super") || (position.startsWith('3') && position.contains('%')))
                    f.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
                else if (position.startsWith("sub") || position.startsWith('-'))
                    f.setVerticalAlignment(QTextCharFormat::AlignSubScript);
            } else if (name == u"paragraph-properties" && !current.isEmpty()) {
                const QString align = attribute(x, "text-align");
                if (!align.isEmpty()) {
                    styles[current].hasAlignment = true;
                    styles[current].alignment = align == "center"                    ? Qt::AlignHCenter
                                              : align == "end" || align == "right"   ? Qt::AlignRight
                                              : align == "justify"                   ? Qt::AlignJustify
                                                                                     : Qt::AlignLeft;
                }
            }
        }
    }

    // The style's own formatting over its parents', nearest last.
    Style resolve(const QString &name) const {
        QList<Style> chain;
        QString at = name;
        for (int depth = 0; depth < 12 && styles.contains(at); ++depth) {
            chain.prepend(styles.value(at));
            at = styles.value(at).parent;
        }
        Style result;
        for (const auto &style : chain) {
            result.text.merge(style.text);
            if (style.hasAlignment) {
                result.hasAlignment = true;
                result.alignment = style.alignment;
            }
            result.outline = style.outline ? style.outline : result.outline;
            result.code = result.code || style.code;
            result.quote = result.quote || style.quote;
        }
        return result;
    }

    static void addText(RichParagraph &p, QString text, const QTextCharFormat &format) {
        if (text.isEmpty())
            return;
        if (!p.runs.isEmpty() && p.runs.last().format == format)
            p.runs.last().text += text;
        else
            p.runs.append({text, format});
    }

    // Character data collapses runs of whitespace to one space, as ODF says;
    // text:s, text:tab, and text:line-break carry the real ones.
    void inline_(QXmlStreamReader &x, RichParagraph &p, const QTextCharFormat &format, const QString &until) {
        static const QRegularExpression spaces("[ \\t\\r\\n]+");
        while (!x.atEnd()) {
            x.readNext();
            if (x.isEndElement() && x.name() == until)
                return;
            if (x.isCharacters()) {
                addText(p, x.text().toString().replace(spaces, " "), format);
                continue;
            }
            if (!x.isStartElement())
                continue;
            const QString name = x.name().toString();
            if (name == "span") {
                QTextCharFormat inner = format;
                inner.merge(resolve(attribute(x, "style-name")).text);
                inline_(x, p, inner, "span");
            } else if (name == "a") {
                QTextCharFormat link = format;
                link.setAnchor(true);
                link.setAnchorHref(attribute(x, "href"));
                link.setFontUnderline(true);
                inline_(x, p, link, "a");
            } else if (name == "s") {
                addText(p, QString(qMax(1, attribute(x, "c").toInt()), ' '), format);
                x.skipCurrentElement();
            } else if (name == "tab") {
                addText(p, "\t", format);
                x.skipCurrentElement();
            } else if (name == "line-break") {
                addText(p, QString(QChar::LineSeparator), format);
                x.skipCurrentElement();
            } else if (name == "frame" || name == "image" || name == "object") {
                warnings.insert(tr("Images and embedded objects were left out."));
                x.skipCurrentElement();
            } else if (name == "note" || name == "annotation" || name == "bookmark-start" || name == "bookmark" ||
                       name == "bookmark-end" || name == "soft-page-break") {
                x.skipCurrentElement();
            } else {
                inline_(x, p, format, name); // fields and the like: keep their text
            }
        }
    }

    RichParagraph paragraph(QXmlStreamReader &x, bool heading) {
        RichParagraph p;
        const Style style = resolve(attribute(x, "style-name"));
        if (heading)
            p.heading = qBound(1, attribute(x, "outline-level").isEmpty() ? 1 : attribute(x, "outline-level").toInt(), 6);
        else if (style.outline)
            p.heading = qBound(1, style.outline, 6);
        p.hasAlignment = style.hasAlignment;
        p.alignment = style.alignment;
        p.code = style.code;
        p.quote = style.quote;
        // A heading's size and weight come from the heading itself here, so
        // only the remaining run formatting carries over.
        QTextCharFormat base = style.text;
        if (p.heading) {
            base.clearProperty(QTextFormat::FontPointSize);
            base.clearProperty(QTextFormat::FontWeight);
        }
        inline_(x, p, base, heading ? "h" : "p");
        return p;
    }

    void list(QXmlStreamReader &x, QList<RichBlock> &out, QString styleName, int level, QString key) {
        if (!attribute(x, "style-name").isEmpty())
            styleName = attribute(x, "style-name");
        if (key.isEmpty())
            key = "odt-list-" + QString::number(++listCounter);
        while (!x.atEnd()) {
            x.readNext();
            if (x.isEndElement() && x.name() == u"list")
                return;
            if (!x.isStartElement())
                continue;
            if (x.name() == u"list") {
                list(x, out, styleName, level + 1, key);
            } else if (x.name() == u"p" || x.name() == u"h") {
                RichParagraph p = paragraph(x, x.name() == u"h");
                p.listKey = key;
                p.listLevel = level;
                p.ordered = listStyles.value(styleName).value(level, false);
                out.append({p, nullptr});
            }
        }
    }

    std::shared_ptr<RichTable> table(QXmlStreamReader &x) {
        auto t = std::make_shared<RichTable>();
        while (!x.atEnd()) {
            x.readNext();
            if (x.isEndElement() && x.name() == u"table")
                break;
            if (!x.isStartElement())
                continue;
            const auto name = x.name();
            if (name == u"table-row") {
                t->rows.append(QList<QList<RichBlock>>());
            } else if (name == u"table-cell" || name == u"covered-table-cell") {
                if (t->rows.isEmpty())
                    t->rows.append(QList<QList<RichBlock>>());
                t->rows.last().append(QList<RichBlock>());
            } else if ((name == u"p" || name == u"h") && !t->rows.isEmpty() && !t->rows.last().isEmpty()) {
                t->rows.last().last().append({paragraph(x, name == u"h"), nullptr});
            } else if (name == u"list" && !t->rows.isEmpty() && !t->rows.last().isEmpty()) {
                list(x, t->rows.last().last(), {}, 1, {});
            } else if (name == u"table-column") {
                x.skipCurrentElement();
            }
        }
        return t;
    }

    QList<RichBlock> body(const QByteArray &xml, QString *error) {
        QList<RichBlock> blocks;
        QXmlStreamReader x(xml);
        bool inText = false;
        while (!x.atEnd()) {
            x.readNext();
            if (x.isEndElement() && x.name() == u"text" && inText)
                break;
            if (!x.isStartElement())
                continue;
            const auto name = x.name();
            if (!inText) {
                inText = name == u"text" && x.namespaceUri().endsWith(u"office:1.0");
                continue;
            }
            if (name == u"p" || name == u"h")
                blocks.append({paragraph(x, name == u"h"), nullptr});
            else if (name == u"list")
                list(x, blocks, {}, 1, {});
            else if (name == u"table")
                blocks.append({{}, table(x)});
            else if (name == u"frame")
                warnings.insert(tr("Images and embedded objects were left out.")), x.skipCurrentElement();
            else if (name == u"sequence-decls" || name == u"variable-decls" || name == u"tracked-changes")
                x.skipCurrentElement();
        }
        if (x.hasError())
            *error = tr("The document's text is damaged: %1").arg(x.errorString());
        return blocks;
    }
};
} // namespace

bool Odt::read(const QByteArray &bytes, QTextDocument *document, QStringList *warnings, QString *error) {
    QHash<QString, QByteArray> files;
    if (!Zip::read(bytes, &files, error))
        return false;
    if (!files.contains("content.xml")) {
        *error = tr("This isn't an OpenDocument file: it has no content.xml.");
        return false;
    }
    Reader reader;
    reader.readStyles(files.value("styles.xml"));
    reader.readStyles(files.value("content.xml"));
    QString bodyError;
    const auto blocks = reader.body(files.value("content.xml"), &bodyError);
    if (!bodyError.isEmpty()) {
        *error = bodyError;
        return false;
    }
    buildRichDocument(blocks, document);
    if (warnings)
        for (const auto &warning : reader.warnings)
            warnings->append(warning);
    return true;
}

namespace {
QString esc(const QString &text) { return text.toHtmlEscaped(); }

struct OdtWriter {
    QString body;
    QStringList textStyles, paragraphStyles; // property strings; index+1 = T<n>, P<n>
    int tables = 0;
    struct OpenList { const QTextList *list; int level; };
    QList<OpenList> lists;

    QString textStyle(const QTextCharFormat &f) {
        QStringList props;
        if (f.fontWeight() >= QFont::DemiBold)
            props << "fo:font-weight=\"bold\" style:font-weight-asian=\"bold\" style:font-weight-complex=\"bold\"";
        if (f.fontItalic())
            props << "fo:font-style=\"italic\" style:font-style-asian=\"italic\" style:font-style-complex=\"italic\"";
        if (f.fontUnderline() && !f.isAnchor())
            props << "style:text-underline-style=\"solid\" style:text-underline-width=\"auto\" "
                     "style:text-underline-color=\"font-color\"";
        if (f.fontStrikeOut())
            props << "style:text-line-through-style=\"solid\" style:text-line-through-type=\"single\"";
        if (f.hasProperty(QTextFormat::FontPointSize) && f.fontPointSize() > 0)
            props << "fo:font-size=\"" + QString::number(f.fontPointSize()) + "pt\"";
        const QString family = f.fontFamilies().toStringList().value(0);
        if (f.fontFixedPitch() || family.contains("mono", Qt::CaseInsensitive))
            props << "style:font-name=\"Liberation Mono\" fo:font-family=\"'Liberation Mono'\" "
                     "style:font-family-generic=\"modern\" style:font-pitch=\"fixed\"";
        else if (f.hasProperty(QTextFormat::FontFamilies) && !family.isEmpty())
            props << "fo:font-family=\"'" + esc(family) + "'\"";
        if (f.hasProperty(QTextFormat::ForegroundBrush) && f.foreground().style() != Qt::NoBrush && !f.isAnchor())
            props << "fo:color=\"" + f.foreground().color().name() + "\"";
        if (f.hasProperty(QTextFormat::BackgroundBrush) && f.background().style() != Qt::NoBrush)
            props << "fo:background-color=\"" + f.background().color().name() + "\"";
        if (f.verticalAlignment() == QTextCharFormat::AlignSuperScript)
            props << "style:text-position=\"super 58%\"";
        else if (f.verticalAlignment() == QTextCharFormat::AlignSubScript)
            props << "style:text-position=\"sub 58%\"";
        if (props.isEmpty())
            return {};
        const QString key = props.join(' ');
        qsizetype index = textStyles.indexOf(key);
        if (index < 0) {
            textStyles << key;
            index = textStyles.size() - 1;
        }
        return "T" + QString::number(index + 1);
    }

    QString paragraphStyle(const QTextBlockFormat &format, const QString &parent) {
        QStringList props;
        if (format.hasProperty(QTextFormat::BlockAlignment)) {
            const Qt::Alignment a = format.alignment() & Qt::AlignHorizontal_Mask;
            const QString value = a & Qt::AlignHCenter ? "center" : a & Qt::AlignRight ? "end"
                                : a & Qt::AlignJustify ? "justify" : "start";
            props << "fo:text-align=\"" + value + "\"";
        }
        if (format.indent() > 0 && !format.hasProperty(QTextFormat::ObjectIndex))
            props << "fo:margin-left=\"" + QString::number(format.indent() * 0.5) + "in\"";
        if (props.isEmpty())
            return parent;
        const QString key = parent + '|' + props.join(' ');
        qsizetype index = paragraphStyles.indexOf(key);
        if (index < 0) {
            paragraphStyles << key;
            index = paragraphStyles.size() - 1;
        }
        return "P" + QString::number(index + 1);
    }

    QString spans(const QTextBlock &block, bool heading) {
        QString out;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid())
                continue;
            QTextCharFormat format = fragment.charFormat();
            if (heading) {
                format.clearProperty(QTextFormat::FontWeight);
                format.clearProperty(QTextFormat::FontSizeAdjustment);
            }
            // Spaces after the first, tabs, and line breaks need elements in ODF.
            QString text;
            int spaces = 0;
            auto flushSpaces = [&] {
                if (spaces > 0)
                    text += spaces == 1 ? QString("<text:s/>") : QString("<text:s text:c=\"%1\"/>").arg(spaces);
                spaces = 0;
            };
            QChar previous = ' ';
            for (const QChar c : fragment.text()) {
                if (c == ' ' && (previous == ' ' || text.isEmpty())) {
                    ++spaces;
                } else {
                    flushSpaces();
                    if (c == '\t')
                        text += "<text:tab/>";
                    else if (c == QChar::LineSeparator || c == '\n')
                        text += "<text:line-break/>";
                    else if (c != QChar::ObjectReplacementCharacter)
                        text += esc(QString(c));
                }
                previous = c;
            }
            flushSpaces();
            const QString style = textStyle(format);
            if (!style.isEmpty())
                text = "<text:span text:style-name=\"" + style + "\">" + text + "</text:span>";
            if (format.isAnchor() && !format.anchorHref().isEmpty())
                text = "<text:a xlink:type=\"simple\" xlink:href=\"" + esc(format.anchorHref()) + "\">" + text +
                       "</text:a>";
            out += text;
        }
        return out;
    }

    QString paragraph(const QTextBlock &block) {
        const QTextBlockFormat format = block.blockFormat();
        const int heading = format.headingLevel();
        const bool code = format.nonBreakableLines() || format.hasProperty(QTextFormat::BlockCodeFence) ||
                          format.hasProperty(QTextFormat::BlockCodeLanguage);
        const bool quote = format.property(QTextFormat::BlockQuoteLevel).toInt() > 0;
        if (format.hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth))
            return "<text:p text:style-name=\"Horizontal_20_Line\"/>\n";
        if (heading >= 1 && heading <= 6) {
            const QString style = paragraphStyle(format, "Heading_20_" + QString::number(heading));
            return QString("<text:h text:style-name=\"%1\" text:outline-level=\"%2\">").arg(style).arg(heading) +
                   spans(block, true) + "</text:h>\n";
        }
        const QString parent = code ? "Preformatted_20_Text" : quote ? "Quotations" : "Standard";
        return "<text:p text:style-name=\"" + paragraphStyle(format, parent) + "\">" + spans(block, false) +
               "</text:p>\n";
    }

    void closeLists(int toSize = 0) {
        while (lists.size() > toSize) {
            lists.removeLast();
            body += "</text:list>\n";
            if (!lists.isEmpty())
                body += "</text:list-item>\n";
        }
    }

    void block(const QTextBlock &block) {
        const QTextList *list = block.textList();
        if (!list) {
            closeLists();
            body += paragraph(block);
            return;
        }
        const int level = qMax(1, list->format().indent());
        while (!lists.isEmpty() && (lists.last().level > level ||
                                    (lists.last().level == level && lists.last().list != list)))
            closeLists(int(lists.size()) - 1);
        const bool ordered = list->format().style() <= QTextListFormat::ListDecimal;
        while (lists.isEmpty() || lists.last().level < level) {
            if (lists.isEmpty())
                body += QString("<text:list text:style-name=\"%1\">\n").arg(ordered ? "LNumbers" : "LBullets");
            else
                body += "<text:list-item>\n<text:list>\n";
            const int opened = lists.isEmpty() ? 1 : lists.last().level + 1;
            lists.append({opened == level ? list : nullptr, opened});
        }
        body += "<text:list-item>" + paragraph(block) + "</text:list-item>\n";
    }

    void table(QTextTable *table) {
        closeLists();
        ++tables;
        body += QString("<table:table table:name=\"Table%1\" table:style-name=\"TableFull\">\n"
                        "<table:table-column table:number-columns-repeated=\"%2\"/>\n")
                    .arg(tables)
                    .arg(table->columns());
        for (int r = 0; r < table->rows(); ++r) {
            body += "<table:table-row>\n";
            for (int c = 0; c < table->columns(); ++c) {
                const QTextTableCell cell = table->cellAt(r, c);
                if (cell.row() != r || cell.column() != c) {
                    body += "<table:covered-table-cell/>\n";
                    continue;
                }
                QString span;
                if (cell.columnSpan() > 1)
                    span += QString(" table:number-columns-spanned=\"%1\"").arg(cell.columnSpan());
                if (cell.rowSpan() > 1)
                    span += QString(" table:number-rows-spanned=\"%1\"").arg(cell.rowSpan());
                body += "<table:table-cell table:style-name=\"CellBorder\" office:value-type=\"string\"" + span + ">";
                for (const auto &b : cellBlocks(cell))
                    body += paragraph(b);
                body += "</table:table-cell>\n";
            }
            body += "</table:table-row>\n";
        }
        body += "</table:table>\n";
    }

    void frame(QTextFrame *frame) {
        for (auto it = frame->begin(); !it.atEnd(); ++it) {
            if (QTextFrame *child = it.currentFrame()) {
                if (auto *t = qobject_cast<QTextTable *>(child))
                    table(t);
                else
                    this->frame(child);
            } else if (it.currentBlock().isValid()) {
                block(it.currentBlock());
            }
        }
    }
};

const char *const Namespaces =
    " xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
    " xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\""
    " xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\""
    " xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\""
    " xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\""
    " xmlns:xlink=\"http://www.w3.org/1999/xlink\""
    " xmlns:svg=\"urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0\""
    " office:version=\"1.3\"";

QString listStyles() {
    QString out = "<text:list-style style:name=\"LBullets\">\n";
    const QStringList bullets{QString(QChar(0x2022)), QString(QChar(0x25E6)), QString(QChar(0x25AA))};
    for (int level = 1; level <= 10; ++level)
        out += QString("<text:list-level-style-bullet text:level=\"%1\" text:bullet-char=\"%2\">"
                       "<style:list-level-properties text:list-level-position-and-space-mode=\"label-alignment\">"
                       "<style:list-level-label-alignment text:label-followed-by=\"listtab\" "
                       "fo:text-indent=\"-0.25in\" fo:margin-left=\"%3in\"/></style:list-level-properties>"
                       "</text:list-level-style-bullet>\n")
                   .arg(level)
                   .arg(bullets[(level - 1) % 3])
                   .arg(0.25 + 0.25 * level);
    out += "</text:list-style>\n<text:list-style style:name=\"LNumbers\">\n";
    for (int level = 1; level <= 10; ++level)
        out += QString("<text:list-level-style-number text:level=\"%1\" style:num-format=\"1\" style:num-suffix=\".\">"
                       "<style:list-level-properties text:list-level-position-and-space-mode=\"label-alignment\">"
                       "<style:list-level-label-alignment text:label-followed-by=\"listtab\" "
                       "fo:text-indent=\"-0.25in\" fo:margin-left=\"%2in\"/></style:list-level-properties>"
                       "</text:list-level-style-number>\n")
                   .arg(level)
                   .arg(0.25 + 0.25 * level);
    return out + "</text:list-style>\n";
}

QByteArray stylesXml() {
    QString out = QString("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<office:document-styles") + Namespaces +
                  ">\n<office:font-face-decls/>\n<office:styles>\n"
                  "<style:default-style style:family=\"paragraph\"><style:paragraph-properties "
                  "fo:margin-top=\"0in\" fo:margin-bottom=\"0.08in\"/><style:text-properties fo:font-size=\"11pt\"/>"
                  "</style:default-style>\n"
                  "<style:style style:name=\"Standard\" style:family=\"paragraph\" style:class=\"text\"/>\n"
                  "<style:style style:name=\"Heading\" style:family=\"paragraph\" style:parent-style-name=\"Standard\" "
                  "style:next-style-name=\"Standard\" style:class=\"text\"><style:paragraph-properties "
                  "fo:margin-top=\"0.17in\" fo:margin-bottom=\"0.08in\" fo:keep-with-next=\"always\"/>"
                  "<style:text-properties fo:font-weight=\"bold\"/></style:style>\n";
    const double sizes[] = {20, 16, 14, 12, 11, 11};
    for (int level = 1; level <= 6; ++level)
        out += QString("<style:style style:name=\"Heading_20_%1\" style:display-name=\"Heading %1\" "
                       "style:family=\"paragraph\" style:parent-style-name=\"Heading\" "
                       "style:default-outline-level=\"%1\" style:class=\"text\">"
                       "<style:text-properties fo:font-size=\"%2pt\" fo:font-weight=\"bold\"/></style:style>\n")
                   .arg(level)
                   .arg(sizes[level - 1]);
    out += "<style:style style:name=\"Preformatted_20_Text\" style:display-name=\"Preformatted Text\" "
           "style:family=\"paragraph\" style:parent-style-name=\"Standard\" style:class=\"html\">"
           "<style:paragraph-properties fo:margin-top=\"0in\" fo:margin-bottom=\"0in\"/>"
           "<style:text-properties style:font-name=\"Liberation Mono\" fo:font-family=\"'Liberation Mono'\" "
           "style:font-pitch=\"fixed\" fo:font-size=\"10pt\"/></style:style>\n"
           "<style:style style:name=\"Quotations\" style:family=\"paragraph\" style:parent-style-name=\"Standard\" "
           "style:class=\"html\"><style:paragraph-properties fo:margin-left=\"0.4in\" fo:margin-right=\"0.4in\"/>"
           "<style:text-properties fo:font-style=\"italic\"/></style:style>\n"
           "<style:style style:name=\"Horizontal_20_Line\" style:display-name=\"Horizontal Line\" "
           "style:family=\"paragraph\" style:parent-style-name=\"Standard\" style:class=\"html\">"
           "<style:paragraph-properties fo:border-bottom=\"0.5pt solid #808080\" fo:padding=\"0in\" "
           "fo:margin-bottom=\"0.1in\"/></style:style>\n"
           "</office:styles>\n<office:automatic-styles><style:page-layout style:name=\"Page\">"
           "<style:page-layout-properties fo:page-width=\"8.2681in\" fo:page-height=\"11.6929in\" "
           "fo:margin-top=\"0.79in\" fo:margin-bottom=\"0.79in\" fo:margin-left=\"0.79in\" fo:margin-right=\"0.79in\"/>"
           "</style:page-layout></office:automatic-styles>\n<office:master-styles><style:master-page "
           "style:name=\"Standard\" style:page-layout-name=\"Page\"/></office:master-styles>\n"
           "</office:document-styles>\n";
    return out.toUtf8();
}
} // namespace

bool Odt::write(const QTextDocument *document, QByteArray *bytes, QString *) {
    OdtWriter writer;
    writer.frame(document->rootFrame());
    writer.closeLists();

    QString automatic = listStyles();
    for (int i = 0; i < writer.textStyles.size(); ++i)
        automatic += QString("<style:style style:name=\"T%1\" style:family=\"text\"><style:text-properties %2/>"
                             "</style:style>\n")
                         .arg(i + 1)
                         .arg(writer.textStyles[i]);
    for (int i = 0; i < writer.paragraphStyles.size(); ++i) {
        const QString parent = writer.paragraphStyles[i].section('|', 0, 0);
        const QString props = writer.paragraphStyles[i].section('|', 1);
        automatic += QString("<style:style style:name=\"P%1\" style:family=\"paragraph\" "
                             "style:parent-style-name=\"%2\"><style:paragraph-properties %3/></style:style>\n")
                         .arg(i + 1)
                         .arg(parent, props);
    }
    automatic += "<style:style style:name=\"TableFull\" style:family=\"table\"><style:table-properties "
                 "style:width=\"6.69in\" table:align=\"margins\"/></style:style>\n"
                 "<style:style style:name=\"CellBorder\" style:family=\"table-cell\"><style:table-cell-properties "
                 "fo:padding=\"0.04in\" fo:border=\"0.5pt solid #808080\"/></style:style>\n";

    const QByteArray content = (QString("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<office:document-content") +
                                Namespaces + ">\n<office:automatic-styles>\n" + automatic +
                                "</office:automatic-styles>\n<office:body>\n<office:text>\n" + writer.body +
                                "</office:text>\n</office:body>\n</office:document-content>\n")
                                   .toUtf8();
    const QByteArray manifest =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" "
        "manifest:version=\"1.3\">\n"
        " <manifest:file-entry manifest:full-path=\"/\" manifest:version=\"1.3\" "
        "manifest:media-type=\"application/vnd.oasis.opendocument.text\"/>\n"
        " <manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/>\n"
        " <manifest:file-entry manifest:full-path=\"styles.xml\" manifest:media-type=\"text/xml\"/>\n"
        "</manifest:manifest>\n";
    // ODF requires "mimetype" first and uncompressed, so tools can sniff it.
    *bytes = Zip::write({{"mimetype", "application/vnd.oasis.opendocument.text", true},
                         {"content.xml", content},
                         {"styles.xml", stylesXml()},
                         {"META-INF/manifest.xml", manifest}});
    return true;
}
