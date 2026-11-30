#include "docx.h"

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
#include <QXmlStreamWriter>

namespace {
const QString W = QStringLiteral("http://schemas.openxmlformats.org/wordprocessingml/2006/main");
const QString R = QStringLiteral("http://schemas.openxmlformats.org/officeDocument/2006/relationships");

QString tr(const char *text) { return QCoreApplication::translate("Docx", text); }

// Attributes by local name, so both transitional and strict OOXML (which use
// different namespace URIs for the same w: elements) read the same way.
QString attribute(const QXmlStreamReader &x, const QString &name) {
    for (const auto &a : x.attributes())
        if (a.name() == name)
            return a.value().toString();
    return {};
}

// <w:b/>, <w:b w:val="true"/> and <w:b w:val="1"/> are on; "0", "false", "off" are off.
bool isOn(const QXmlStreamReader &x) {
    const QString value = attribute(x, "val").toLower();
    return value.isEmpty() || (value != "0" && value != "false" && value != "off" && value != "none");
}

QColor highlightColor(const QString &name) {
    static const QHash<QString, QString> colors{
        {"yellow", "#ffff00"},     {"green", "#00ff00"},     {"cyan", "#00ffff"},      {"magenta", "#ff00ff"},
        {"blue", "#0000ff"},       {"red", "#ff0000"},       {"darkBlue", "#000080"},  {"darkCyan", "#008080"},
        {"darkGreen", "#008000"},  {"darkMagenta", "#800080"}, {"darkRed", "#800000"}, {"darkYellow", "#808000"},
        {"darkGray", "#808080"},   {"lightGray", "#c0c0c0"}, {"black", "#000000"},     {"white", "#ffffff"},
    };
    return colors.contains(name) ? QColor(colors.value(name)) : QColor();
}

struct Style {
    QString basedOn;
    int heading = 0;
    bool code = false;
    bool quote = false;
};

struct Reader {
    QHash<QString, Style> styles;
    QHash<QString, QString> numToAbstract;
    QHash<QString, QHash<int, bool>> abstractOrdered; // abstractNumId → level → ordered
    QHash<QString, QString> relationships;
    QSet<QString> warnings;

    int headingOf(const QString &styleId) const {
        QString id = styleId;
        for (int depth = 0; depth < 10 && !id.isEmpty(); ++depth) {
            const Style style = styles.value(id);
            if (style.heading)
                return style.heading;
            id = style.basedOn;
        }
        static const QRegularExpression byId("^heading\\s*([1-6])$", QRegularExpression::CaseInsensitiveOption);
        const auto match = byId.match(styleId);
        return match.hasMatch() ? match.captured(1).toInt() : styleId.compare("Title", Qt::CaseInsensitive) == 0;
    }

    void readStyles(const QByteArray &xml) {
        QXmlStreamReader x(xml);
        QString id;
        while (!x.atEnd()) {
            x.readNext();
            if (!x.isStartElement())
                continue;
            if (x.name() == u"style") {
                id = attribute(x, "styleId");
                styles.insert(id, {});
            } else if (x.name() == u"name" && !id.isEmpty()) {
                const QString name = attribute(x, "val").toLower();
                static const QRegularExpression heading("^heading\\s*([1-6])$");
                const auto match = heading.match(name);
                if (match.hasMatch())
                    styles[id].heading = match.captured(1).toInt();
                else if (name == "title")
                    styles[id].heading = 1;
                else if (name == "subtitle")
                    styles[id].heading = 2;
                styles[id].code = name.contains("code") || name.contains("preformatted");
                styles[id].quote = name == "quote" || name == "intense quote" || name == "block text";
            } else if (x.name() == u"basedOn" && !id.isEmpty()) {
                styles[id].basedOn = attribute(x, "val");
            }
        }
    }

    void readNumbering(const QByteArray &xml) {
        QXmlStreamReader x(xml);
        QString abstractId, numId;
        int level = 0;
        while (!x.atEnd()) {
            x.readNext();
            if (!x.isStartElement())
                continue;
            if (x.name() == u"abstractNum") {
                abstractId = attribute(x, "abstractNumId");
                numId.clear();
            } else if (x.name() == u"lvl" && !abstractId.isEmpty()) {
                level = attribute(x, "ilvl").toInt();
            } else if (x.name() == u"numFmt" && !abstractId.isEmpty() && numId.isEmpty()) {
                const QString format = attribute(x, "val");
                abstractOrdered[abstractId][level] = format != "bullet" && format != "none";
            } else if (x.name() == u"num") {
                numId = attribute(x, "numId");
                abstractId.clear();
            } else if (x.name() == u"abstractNumId" && !numId.isEmpty()) {
                numToAbstract.insert(numId, attribute(x, "val"));
            }
        }
    }

    void readRelationships(const QByteArray &xml) {
        QXmlStreamReader x(xml);
        while (!x.atEnd()) {
            x.readNext();
            if (x.isStartElement() && x.name() == u"Relationship")
                relationships.insert(attribute(x, "Id"), attribute(x, "Target"));
        }
    }

    void skipObject(QXmlStreamReader &x) {
        warnings.insert(tr("Images and embedded objects were left out."));
        x.skipCurrentElement();
    }

    QTextCharFormat runProperties(QXmlStreamReader &x) {
        QTextCharFormat format;
        while (x.readNextStartElement()) {
            const auto name = x.name();
            if (name == u"b")
                format.setFontWeight(isOn(x) ? QFont::Bold : QFont::Normal);
            else if (name == u"i")
                format.setFontItalic(isOn(x));
            else if (name == u"u")
                format.setFontUnderline(isOn(x));
            else if (name == u"strike" || name == u"dstrike")
                format.setFontStrikeOut(isOn(x));
            else if (name == u"sz") {
                const double halfPoints = attribute(x, "val").toDouble();
                if (halfPoints > 0)
                    format.setFontPointSize(halfPoints / 2);
            } else if (name == u"rFonts") {
                QString family = attribute(x, "ascii");
                if (family.isEmpty())
                    family = attribute(x, "hAnsi");
                if (!family.isEmpty())
                    format.setFontFamilies(QStringList{family});
            } else if (name == u"color") {
                // Black or "auto" is the page's default ink, which in the
                // editor should follow the theme rather than turn black.
                const QString value = attribute(x, "val");
                if (value.size() == 6 && value.compare("000000") != 0)
                    format.setForeground(QColor('#' + value));
            } else if (name == u"highlight") {
                const QColor color = highlightColor(attribute(x, "val"));
                if (color.isValid())
                    format.setBackground(color);
            } else if (name == u"shd") {
                const QString fill = attribute(x, "fill");
                if (fill.size() == 6 && fill.compare("auto", Qt::CaseInsensitive) != 0 &&
                    fill.compare("FFFFFF", Qt::CaseInsensitive) != 0)
                    format.setBackground(QColor('#' + fill));
            } else if (name == u"vertAlign") {
                const QString value = attribute(x, "val");
                if (value == "superscript")
                    format.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
                else if (value == "subscript")
                    format.setVerticalAlignment(QTextCharFormat::AlignSubScript);
            }
            x.skipCurrentElement();
        }
        return format;
    }

    void run(QXmlStreamReader &x, RichParagraph &paragraph, const QTextCharFormat &link) {
        RichRun run;
        run.format = link;
        while (!x.atEnd()) {
            x.readNext();
            if (x.isEndElement() && x.name() == u"r")
                break;
            if (!x.isStartElement())
                continue;
            const auto name = x.name();
            if (name == u"rPr") {
                QTextCharFormat format = runProperties(x);
                format.merge(link);
                run.format = format;
            } else if (name == u"t") {
                run.text += x.readElementText();
            } else if (name == u"tab" || name == u"ptab") {
                run.text += '\t';
                x.skipCurrentElement();
            } else if (name == u"br" || name == u"cr") {
                run.text += QChar::LineSeparator;
                x.skipCurrentElement();
            } else if (name == u"noBreakHyphen") {
                run.text += '-';
                x.skipCurrentElement();
            } else if (name == u"drawing" || name == u"pict" || name == u"object" || name == u"AlternateContent") {
                skipObject(x);
            } else {
                x.skipCurrentElement();
            }
        }
        paragraph.runs.append(run);
    }

    void paragraphProperties(QXmlStreamReader &x, RichParagraph &paragraph) {
        QString numId;
        int level = 0;
        while (!x.atEnd()) {
            x.readNext();
            if (x.isEndElement() && x.name() == u"pPr")
                break;
            if (!x.isStartElement())
                continue;
            const auto name = x.name();
            if (name == u"pStyle") {
                const QString id = attribute(x, "val");
                paragraph.heading = headingOf(id);
                QString base = id;
                for (int depth = 0; depth < 10 && !base.isEmpty(); ++depth) {
                    paragraph.code = paragraph.code || styles.value(base).code;
                    paragraph.quote = paragraph.quote || styles.value(base).quote;
                    base = styles.value(base).basedOn;
                }
            } else if (name == u"jc") {
                const QString value = attribute(x, "val");
                paragraph.hasAlignment = true;
                paragraph.alignment = value == "center" ? Qt::AlignHCenter
                                    : value == "right" || value == "end" ? Qt::AlignRight
                                    : value == "both" || value == "distribute" ? Qt::AlignJustify
                                                                             : Qt::AlignLeft;
            } else if (name == u"ilvl") {
                level = attribute(x, "val").toInt();
            } else if (name == u"numId") {
                numId = attribute(x, "val");
            } else if (name == u"ind") {
                QString left = attribute(x, "left");
                if (left.isEmpty())
                    left = attribute(x, "start");
                paragraph.indent = qBound(0, left.toInt() / 720, 8);
            } else if (name == u"rPr") {
                x.skipCurrentElement();
            }
        }
        if (!numId.isEmpty() && numId != "0") {
            paragraph.listKey = numId;
            paragraph.listLevel = level + 1;
            paragraph.ordered = abstractOrdered.value(numToAbstract.value(numId)).value(level, false);
        }
    }

    RichParagraph paragraph(QXmlStreamReader &x) {
        RichParagraph paragraph;
        QTextCharFormat link;
        int linkDepth = 0;
        while (!x.atEnd()) {
            x.readNext();
            if (x.isEndElement()) {
                if (x.name() == u"p")
                    break;
                if (x.name() == u"hyperlink" && --linkDepth == 0)
                    link = QTextCharFormat();
                continue;
            }
            if (!x.isStartElement())
                continue;
            const auto name = x.name();
            if (name == u"pPr") {
                paragraphProperties(x, paragraph);
            } else if (name == u"r") {
                run(x, paragraph, link);
            } else if (name == u"hyperlink") {
                ++linkDepth;
                QString href = relationships.value(attribute(x, "id"));
                if (href.isEmpty() && !attribute(x, "anchor").isEmpty())
                    href = '#' + attribute(x, "anchor");
                if (!href.isEmpty()) {
                    link.setAnchor(true);
                    link.setAnchorHref(href);
                    link.setFontUnderline(true);
                }
            } else if (name == u"del" || name == u"moveFrom" || name == u"instrText" || name == u"bookmarkStart" ||
                       name == u"proofErr") {
                x.skipCurrentElement();
            } else if (name == u"drawing" || name == u"pict" || name == u"object") {
                skipObject(x);
            }
            // Anything else (w:ins, w:smartTag, w:fldSimple, w:sdt...) wraps
            // runs, so reading on picks them up.
        }
        return paragraph;
    }

    std::shared_ptr<RichTable> table(QXmlStreamReader &x) {
        auto table = std::make_shared<RichTable>();
        while (!x.atEnd()) {
            x.readNext();
            if (x.isEndElement() && x.name() == u"tbl")
                break;
            if (!x.isStartElement())
                continue;
            const auto name = x.name();
            if (name == u"tr") {
                table->rows.append(QList<QList<RichBlock>>());
            } else if (name == u"tc") {
                if (table->rows.isEmpty())
                    table->rows.append(QList<QList<RichBlock>>());
                table->rows.last().append(QList<RichBlock>());
            } else if (name == u"p") {
                RichBlock block{paragraph(x), nullptr};
                if (!table->rows.isEmpty() && !table->rows.last().isEmpty())
                    table->rows.last().last().append(block);
            } else if (name == u"tbl") {
                // Tables inside cells are flattened into the cell's paragraphs.
                const auto inner = this->table(x);
                if (!table->rows.isEmpty() && !table->rows.last().isEmpty())
                    for (const auto &row : inner->rows)
                        for (const auto &cell : row)
                            table->rows.last().last().append(cell);
                warnings.insert(tr("Tables inside table cells were flattened."));
            } else if (name == u"tblPr" || name == u"tblGrid" || name == u"trPr" || name == u"tcPr") {
                x.skipCurrentElement();
            }
        }
        return table;
    }

    QList<RichBlock> body(const QByteArray &xml, QString *error) {
        QList<RichBlock> blocks;
        QXmlStreamReader x(xml);
        while (!x.atEnd()) {
            x.readNext();
            if (!x.isStartElement())
                continue;
            if (x.name() == u"p")
                blocks.append({paragraph(x), nullptr});
            else if (x.name() == u"tbl")
                blocks.append({{}, table(x)});
            else if (x.name() == u"sectPr")
                x.skipCurrentElement();
        }
        if (x.hasError()) {
            *error = tr("The document's text is damaged: %1").arg(x.errorString());
            return {};
        }
        return blocks;
    }
};

// ---------------------------------------------------------------- writing

struct Writer {
    QXmlStreamWriter x;
    QHash<const QTextList *, int> numbers;
    QList<bool> numberOrdered; // index = numId - 1
    QStringList links;         // index = relationship rLinkN - 1

    explicit Writer(QIODevice *device) : x(device) {}

    void element(const QString &name, const QList<QPair<QString, QString>> &attributes = {}) {
        x.writeEmptyElement(W, name);
        for (const auto &a : attributes)
            x.writeAttribute(W, a.first, a.second);
    }

    void text(const QString &text) {
        QString pending;
        auto flush = [&] {
            if (pending.isEmpty())
                return;
            x.writeStartElement(W, "t");
            x.writeAttribute("xml:space", "preserve");
            x.writeCharacters(pending);
            x.writeEndElement();
            pending.clear();
        };
        for (const QChar c : text) {
            if (c == '\t') {
                flush();
                element("tab");
            } else if (c == QChar::LineSeparator || c == '\n') {
                flush();
                element("br");
            } else if (c == QChar::ObjectReplacementCharacter || c == QChar::ParagraphSeparator) {
                continue;
            } else {
                pending += c;
            }
        }
        flush();
    }

    void run(const QString &content, const QTextCharFormat &format, bool link) {
        x.writeStartElement(W, "r");
        x.writeStartElement(W, "rPr");
        if (link)
            element("rStyle", {{"val", "Hyperlink"}});
        const bool fixed = format.fontFixedPitch() ||
                           format.fontFamilies().toStringList().value(0).contains("mono", Qt::CaseInsensitive);
        if (fixed)
            element("rFonts", {{"ascii", "Courier New"}, {"hAnsi", "Courier New"}, {"cs", "Courier New"}});
        else if (format.hasProperty(QTextFormat::FontFamilies) && !format.fontFamilies().toStringList().isEmpty()) {
            const QString family = format.fontFamilies().toStringList().first();
            element("rFonts", {{"ascii", family}, {"hAnsi", family}, {"cs", family}});
        }
        if (format.fontWeight() >= QFont::DemiBold)
            element("b");
        if (format.fontItalic())
            element("i");
        if (format.fontStrikeOut())
            element("strike");
        if (format.hasProperty(QTextFormat::ForegroundBrush) && format.foreground().style() != Qt::NoBrush && !link)
            element("color", {{"val", format.foreground().color().name().mid(1).toUpper()}});
        if (format.hasProperty(QTextFormat::FontPointSize) && format.fontPointSize() > 0)
            element("sz", {{"val", QString::number(qRound(format.fontPointSize() * 2))}});
        if (format.fontUnderline() && !link)
            element("u", {{"val", "single"}});
        if (format.hasProperty(QTextFormat::BackgroundBrush) && format.background().style() != Qt::NoBrush)
            element("shd", {{"val", "clear"}, {"color", "auto"},
                            {"fill", format.background().color().name().mid(1).toUpper()}});
        if (format.verticalAlignment() == QTextCharFormat::AlignSuperScript)
            element("vertAlign", {{"val", "superscript"}});
        else if (format.verticalAlignment() == QTextCharFormat::AlignSubScript)
            element("vertAlign", {{"val", "subscript"}});
        x.writeEndElement(); // rPr
        text(content);
        x.writeEndElement(); // r
    }

    int numberFor(const QTextList *list) {
        if (!numbers.contains(list)) {
            // Qt's list styles are negative: disc, circle, square, then the
            // numbered ones from decimal down.
            numberOrdered.append(list->format().style() <= QTextListFormat::ListDecimal);
            numbers.insert(list, int(numberOrdered.size()));
        }
        return numbers.value(list);
    }

    void block(const QTextBlock &block) {
        const QTextBlockFormat format = block.blockFormat();
        x.writeStartElement(W, "p");
        x.writeStartElement(W, "pPr");
        const int heading = format.headingLevel();
        const bool code = format.nonBreakableLines() || format.hasProperty(QTextFormat::BlockCodeFence) ||
                          format.hasProperty(QTextFormat::BlockCodeLanguage);
        if (heading >= 1 && heading <= 6)
            element("pStyle", {{"val", "Heading" + QString::number(heading)}});
        else if (code)
            element("pStyle", {{"val", "Code"}});
        else if (format.property(QTextFormat::BlockQuoteLevel).toInt() > 0)
            element("pStyle", {{"val", "Quote"}});
        if (const QTextList *list = block.textList()) {
            x.writeStartElement(W, "numPr");
            element("ilvl", {{"val", QString::number(qBound(0, list->format().indent() - 1, 8))}});
            element("numId", {{"val", QString::number(numberFor(list))}});
            x.writeEndElement();
        } else if (format.indent() > 0) {
            element("ind", {{"left", QString::number(format.indent() * 720)}});
        }
        if (format.hasProperty(QTextFormat::BlockAlignment)) {
            const Qt::Alignment a = format.alignment() & Qt::AlignHorizontal_Mask;
            const QString value = a & Qt::AlignHCenter ? "center"
                                : a & Qt::AlignRight   ? "right"
                                : a & Qt::AlignJustify ? "both"
                                                       : "left";
            element("jc", {{"val", value}});
        }
        x.writeEndElement(); // pPr

        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid())
                continue;
            const QTextCharFormat cf = fragment.charFormat();
            // A heading's own bold and size come from its style in Word.
            QTextCharFormat runFormat = cf;
            if (heading) {
                runFormat.clearProperty(QTextFormat::FontWeight);
                runFormat.clearProperty(QTextFormat::FontSizeAdjustment);
            }
            if (cf.isAnchor() && !cf.anchorHref().isEmpty()) {
                links.append(cf.anchorHref());
                x.writeStartElement(W, "hyperlink");
                x.writeAttribute(R, "id", "rLink" + QString::number(links.size()));
                run(fragment.text(), runFormat, true);
                x.writeEndElement();
            } else {
                run(fragment.text(), runFormat, false);
            }
        }
        x.writeEndElement(); // p
    }

    void table(QTextTable *table) {
        x.writeStartElement(W, "tbl");
        x.writeStartElement(W, "tblPr");
        element("tblStyle", {{"val", "TableGrid"}});
        element("tblW", {{"w", "5000"}, {"type", "pct"}});
        x.writeEndElement();
        x.writeStartElement(W, "tblGrid");
        for (int c = 0; c < table->columns(); ++c)
            element("gridCol", {{"w", QString::number(9000 / qMax(1, table->columns()))}});
        x.writeEndElement();
        for (int r = 0; r < table->rows(); ++r) {
            x.writeStartElement(W, "tr");
            for (int c = 0; c < table->columns(); ++c) {
                const QTextTableCell cell = table->cellAt(r, c);
                if (cell.column() != c)
                    continue; // covered by a cell spanning from the left
                x.writeStartElement(W, "tc");
                x.writeStartElement(W, "tcPr");
                if (cell.columnSpan() > 1)
                    element("gridSpan", {{"val", QString::number(cell.columnSpan())}});
                if (cell.rowSpan() > 1)
                    element("vMerge", {{"val", cell.row() == r ? "restart" : "continue"}});
                x.writeEndElement();
                bool wrote = false;
                if (cell.row() == r)
                    for (const auto &b : cellBlocks(cell)) {
                        block(b);
                        wrote = true;
                    }
                if (!wrote)
                    element("p");
                x.writeEndElement(); // tc
            }
            x.writeEndElement(); // tr
        }
        x.writeEndElement(); // tbl
        // Word needs a paragraph between a table and whatever follows.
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

QByteArray xmlFile(const std::function<void(QXmlStreamWriter &)> &body) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QXmlStreamWriter x(&buffer);
    x.writeStartDocument("1.0", true);
    body(x);
    x.writeEndDocument();
    return bytes;
}

QByteArray stylesXml() {
    return xmlFile([](QXmlStreamWriter &x) {
        auto empty = [&](const QString &name, const QList<QPair<QString, QString>> &attributes = {}) {
            x.writeEmptyElement(W, name);
            for (const auto &a : attributes)
                x.writeAttribute(W, a.first, a.second);
        };
        auto style = [&](const QString &type, const QString &id, const QString &name, const std::function<void()> &props) {
            x.writeStartElement(W, "style");
            x.writeAttribute(W, "type", type);
            x.writeAttribute(W, "styleId", id);
            empty("name", {{"val", name}});
            if (id != "Normal" && type == "paragraph")
                empty("basedOn", {{"val", "Normal"}});
            if (type == "paragraph")
                empty("qFormat");
            props();
            x.writeEndElement();
        };
        x.writeNamespace(W, "w");
        x.writeStartElement(W, "styles");
        x.writeStartElement(W, "docDefaults");
        x.writeStartElement(W, "rPrDefault");
        x.writeStartElement(W, "rPr");
        empty("sz", {{"val", "22"}});
        x.writeEndElement();
        x.writeEndElement();
        x.writeStartElement(W, "pPrDefault");
        x.writeStartElement(W, "pPr");
        empty("spacing", {{"after", "120"}, {"line", "276"}, {"lineRule", "auto"}});
        x.writeEndElement();
        x.writeEndElement();
        x.writeEndElement(); // docDefaults

        style("paragraph", "Normal", "Normal", [] {});
        const int sizes[] = {40, 32, 28, 24, 22, 22};
        for (int level = 1; level <= 6; ++level)
            style("paragraph", "Heading" + QString::number(level), "heading " + QString::number(level), [&] {
                empty("next", {{"val", "Normal"}});
                x.writeStartElement(W, "pPr");
                empty("keepNext");
                empty("spacing", {{"before", "240"}, {"after", "80"}});
                empty("outlineLvl", {{"val", QString::number(level - 1)}});
                x.writeEndElement();
                x.writeStartElement(W, "rPr");
                empty("b");
                empty("sz", {{"val", QString::number(sizes[level - 1])}});
                x.writeEndElement();
            });
        style("paragraph", "Code", "Code", [&] {
            x.writeStartElement(W, "pPr");
            empty("spacing", {{"after", "0"}});
            x.writeEndElement();
            x.writeStartElement(W, "rPr");
            empty("rFonts", {{"ascii", "Courier New"}, {"hAnsi", "Courier New"}, {"cs", "Courier New"}});
            empty("sz", {{"val", "20"}});
            x.writeEndElement();
        });
        style("paragraph", "Quote", "Quote", [&] {
            x.writeStartElement(W, "pPr");
            empty("ind", {{"left", "720"}});
            x.writeEndElement();
            x.writeStartElement(W, "rPr");
            empty("i");
            x.writeEndElement();
        });
        style("character", "Hyperlink", "Hyperlink", [&] {
            x.writeStartElement(W, "rPr");
            empty("color", {{"val", "0563C1"}});
            empty("u", {{"val", "single"}});
            x.writeEndElement();
        });
        style("table", "TableGrid", "Table Grid", [&] {
            x.writeStartElement(W, "tblPr");
            x.writeStartElement(W, "tblBorders");
            for (const char *side : {"top", "left", "bottom", "right", "insideH", "insideV"})
                empty(side, {{"val", "single"}, {"sz", "4"}, {"space", "0"}, {"color", "auto"}});
            x.writeEndElement();
            x.writeEndElement();
        });
        x.writeEndElement(); // styles
    });
}

QByteArray numberingXml(const QList<bool> &ordered) {
    return xmlFile([&](QXmlStreamWriter &x) {
        auto empty = [&](const QString &name, const QList<QPair<QString, QString>> &attributes = {}) {
            x.writeEmptyElement(W, name);
            for (const auto &a : attributes)
                x.writeAttribute(W, a.first, a.second);
        };
        x.writeNamespace(W, "w");
        x.writeStartElement(W, "numbering");
        const QStringList bullets{QString(QChar(0x2022)), QString(QChar(0x25E6)), QString(QChar(0x25AA))};
        for (int abstract = 0; abstract < 2; ++abstract) {
            x.writeStartElement(W, "abstractNum");
            x.writeAttribute(W, "abstractNumId", QString::number(abstract));
            empty("multiLevelType", {{"val", "hybridMultilevel"}});
            for (int level = 0; level < 9; ++level) {
                x.writeStartElement(W, "lvl");
                x.writeAttribute(W, "ilvl", QString::number(level));
                empty("start", {{"val", "1"}});
                empty("numFmt", {{"val", abstract ? "decimal" : "bullet"}});
                empty("lvlText", {{"val", abstract ? QString("%%1.").arg(level + 1) : bullets[level % 3]}});
                empty("lvlJc", {{"val", "left"}});
                x.writeStartElement(W, "pPr");
                empty("ind", {{"left", QString::number(720 * (level + 1))}, {"hanging", "360"}});
                x.writeEndElement();
                x.writeEndElement();
            }
            x.writeEndElement();
        }
        // One w:num per list, so each numbered list starts again at 1.
        for (int i = 0; i < ordered.size(); ++i) {
            x.writeStartElement(W, "num");
            x.writeAttribute(W, "numId", QString::number(i + 1));
            empty("abstractNumId", {{"val", ordered[i] ? "1" : "0"}});
            if (ordered[i]) {
                x.writeStartElement(W, "lvlOverride");
                x.writeAttribute(W, "ilvl", "0");
                empty("startOverride", {{"val", "1"}});
                x.writeEndElement();
            }
            x.writeEndElement();
        }
        x.writeEndElement();
    });
}
} // namespace

bool Docx::read(const QByteArray &bytes, QTextDocument *document, QStringList *warnings, QString *error) {
    QHash<QString, QByteArray> files;
    if (!Zip::read(bytes, &files, error))
        return false;
    if (!files.contains("word/document.xml")) {
        *error = tr("This isn't a Word document: it has no word/document.xml.");
        return false;
    }
    Reader reader;
    reader.readStyles(files.value("word/styles.xml"));
    reader.readNumbering(files.value("word/numbering.xml"));
    reader.readRelationships(files.value("word/_rels/document.xml.rels"));
    QString bodyError;
    const auto blocks = reader.body(files.value("word/document.xml"), &bodyError);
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

QByteArray Docx::write(const QTextDocument *document) {
    QByteArray body;
    QBuffer buffer(&body);
    buffer.open(QIODevice::WriteOnly);
    Writer writer(&buffer);
    writer.x.writeStartDocument("1.0", true);
    writer.x.writeNamespace(W, "w");
    writer.x.writeNamespace(R, "r");
    writer.x.writeStartElement(W, "document");
    writer.x.writeStartElement(W, "body");
    writer.frame(document->rootFrame());
    writer.x.writeStartElement(W, "sectPr");
    writer.element("pgSz", {{"w", "11906"}, {"h", "16838"}});
    writer.element("pgMar", {{"top", "1440"}, {"right", "1440"}, {"bottom", "1440"}, {"left", "1440"},
                             {"header", "708"}, {"footer", "708"}, {"gutter", "0"}});
    writer.x.writeEndElement();
    writer.x.writeEndElement(); // body
    writer.x.writeEndElement(); // document
    writer.x.writeEndDocument();

    const QByteArray contentTypes =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/word/document.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
        "<Override PartName=\"/word/styles.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
        "<Override PartName=\"/word/numbering.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/>"
        "</Types>";
    const QByteArray packageRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" "
        "Target=\"word/document.xml\"/>"
        "</Relationships>";
    const QByteArray documentRels = xmlFile([&](QXmlStreamWriter &x) {
        const QString ns = "http://schemas.openxmlformats.org/package/2006/relationships";
        const QString base = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/";
        x.writeDefaultNamespace(ns);
        x.writeStartElement(ns, "Relationships");
        auto relationship = [&](const QString &id, const QString &type, const QString &target, bool external) {
            x.writeEmptyElement(ns, "Relationship");
            x.writeAttribute("Id", id);
            x.writeAttribute("Type", base + type);
            x.writeAttribute("Target", target);
            if (external)
                x.writeAttribute("TargetMode", "External");
        };
        relationship("rStyles", "styles", "styles.xml", false);
        relationship("rNumbering", "numbering", "numbering.xml", false);
        for (int i = 0; i < writer.links.size(); ++i)
            relationship("rLink" + QString::number(i + 1), "hyperlink", writer.links[i], true);
        x.writeEndElement();
    });

    return Zip::write({
        {"[Content_Types].xml", contentTypes},
        {"_rels/.rels", packageRels},
        {"word/document.xml", body},
        {"word/_rels/document.xml.rels", documentRels},
        {"word/styles.xml", stylesXml()},
        {"word/numbering.xml", numberingXml(writer.numberOrdered)},
    });
}
