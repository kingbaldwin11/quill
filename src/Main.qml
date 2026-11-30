import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window
import Quill

ApplicationWindow {
    id: win
    width: 1100
    height: 760
    minimumWidth: 560
    minimumHeight: 380
    visible: true
    title: doc ? (doc.modified ? "• " : "") + doc.title + " — Quill" : "Quill"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.primary: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground
    Material.roundedScale: theme.radius

    readonly property var doc: backend.current
    readonly property var editor: editors.count > backend.currentIndex ? editors.itemAt(backend.currentIndex) : null
    readonly property var area: editor ? editor.area : null
    readonly property bool rich: doc ? doc.kind === 3 : false
    readonly property bool source: doc ? doc.kind !== 3 : true
    readonly property bool formattable: doc ? doc.kind !== 0 : false
    readonly property bool modal: closeDialog.visible || quitDialog.visible || lossyDialog.visible || lineDialog.visible
                                  || linkDialog.visible || tableDialog.visible || colorPicker.visible
                                  || fontPicker.visible || about.visible || shortcuts.visible
    readonly property bool focusMode: backend.focusMode
    property bool quitting: false
    property var closing: null

    // ------------------------------------------------------------ actions

    function focusEditor() { if (editor) editor.focusText() }
    function newDocument(kind) { backend.newDocument(kind); Qt.callLater(focusEditor) }
    function save() { if (doc) backend.save(doc) }
    function saveAs() { if (doc) backend.saveDialog(doc, "save") }
    function exportAs(format) { if (doc) backend.saveDialog(doc, "export", format || "pdf") }
    function requestClose(document) {
        if (!document)
            return
        if (document.modified) {
            closing = document
            closeDialog.open()
        } else {
            backend.closeDocument(document)
            Qt.callLater(focusEditor)
        }
    }
    function requestQuit() {
        if (backend.modifiedCount() > 0)
            quitDialog.open()
        else {
            quitting = true
            Qt.quit()
        }
    }
    function cycleTab(step) {
        const count = backend.documents.count
        backend.currentIndex = (backend.currentIndex + step + count) % count
        Qt.callLater(focusEditor)
    }
    function setZoom(value) { backend.zoom = value }
    function insertDate() {
        if (doc)
            doc.insertText(new Date().toLocaleString(Qt.locale(), Locale.ShortFormat))
    }
    function openFont() {
        if (!doc)
            return
        fontPicker.forEditor = !rich
        fontPicker.family = rich ? doc.fontFamily : backend.sourceFont
        fontPicker.size = rich ? doc.fontSize : backend.sourceFontSize
        fontPicker.open()
    }
    function openColor(highlight) {
        colorPicker.highlight = highlight
        colorPicker.open()
    }
    function openLink() {
        linkDialog.url = rich ? doc.linkHref : ""
        linkDialog.label = doc.selectedText()
        linkDialog.open()
    }
    function find(replace) { findBar.document = doc; findBar.open(replace) }

    onClosing: (close) => {
        if (!quitting && backend.modifiedCount() > 0) {
            close.accepted = false
            quitDialog.open()
        }
    }

    Connections {
        target: backend
        function onQuitReady() { win.quitting = true; Qt.quit() }
        function onConfirmLossy(document, path, formatId, purpose) {
            lossyDialog.target = document
            lossyDialog.path = path
            lossyDialog.formatId = formatId
            lossyDialog.purpose = purpose
            lossyDialog.open()
        }
        function onCurrentChanged() {
            findBar.document = win.doc
            Qt.callLater(win.focusEditor)
        }
    }

    // ------------------------------------------------------------ shortcuts
    // Every binding is a Shortcut, so it works wherever focus is; the menus
    // show the same keys as hints.

    component Key: Shortcut {
        context: Qt.ApplicationShortcut
        enabled: !win.modal
    }
    Key { sequences: [StandardKey.New]; onActivated: win.newDocument(0) }
    Key { sequence: "Ctrl+Shift+N"; onActivated: win.newDocument(3) }
    Key { sequences: [StandardKey.Open]; onActivated: backend.openDialog() }
    Key { sequences: [StandardKey.Save]; onActivated: win.save() }
    Key { sequence: "Ctrl+Shift+S"; onActivated: win.saveAs() }
    Key { sequence: "Ctrl+Alt+S"; onActivated: backend.saveAll() }
    Key { sequence: "Ctrl+E"; onActivated: win.exportAs("pdf") }
    Key { sequence: "Ctrl+W"; onActivated: win.requestClose(win.doc) }
    Key { sequence: "Ctrl+Q"; onActivated: win.requestQuit() }
    Key { sequences: ["Ctrl+Tab", "Ctrl+PgDown"]; onActivated: win.cycleTab(1) }
    Key { sequences: ["Ctrl+Shift+Tab", "Ctrl+Backtab", "Ctrl+PgUp"]; onActivated: win.cycleTab(-1) }
    Instantiator {
        model: 9
        delegate: Shortcut {
            required property int index
            sequence: "Alt+" + (index + 1)
            context: Qt.ApplicationShortcut
            enabled: !win.modal && index < backend.documents.count
            onActivated: backend.currentIndex = index
        }
    }
    Key { sequence: "Ctrl+Y"; onActivated: if (win.area) win.area.redo() }
    Key { sequence: "Ctrl+Shift+V"; onActivated: if (win.doc) win.doc.pastePlain(backend.clipboardText()) }
    Key { sequences: [StandardKey.Find]; onActivated: win.find(false) }
    Key { sequence: "Ctrl+H"; onActivated: win.find(true) }
    Key { sequences: ["F3", "Ctrl+G, N"]; onActivated: findBar.findText !== "" ? findBar.next() : win.find(false) }
    Key { sequence: "Shift+F3"; onActivated: findBar.findText !== "" ? findBar.previous() : win.find(false) }
    Key { sequence: "Ctrl+G"; onActivated: lineDialog.open() }
    Key { sequence: "Ctrl+Shift+D"; onActivated: win.doc.duplicateLines() }
    Key { sequence: "Ctrl+Shift+K"; onActivated: win.doc.deleteLines() }
    Key { sequence: "Alt+Up"; onActivated: win.doc.moveLines(-1) }
    Key { sequence: "Alt+Down"; onActivated: win.doc.moveLines(1) }
    Key { sequence: "Ctrl+J"; onActivated: win.doc.joinLines() }
    Key { sequence: "F5"; onActivated: win.insertDate() }
    Key { sequence: "Ctrl+B"; onActivated: win.doc.toggleBold() }
    Key { sequence: "Ctrl+I"; onActivated: win.doc.toggleItalic() }
    Key { sequence: "Ctrl+U"; onActivated: win.doc.toggleUnderline() }
    Key { sequence: "Ctrl+Shift+X"; onActivated: win.doc.toggleStrikeOut() }
    Key { sequence: "Ctrl+`"; onActivated: win.doc.toggleCode() }
    Instantiator {
        model: 7
        delegate: Shortcut {
            required property int index
            sequence: "Ctrl+Alt+" + index
            context: Qt.ApplicationShortcut
            enabled: !win.modal && win.formattable
            onActivated: win.doc.setHeading(index)
        }
    }
    Key { sequences: ["Ctrl+Shift+8", "Ctrl+*"]; onActivated: win.doc.toggleList(1) }
    Key { sequences: ["Ctrl+Shift+7", "Ctrl+&"]; onActivated: win.doc.toggleList(2) }
    Key { sequences: ["Ctrl+Shift+9", "Ctrl+("]; onActivated: win.doc.toggleQuote() }
    Key { sequence: "Ctrl+]"; onActivated: win.doc.indent() }
    Key { sequence: "Ctrl+["; onActivated: win.doc.outdent() }
    Key { sequence: "Ctrl+Shift+L"; enabled: win.rich && !win.modal; onActivated: win.doc.setAlignment(0) }
    Key { sequence: "Ctrl+Shift+E"; enabled: win.rich && !win.modal; onActivated: win.doc.setAlignment(1) }
    Key { sequence: "Ctrl+Shift+R"; enabled: win.rich && !win.modal; onActivated: win.doc.setAlignment(2) }
    Key { sequence: "Ctrl+Shift+J"; enabled: win.rich && !win.modal; onActivated: win.doc.setAlignment(3) }
    Key { sequence: "Ctrl+T"; onActivated: win.openFont() }
    Key { sequences: ["Ctrl+Shift+.", "Ctrl+>"]; enabled: win.rich && !win.modal; onActivated: win.doc.growFont(1) }
    Key { sequences: ["Ctrl+Shift+,", "Ctrl+<"]; enabled: win.rich && !win.modal; onActivated: win.doc.growFont(-1) }
    Key { sequence: "Ctrl+K"; onActivated: win.openLink() }
    Key { sequence: "Ctrl+\\"; onActivated: win.doc.clearFormatting() }
    Key { sequence: "Ctrl+Shift+M"; onActivated: backend.preview = !backend.preview }
    Key { sequence: "Alt+Z"; onActivated: backend.wordWrap = !backend.wordWrap }
    Key { sequences: [StandardKey.ZoomIn, "Ctrl+=", "Ctrl++"]; onActivated: win.setZoom(backend.zoom + 0.1) }
    Key { sequences: [StandardKey.ZoomOut, "Ctrl+-"]; onActivated: win.setZoom(backend.zoom - 0.1) }
    Key { sequence: "Ctrl+0"; onActivated: win.setZoom(1) }
    Key { sequence: "Ctrl+Shift+F"; onActivated: backend.focusMode = !backend.focusMode }
    Key { sequence: "Escape"; enabled: backend.focusMode && !win.modal && !findBar.visible; onActivated: backend.focusMode = false }
    Key { sequence: "F11"; onActivated: win.visibility = win.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen }
    Key { sequences: ["F1", "Ctrl+/", "Ctrl+?"]; onActivated: shortcuts.visible ? shortcuts.close() : shortcuts.open() }

    // ------------------------------------------------------------ menus

    menuBar: MenuBar {
        visible: !win.focusMode
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.darkBackground
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Qt.alpha(theme.muted, 0.5) }
        }
        delegate: MenuBarItem {
            id: barItem
            implicitHeight: 32
            contentItem: Label {
                text: barItem.text.replace("&", "")
                color: barItem.highlighted ? theme.accent : theme.foreground
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                color: barItem.highlighted ? Qt.alpha(theme.accent, 0.14) : "transparent"
                radius: Math.min(4, theme.radius)
            }
        }

        ThemedMenu {
            title: qsTr("&File")
            MenuEntry { text: qsTr("New"); hint: "Ctrl+N"; onTriggered: win.newDocument(0) }
            MenuEntry { text: qsTr("New Rich Text Document"); hint: "Ctrl+Shift+N"; onTriggered: win.newDocument(3) }
            MenuEntry { text: qsTr("New Markdown Document"); onTriggered: win.newDocument(1) }
            MenuEntry { text: qsTr("New HTML Document"); onTriggered: win.newDocument(2) }
            MenuSeparator {}
            MenuEntry { text: qsTr("Open…"); hint: "Ctrl+O"; onTriggered: backend.openDialog() }
            ThemedMenu {
                id: recentMenu
                title: qsTr("Open Recent")
                enabled: backend.recentFiles.length > 0
                Instantiator {
                    model: backend.recentFiles
                    delegate: MenuEntry {
                        required property string modelData
                        text: modelData.replace(/^\/home\/[^/]+/, "~")
                        onTriggered: backend.openPaths([modelData])
                    }
                    onObjectAdded: (index, object) => recentMenu.insertItem(index, object)
                    onObjectRemoved: (index, object) => recentMenu.removeItem(object)
                }
                MenuSeparator {}
                MenuEntry { text: qsTr("Clear Recent"); onTriggered: backend.clearRecent() }
            }
            MenuSeparator {}
            MenuEntry { text: qsTr("Save"); hint: "Ctrl+S"; onTriggered: win.save() }
            MenuEntry { text: qsTr("Save As…"); hint: "Ctrl+Shift+S"; onTriggered: win.saveAs() }
            MenuEntry { text: qsTr("Save All"); hint: "Ctrl+Alt+S"; enabled: backend.documents.count > 0; onTriggered: backend.saveAll() }
            ThemedMenu {
                title: qsTr("Export As")
                MenuEntry { text: qsTr("PDF…"); hint: "Ctrl+E"; onTriggered: win.exportAs("pdf") }
                MenuEntry { text: qsTr("Word Document (.docx)…"); onTriggered: win.exportAs("docx") }
                MenuEntry { text: qsTr("OpenDocument Text (.odt)…"); onTriggered: win.exportAs("odt") }
                MenuEntry { text: qsTr("HTML…"); onTriggered: win.exportAs("html") }
                MenuEntry { text: qsTr("Markdown…"); onTriggered: win.exportAs("md") }
                MenuEntry { text: qsTr("Plain Text…"); onTriggered: win.exportAs("txt") }
            }
            MenuEntry { text: qsTr("Reload from Disk"); enabled: win.doc && win.doc.path !== ""; onTriggered: win.doc.reload() }
            MenuSeparator {}
            MenuEntry { text: qsTr("Copy File Path"); enabled: win.doc && win.doc.path !== ""; onTriggered: backend.copyPath(win.doc) }
            MenuEntry { text: qsTr("Show in Folder"); enabled: win.doc && win.doc.path !== ""; onTriggered: backend.openFolder(win.doc) }
            MenuSeparator {}
            MenuEntry { text: qsTr("Close Tab"); hint: "Ctrl+W"; onTriggered: win.requestClose(win.doc) }
            MenuEntry { text: qsTr("Close Other Tabs"); enabled: backend.documents.count > 1; onTriggered: backend.closeOthers(win.doc) }
            MenuEntry { text: qsTr("Quit"); hint: "Ctrl+Q"; onTriggered: win.requestQuit() }
        }

        ThemedMenu {
            title: qsTr("&Edit")
            MenuEntry { text: qsTr("Undo"); hint: "Ctrl+Z"; enabled: win.area && win.area.canUndo; onTriggered: win.area.undo() }
            MenuEntry { text: qsTr("Redo"); hint: "Ctrl+Shift+Z"; enabled: win.area && win.area.canRedo; onTriggered: win.area.redo() }
            MenuSeparator {}
            MenuEntry { text: qsTr("Cut"); hint: "Ctrl+X"; enabled: win.area && win.area.selectedText !== ""; onTriggered: win.area.cut() }
            MenuEntry { text: qsTr("Copy"); hint: "Ctrl+C"; enabled: win.area && win.area.selectedText !== ""; onTriggered: win.area.copy() }
            MenuEntry { text: qsTr("Paste"); hint: "Ctrl+V"; enabled: win.area && win.area.canPaste; onTriggered: win.area.paste() }
            MenuEntry { text: qsTr("Paste as Plain Text"); hint: "Ctrl+Shift+V"; onTriggered: win.doc.pastePlain(backend.clipboardText()) }
            MenuEntry { text: qsTr("Select All"); hint: "Ctrl+A"; onTriggered: { win.area.selectAll(); win.focusEditor() } }
            MenuSeparator {}
            MenuEntry { text: qsTr("Find…"); hint: "Ctrl+F"; onTriggered: win.find(false) }
            MenuEntry { text: qsTr("Replace…"); hint: "Ctrl+H"; onTriggered: win.find(true) }
            MenuEntry { text: qsTr("Find Next"); hint: "F3"; onTriggered: findBar.findText !== "" ? findBar.next() : win.find(false) }
            MenuEntry { text: qsTr("Find Previous"); hint: "Shift+F3"; onTriggered: findBar.findText !== "" ? findBar.previous() : win.find(false) }
            MenuEntry { text: qsTr("Go to Line…"); hint: "Ctrl+G"; onTriggered: lineDialog.open() }
            MenuSeparator {}
            ThemedMenu {
                title: qsTr("Lines")
                MenuEntry { text: qsTr("Duplicate"); hint: "Ctrl+Shift+D"; onTriggered: win.doc.duplicateLines() }
                MenuEntry { text: qsTr("Delete"); hint: "Ctrl+Shift+K"; onTriggered: win.doc.deleteLines() }
                MenuEntry { text: qsTr("Move Up"); hint: "Alt+↑"; onTriggered: win.doc.moveLines(-1) }
                MenuEntry { text: qsTr("Move Down"); hint: "Alt+↓"; onTriggered: win.doc.moveLines(1) }
                MenuEntry { text: qsTr("Join"); hint: "Ctrl+J"; onTriggered: win.doc.joinLines() }
                MenuEntry { text: qsTr("Sort"); onTriggered: win.doc.sortLines() }
                MenuEntry { text: qsTr("Trim Trailing Spaces"); enabled: win.source; onTriggered: win.doc.trimTrailingWhitespace() }
            }
            ThemedMenu {
                title: qsTr("Change Case")
                MenuEntry { text: qsTr("UPPERCASE"); onTriggered: win.doc.transformCase(0) }
                MenuEntry { text: qsTr("lowercase"); onTriggered: win.doc.transformCase(1) }
                MenuEntry { text: qsTr("Title Case"); onTriggered: win.doc.transformCase(2) }
            }
            MenuEntry { text: qsTr("Insert Date and Time"); hint: "F5"; onTriggered: win.insertDate() }
        }

        ThemedMenu {
            title: qsTr("F&ormat")
            MenuEntry { text: qsTr("Bold"); hint: "Ctrl+B"; enabled: win.formattable; toggle: win.rich; on: win.doc && win.doc.bold; onTriggered: win.doc.toggleBold() }
            MenuEntry { text: qsTr("Italic"); hint: "Ctrl+I"; enabled: win.formattable; toggle: win.rich; on: win.doc && win.doc.italic; onTriggered: win.doc.toggleItalic() }
            MenuEntry { text: qsTr("Underline"); hint: "Ctrl+U"; enabled: win.formattable; toggle: win.rich; on: win.doc && win.doc.underline; onTriggered: win.doc.toggleUnderline() }
            MenuEntry { text: qsTr("Strikethrough"); hint: "Ctrl+Shift+X"; enabled: win.formattable; toggle: win.rich; on: win.doc && win.doc.strikeOut; onTriggered: win.doc.toggleStrikeOut() }
            MenuEntry { text: qsTr("Code"); hint: "Ctrl+`"; enabled: win.formattable; toggle: win.rich; on: win.doc && win.doc.code; onTriggered: win.doc.toggleCode() }
            MenuSeparator {}
            ThemedMenu {
                id: paragraphMenu
                title: qsTr("Paragraph Style")
                enabled: win.formattable
                MenuEntry { text: qsTr("Body Text"); hint: "Ctrl+Alt+0"; toggle: true; on: win.doc && win.doc.headingLevel === 0; onTriggered: win.doc.setHeading(0) }
                Instantiator {
                    id: headingItems
                    model: 6
                    delegate: MenuEntry {
                        required property int index
                        text: qsTr("Heading %1").arg(index + 1)
                        hint: "Ctrl+Alt+" + (index + 1)
                        toggle: true
                        on: win.doc && win.doc.headingLevel === index + 1
                        onTriggered: win.doc.setHeading(index + 1)
                    }
                    onObjectAdded: (index, object) => paragraphMenu.insertItem(index + 1, object)
                    onObjectRemoved: (index, object) => paragraphMenu.removeItem(object)
                }
            }
            MenuEntry { text: qsTr("Bulleted List"); hint: "Ctrl+Shift+8"; toggle: true; on: win.doc && win.doc.listStyle === 1; onTriggered: win.doc.toggleList(1) }
            MenuEntry { text: qsTr("Numbered List"); hint: "Ctrl+Shift+7"; toggle: true; on: win.doc && win.doc.listStyle === 2; onTriggered: win.doc.toggleList(2) }
            MenuEntry { text: qsTr("Quote"); hint: "Ctrl+Shift+9"; onTriggered: win.doc.toggleQuote() }
            MenuEntry { text: qsTr("Indent"); hint: "Ctrl+]"; onTriggered: win.doc.indent() }
            MenuEntry { text: qsTr("Outdent"); hint: "Ctrl+["; onTriggered: win.doc.outdent() }
            ThemedMenu {
                title: qsTr("Align")
                enabled: win.rich
                MenuEntry { text: qsTr("Left"); hint: "Ctrl+Shift+L"; toggle: true; on: win.doc && win.doc.alignment === 0; onTriggered: win.doc.setAlignment(0) }
                MenuEntry { text: qsTr("Center"); hint: "Ctrl+Shift+E"; toggle: true; on: win.doc && win.doc.alignment === 1; onTriggered: win.doc.setAlignment(1) }
                MenuEntry { text: qsTr("Right"); hint: "Ctrl+Shift+R"; toggle: true; on: win.doc && win.doc.alignment === 2; onTriggered: win.doc.setAlignment(2) }
                MenuEntry { text: qsTr("Justify"); hint: "Ctrl+Shift+J"; toggle: true; on: win.doc && win.doc.alignment === 3; onTriggered: win.doc.setAlignment(3) }
            }
            MenuSeparator {}
            MenuEntry { text: win.rich ? qsTr("Font…") : qsTr("Editor Font…"); hint: "Ctrl+T"; onTriggered: win.openFont() }
            MenuEntry { text: qsTr("Bigger"); hint: "Ctrl+Shift+>"; enabled: win.rich; onTriggered: win.doc.growFont(1) }
            MenuEntry { text: qsTr("Smaller"); hint: "Ctrl+Shift+<"; enabled: win.rich; onTriggered: win.doc.growFont(-1) }
            MenuEntry { text: qsTr("Text Color…"); enabled: win.formattable; onTriggered: win.openColor(false) }
            MenuEntry { text: qsTr("Highlight…"); enabled: win.formattable; onTriggered: win.openColor(true) }
            MenuEntry { text: qsTr("Clear Formatting"); hint: "Ctrl+\\"; enabled: win.formattable; onTriggered: win.doc.clearFormatting() }
            MenuSeparator {}
            MenuEntry { text: qsTr("Insert Link…"); hint: "Ctrl+K"; onTriggered: win.openLink() }
            MenuEntry { text: qsTr("Insert Table…"); enabled: win.formattable; onTriggered: tableDialog.open() }
            MenuEntry { text: qsTr("Insert Horizontal Line"); onTriggered: win.doc.insertHorizontalRule() }
            MenuSeparator {}
            ThemedMenu {
                title: qsTr("Convert Document To")
                MenuEntry { text: qsTr("Plain Text"); toggle: true; on: win.doc && win.doc.kind === 0; onTriggered: win.doc.convertTo(0) }
                MenuEntry { text: qsTr("Markdown"); toggle: true; on: win.doc && win.doc.kind === 1; onTriggered: win.doc.convertTo(1) }
                MenuEntry { text: qsTr("HTML"); toggle: true; on: win.doc && win.doc.kind === 2; onTriggered: win.doc.convertTo(2) }
                MenuEntry { text: qsTr("Rich Text"); toggle: true; on: win.doc && win.doc.kind === 3; onTriggered: win.doc.convertTo(3) }
            }
            ThemedMenu {
                title: qsTr("Line Endings")
                enabled: win.source
                MenuEntry { text: qsTr("Unix (LF)"); toggle: true; on: win.doc && !win.doc.crlf; onTriggered: win.doc.crlf = false }
                MenuEntry { text: qsTr("Windows (CRLF)"); toggle: true; on: win.doc && win.doc.crlf; onTriggered: win.doc.crlf = true }
            }
        }

        ThemedMenu {
            title: qsTr("&View")
            MenuEntry { text: qsTr("Toolbar"); toggle: true; on: backend.toolbar; onTriggered: backend.toolbar = !backend.toolbar }
            MenuEntry { text: qsTr("Status Bar"); toggle: true; on: backend.statusBar; onTriggered: backend.statusBar = !backend.statusBar }
            MenuEntry { text: qsTr("Line Numbers"); toggle: true; on: backend.lineNumbers; onTriggered: backend.lineNumbers = !backend.lineNumbers }
            MenuEntry { text: qsTr("Word Wrap"); hint: "Alt+Z"; toggle: true; on: backend.wordWrap; onTriggered: backend.wordWrap = !backend.wordWrap }
            MenuEntry { text: qsTr("Highlight Current Line"); toggle: true; on: backend.highlightLine; onTriggered: backend.highlightLine = !backend.highlightLine }
            MenuEntry { text: qsTr("Preview"); hint: "Ctrl+Shift+M"; toggle: true; on: backend.preview; enabled: win.doc && (win.doc.kind === 1 || win.doc.kind === 2); onTriggered: backend.preview = !backend.preview }
            MenuSeparator {}
            MenuEntry { text: qsTr("Zoom In"); hint: "Ctrl+="; onTriggered: win.setZoom(backend.zoom + 0.1) }
            MenuEntry { text: qsTr("Zoom Out"); hint: "Ctrl+-"; onTriggered: win.setZoom(backend.zoom - 0.1) }
            MenuEntry { text: qsTr("Actual Size"); hint: "Ctrl+0"; onTriggered: win.setZoom(1) }
            ThemedMenu {
                title: qsTr("Tab Width")
                MenuEntry { text: qsTr("%1 spaces").arg(2); toggle: true; on: backend.tabWidth === 2; onTriggered: backend.tabWidth = 2 }
                MenuEntry { text: qsTr("%1 spaces").arg(4); toggle: true; on: backend.tabWidth === 4; onTriggered: backend.tabWidth = 4 }
                MenuEntry { text: qsTr("%1 spaces").arg(8); toggle: true; on: backend.tabWidth === 8; onTriggered: backend.tabWidth = 8 }
            }
            MenuSeparator {}
            MenuEntry { text: qsTr("Focus Mode"); hint: "Ctrl+Shift+F"; toggle: true; on: backend.focusMode; onTriggered: backend.focusMode = !backend.focusMode }
            MenuEntry { text: qsTr("Full Screen"); hint: "F11"; toggle: true; on: win.visibility === Window.FullScreen
                        onTriggered: win.visibility = win.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen }
        }

        ThemedMenu {
            title: qsTr("&Help")
            MenuEntry { text: qsTr("Keyboard Shortcuts"); hint: "F1"; onTriggered: shortcuts.open() }
            MenuEntry { text: qsTr("About Quill"); onTriggered: about.open() }
        }
    }

    // ------------------------------------------------------------ layout

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Tabs, once there's more than one document.
            Rectangle {
                Layout.fillWidth: true
                visible: backend.documents.count > 1 && !win.focusMode
                implicitHeight: 36
                color: theme.darkBackground
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Qt.alpha(theme.muted, 0.5) }

                ListView {
                    id: tabs
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    orientation: ListView.Horizontal
                    model: backend.documents
                    currentIndex: backend.currentIndex
                    spacing: 2
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    highlightMoveDuration: 0
                    onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
                    delegate: AbstractButton {
                        id: tab
                        required property var document
                        required property int index
                        readonly property bool current: index === backend.currentIndex
                        width: Math.min(220, Math.max(110, tabLabel.implicitWidth + 52))
                        height: tabs.height
                        hoverEnabled: true
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.currentIndex = index
                        ToolTip.visible: hovered && document.path !== ""
                        ToolTip.text: document.path
                        ToolTip.delay: 800

                        TapHandler {
                            acceptedButtons: Qt.MiddleButton
                            onTapped: win.requestClose(tab.document)
                        }
                        background: Rectangle {
                            color: tab.current ? theme.background : tab.hovered ? Qt.alpha(theme.foreground, 0.05) : "transparent"
                            Rectangle {
                                visible: tab.current
                                anchors.top: parent.top
                                width: parent.width
                                height: 2
                                color: theme.accent
                            }
                        }
                        contentItem: RowLayout {
                            spacing: 6
                            Label {
                                id: tabLabel
                                Layout.fillWidth: true
                                Layout.leftMargin: 10
                                text: tab.document.title
                                elide: Text.ElideMiddle
                                color: tab.current ? theme.brightForeground : theme.dimForeground
                            }
                            FormatButton {
                                Layout.rightMargin: 4
                                implicitWidth: 22
                                implicitHeight: 22
                                text: tab.document.modified && !hovered ? "●" : "✕"
                                glyphColor: tab.document.modified && !hovered ? theme.accent : theme.dimForeground
                                tip: qsTr("Close")
                                onClicked: win.requestClose(tab.document)
                            }
                        }
                    }
                }
            }

            // Formatting toolbar: real formatting for rich text, markup for
            // Markdown and HTML. Plain text has nothing to format.
            Rectangle {
                id: toolbar
                Layout.fillWidth: true
                visible: backend.toolbar && !win.focusMode && win.doc !== null
                implicitHeight: 40
                color: theme.darkBackground
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Qt.alpha(theme.muted, 0.5) }

                Flickable {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    contentWidth: tools.implicitWidth
                    flickableDirection: Flickable.HorizontalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true

                    RowLayout {
                        id: tools
                        height: parent.height
                        spacing: 2

                        FormatButton {
                            id: styleButton
                            enabled: win.formattable
                            text: (win.doc && win.doc.headingLevel > 0 ? qsTr("Heading %1").arg(win.doc.headingLevel) : qsTr("Body Text")) + "  ▾"
                            implicitWidth: 112
                            tip: qsTr("Paragraph style")
                            onClicked: styleMenu.popup(styleButton, 0, styleButton.height)
                            ThemedMenu {
                                id: styleMenu
                                MenuEntry { text: qsTr("Body Text"); toggle: true; on: win.doc && win.doc.headingLevel === 0; onTriggered: win.doc.setHeading(0) }
                                MenuEntry { text: qsTr("Heading 1"); toggle: true; on: win.doc && win.doc.headingLevel === 1; onTriggered: win.doc.setHeading(1) }
                                MenuEntry { text: qsTr("Heading 2"); toggle: true; on: win.doc && win.doc.headingLevel === 2; onTriggered: win.doc.setHeading(2) }
                                MenuEntry { text: qsTr("Heading 3"); toggle: true; on: win.doc && win.doc.headingLevel === 3; onTriggered: win.doc.setHeading(3) }
                                MenuEntry { text: qsTr("Heading 4"); toggle: true; on: win.doc && win.doc.headingLevel === 4; onTriggered: win.doc.setHeading(4) }
                            }
                        }
                        FormatButton {
                            visible: win.rich
                            text: win.doc ? win.doc.fontFamily : ""
                            implicitWidth: 150
                            label.elide: Text.ElideRight
                            tip: qsTr("Font (Ctrl+T)")
                            onClicked: win.openFont()
                        }
                        FormatButton { visible: win.rich; text: "−"; tip: qsTr("Smaller"); onClicked: win.doc.growFont(-1) }
                        Label {
                            visible: win.rich
                            text: win.doc ? Math.round(win.doc.fontSize) : ""
                            color: theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            Layout.preferredWidth: 24
                        }
                        FormatButton { visible: win.rich; text: "+"; tip: qsTr("Bigger"); onClicked: win.doc.growFont(1) }
                        Separator { visible: win.formattable }
                        FormatButton { enabled: win.formattable; text: "B"; label.font.bold: true; tip: qsTr("Bold (Ctrl+B)"); on: win.rich && win.doc.bold; onClicked: win.doc.toggleBold() }
                        FormatButton { enabled: win.formattable; text: "I"; label.font.italic: true; tip: qsTr("Italic (Ctrl+I)"); on: win.rich && win.doc.italic; onClicked: win.doc.toggleItalic() }
                        FormatButton { enabled: win.formattable; text: "U"; label.font.underline: true; tip: qsTr("Underline (Ctrl+U)"); on: win.rich && win.doc.underline; onClicked: win.doc.toggleUnderline() }
                        FormatButton { enabled: win.formattable; text: "S"; label.font.strikeout: true; tip: qsTr("Strikethrough (Ctrl+Shift+X)"); on: win.rich && win.doc.strikeOut; onClicked: win.doc.toggleStrikeOut() }
                        FormatButton { enabled: win.formattable; text: "</>"; label.font.family: backend.sourceFont; tip: qsTr("Code (Ctrl+`)"); on: win.rich && win.doc.code; onClicked: win.doc.toggleCode() }
                        FormatButton {
                            enabled: win.formattable
                            text: "A"
                            label.font.bold: true
                            tip: qsTr("Text color")
                            onClicked: win.openColor(false)
                            Rectangle {
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 4
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 16
                                height: 3
                                color: win.rich && win.doc.textColor.valid && win.doc.textColor.a > 0 ? win.doc.textColor : theme.foreground
                            }
                        }
                        FormatButton {
                            enabled: win.formattable
                            text: "▌"
                            glyphColor: theme.yellow
                            tip: qsTr("Highlight")
                            onClicked: win.openColor(true)
                        }
                        Separator {}
                        FormatButton { text: "•≡"; tip: qsTr("Bulleted list (Ctrl+Shift+8)"); on: win.doc && win.doc.listStyle === 1; onClicked: win.doc.toggleList(1) }
                        FormatButton { text: "1≡"; tip: qsTr("Numbered list (Ctrl+Shift+7)"); on: win.doc && win.doc.listStyle === 2; onClicked: win.doc.toggleList(2) }
                        FormatButton { text: "❝"; tip: qsTr("Quote (Ctrl+Shift+9)"); onClicked: win.doc.toggleQuote() }
                        FormatButton { text: "⇤"; tip: qsTr("Outdent (Ctrl+[)"); onClicked: win.doc.outdent() }
                        FormatButton { text: "⇥"; tip: qsTr("Indent (Ctrl+])"); onClicked: win.doc.indent() }
                        Separator { visible: win.rich }
                        Repeater {
                            model: win.rich ? [
                                { align: 0, tip: qsTr("Align left (Ctrl+Shift+L)") },
                                { align: 1, tip: qsTr("Center (Ctrl+Shift+E)") },
                                { align: 2, tip: qsTr("Align right (Ctrl+Shift+R)") },
                                { align: 3, tip: qsTr("Justify (Ctrl+Shift+J)") } ] : []
                            delegate: FormatButton {
                                id: alignButton
                                required property var modelData
                                tip: modelData.tip
                                on: win.doc && win.doc.alignment === modelData.align
                                onClicked: win.doc.setAlignment(modelData.align)
                                contentItem: Item {
                                    Column {
                                        anchors.centerIn: parent
                                        spacing: 2
                                        Repeater {
                                            model: [14, 9, 14, 7]
                                            delegate: Rectangle {
                                                required property int modelData
                                                required property int index
                                                height: 2
                                                width: alignButton.modelData.align === 3 ? 14 : modelData
                                                x: alignButton.modelData.align === 1 ? (14 - width) / 2
                                                 : alignButton.modelData.align === 2 ? 14 - width : 0
                                                color: alignButton.on ? theme.accent : theme.foreground
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        Separator {}
                        FormatButton { text: qsTr("Link"); tip: qsTr("Insert link (Ctrl+K)"); onClicked: win.openLink() }
                        FormatButton { enabled: win.formattable; text: "▦"; tip: qsTr("Insert table"); onClicked: tableDialog.open() }
                        FormatButton { text: "―"; tip: qsTr("Insert horizontal line"); onClicked: win.doc.insertHorizontalRule() }
                        Item { Layout.fillWidth: true; Layout.minimumWidth: 12 }
                        FormatButton {
                            visible: win.doc && (win.doc.kind === 1 || win.doc.kind === 2)
                            text: qsTr("Preview")
                            on: backend.preview
                            tip: qsTr("Show the rendered document beside the source (Ctrl+Shift+M)")
                            onClicked: backend.preview = !backend.preview
                        }
                        FormatButton {
                            id: kindButton
                            text: (win.doc ? win.doc.kindName : "") + "  ▾"
                            tip: qsTr("How this document is edited; change it to convert")
                            glyphColor: theme.dimForeground
                            onClicked: kindMenu.popup(kindButton, 0, kindButton.height)
                            ThemedMenu {
                                id: kindMenu
                                MenuEntry { text: qsTr("Plain Text"); toggle: true; on: win.doc && win.doc.kind === 0; onTriggered: win.doc.convertTo(0) }
                                MenuEntry { text: qsTr("Markdown"); toggle: true; on: win.doc && win.doc.kind === 1; onTriggered: win.doc.convertTo(1) }
                                MenuEntry { text: qsTr("HTML"); toggle: true; on: win.doc && win.doc.kind === 2; onTriggered: win.doc.convertTo(2) }
                                MenuEntry { text: qsTr("Rich Text"); toggle: true; on: win.doc && win.doc.kind === 3; onTriggered: win.doc.convertTo(3) }
                            }
                        }
                    }
                }
            }

            // App-wide problems: a file that wouldn't open, a missing portal.
            Rectangle {
                Layout.fillWidth: true
                visible: backend.notice !== ""
                implicitHeight: noticeRow.implicitHeight + 14
                color: Qt.alpha(theme.red, 0.16)
                RowLayout {
                    id: noticeRow
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 8
                    Label {
                        Layout.fillWidth: true
                        text: backend.notice
                        wrapMode: Text.Wrap
                        color: theme.foreground
                    }
                    FormatButton { text: "✕"; tip: qsTr("Dismiss"); onClicked: backend.clearNotice() }
                }
            }

            StackLayout {
                id: stack
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: backend.currentIndex
                Repeater {
                    id: editors
                    model: backend.documents
                    delegate: Editor {}
                }
            }

            FindBar {
                id: findBar
                Layout.fillWidth: true
                visible: false
                document: win.doc
                onClosed: win.focusEditor()
            }

            // Status: position, size, and what the document is.
            Rectangle {
                Layout.fillWidth: true
                visible: backend.statusBar && !win.focusMode && win.doc !== null
                implicitHeight: 26
                color: theme.darkBackground
                Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Qt.alpha(theme.muted, 0.5) }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 16
                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideMiddle
                        color: theme.dimForeground
                        text: win.doc ? (win.doc.path !== "" ? win.doc.path.replace(/^\/home\/[^/]+/, "~") : qsTr("Not saved yet")) : ""
                    }
                    StatusText {
                        text: win.doc ? qsTr("Ln %1, Col %2").arg(win.doc.line.toLocaleString(Qt.locale(), 'f', 0))
                                                             .arg(win.doc.column.toLocaleString(Qt.locale(), 'f', 0)) : ""
                        onClicked: lineDialog.open()
                    }
                    StatusText {
                        text: win.doc ? qsTr("%n words", "", win.doc.wordCount) : ""
                    }
                    StatusText {
                        text: win.doc ? win.doc.formatName : ""
                        onClicked: kindMenu.popup()
                    }
                    StatusText {
                        visible: win.source
                        text: win.doc ? win.doc.encoding : ""
                    }
                    StatusText {
                        visible: win.source
                        text: win.doc && win.doc.crlf ? "CRLF" : "LF"
                        onClicked: win.doc.crlf = !win.doc.crlf
                    }
                    StatusText {
                        visible: backend.zoom !== 1
                        text: Math.round(backend.zoom * 100) + "%"
                        onClicked: win.setZoom(1)
                    }
                }
            }
        }

        DropArea {
            anchors.fill: parent
            keys: ["text/uri-list"]
            onDropped: (drop) => {
                backend.openPaths(drop.urls.map(u => u.toString()))
                drop.acceptProposedAction()
            }
            Rectangle {
                anchors.fill: parent
                visible: parent.containsDrag
                color: Qt.alpha(theme.accent, 0.08)
                border.color: theme.accent
                border.width: 2
                Label {
                    anchors.centerIn: parent
                    text: qsTr("Drop to open")
                    color: theme.accent
                    font.pointSize: Qt.application.font.pointSize + 6
                }
            }
        }
    }

    component Separator: Rectangle {
        implicitWidth: 1
        implicitHeight: 20
        Layout.leftMargin: 6
        Layout.rightMargin: 6
        color: theme.muted
    }

    component StatusText: AbstractButton {
        id: status
        hoverEnabled: true
        focusPolicy: Qt.NoFocus
        implicitHeight: 22
        implicitWidth: statusLabel.implicitWidth + 8
        contentItem: Label {
            id: statusLabel
            text: status.text
            color: status.hovered ? theme.foreground : theme.dimForeground
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: Math.min(4, theme.radius)
            color: status.hovered ? Qt.alpha(theme.foreground, 0.07) : "transparent"
        }
    }

    // ------------------------------------------------------------ dialogs

    DialogFrame {
        id: closeDialog
        title: win.closing ? qsTr("Save changes to %1?").arg(win.closing.title) : ""
        implicitWidth: 460
        onClosed: Qt.callLater(win.focusEditor)
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: theme.dimForeground
            text: qsTr("Your changes will be lost if you don't save them.")
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            DialogButton {
                text: qsTr("Don't Save")
                danger: true
                onClicked: { closeDialog.close(); backend.closeDocument(win.closing); win.closing = null }
            }
            Item { Layout.fillWidth: true }
            DialogButton { text: qsTr("Cancel"); onClicked: closeDialog.close() }
            DialogButton {
                text: qsTr("Save")
                primary: true
                focus: true
                onClicked: { closeDialog.close(); backend.saveAndClose(win.closing); win.closing = null }
            }
        }
    }

    DialogFrame {
        id: quitDialog
        title: qsTr("Quit with unsaved changes?")
        implicitWidth: 480
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: theme.dimForeground
            text: qsTr("%n documents have unsaved changes.", "", backend.modifiedCount())
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            DialogButton {
                text: qsTr("Quit Without Saving")
                danger: true
                onClicked: { win.quitting = true; Qt.quit() }
            }
            Item { Layout.fillWidth: true }
            DialogButton { text: qsTr("Cancel"); onClicked: { backend.cancelQuit(); quitDialog.close() } }
            DialogButton {
                text: qsTr("Save All")
                primary: true
                focus: true
                onClicked: { quitDialog.close(); backend.saveAllAndQuit() }
            }
        }
    }

    DialogFrame {
        id: lossyDialog
        property var target: null
        property string path
        property string formatId
        property string purpose
        title: qsTr("Save as %1?").arg(backend.formatName(formatId))
        implicitWidth: 480
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: theme.dimForeground
            text: lossyDialog.formatId === "txt"
                  ? qsTr("Plain text has no formatting, so headings, emphasis, links, and the like are left out. The words are kept.")
                  : qsTr("Markdown can't hold fonts, colors, or alignment, so those are left out. Headings, emphasis, lists, links, and tables are kept.")
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            Item { Layout.fillWidth: true }
            DialogButton { text: qsTr("Cancel"); onClicked: { backend.cancelQuit(); lossyDialog.close() } }
            DialogButton {
                text: qsTr("Save Anyway")
                primary: true
                focus: true
                onClicked: {
                    lossyDialog.close()
                    backend.saveAs(lossyDialog.target, lossyDialog.path, lossyDialog.formatId, "confirmed-" + lossyDialog.purpose)
                }
            }
        }
    }

    DialogFrame {
        id: lineDialog
        title: qsTr("Go to Line")
        implicitWidth: 340
        onOpened: { lineField.text = win.doc ? String(win.doc.line) : ""; lineField.selectAll(); lineField.forceActiveFocus() }
        onClosed: Qt.callLater(win.focusEditor)
        function go() {
            const line = parseInt(lineField.text)
            if (!isNaN(line) && win.doc) {
                const position = win.doc.positionOfLine(line)
                close()
                win.area.cursorPosition = position
                win.focusEditor()
            }
        }
        InputField {
            id: lineField
            Layout.fillWidth: true
            placeholderText: win.doc ? qsTr("Line number (1–%1)").arg(win.doc.lineCount) : ""
            inputMethodHints: Qt.ImhDigitsOnly
            validator: IntValidator { bottom: 1 }
            color: theme.foreground
            Keys.onReturnPressed: lineDialog.go()
            Keys.onEnterPressed: lineDialog.go()
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            DialogButton { text: qsTr("Cancel"); onClicked: lineDialog.close() }
            DialogButton { text: qsTr("Go"); primary: true; onClicked: lineDialog.go() }
        }
    }

    DialogFrame {
        id: linkDialog
        property alias url: urlField.text
        property alias label: labelField.text
        title: qsTr("Insert Link")
        implicitWidth: 460
        onOpened: urlField.forceActiveFocus()
        onClosed: Qt.callLater(win.focusEditor)
        function apply() {
            close()
            win.doc.insertLink(urlField.text.trim(), labelField.text)
        }
        InputField {
            id: urlField
            Layout.fillWidth: true
            placeholderText: qsTr("Address, like https://example.com")
            color: theme.foreground
            selectByMouse: true
            Keys.onReturnPressed: linkDialog.apply()
        }
        InputField {
            id: labelField
            Layout.fillWidth: true
            placeholderText: qsTr("Text to show (optional)")
            color: theme.foreground
            selectByMouse: true
            Keys.onReturnPressed: linkDialog.apply()
        }
        RowLayout {
            Layout.fillWidth: true
            DialogButton {
                visible: win.rich && win.doc && win.doc.linkHref !== ""
                text: qsTr("Remove Link")
                danger: true
                onClicked: { linkDialog.close(); win.doc.insertLink("", "") }
            }
            Item { Layout.fillWidth: true }
            DialogButton { text: qsTr("Cancel"); onClicked: linkDialog.close() }
            DialogButton { text: qsTr("Insert"); primary: true; enabled: urlField.text.trim() !== ""; onClicked: linkDialog.apply() }
        }
    }

    DialogFrame {
        id: tableDialog
        title: qsTr("Insert Table")
        implicitWidth: 340
        onOpened: rowsBox.forceActiveFocus()
        onClosed: Qt.callLater(win.focusEditor)
        GridLayout {
            columns: 2
            columnSpacing: 14
            Label { text: qsTr("Rows"); color: theme.dimForeground }
            SpinBox { id: rowsBox; from: 1; to: 50; value: 3; editable: true }
            Label { text: qsTr("Columns"); color: theme.dimForeground }
            SpinBox { id: columnsBox; from: 1; to: 20; value: 3; editable: true }
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            DialogButton { text: qsTr("Cancel"); onClicked: tableDialog.close() }
            DialogButton {
                text: qsTr("Insert")
                primary: true
                onClicked: { tableDialog.close(); win.doc.insertTable(rowsBox.value, columnsBox.value) }
            }
        }
    }

    ColorPicker {
        id: colorPicker
        onClosed: Qt.callLater(win.focusEditor)
        onPicked: (value) => highlight ? win.doc.setHighlight(value) : win.doc.setTextColor(value)
    }

    FontPicker {
        id: fontPicker
        property bool forEditor: false
        title: forEditor ? qsTr("Editor Font") : qsTr("Font")
        onClosed: Qt.callLater(win.focusEditor)
        onPicked: (family, size) => {
            if (forEditor) {
                backend.sourceFont = family
                backend.sourceFontSize = size
            } else {
                win.doc.setFontFamily(family)
                win.doc.setFontSize(size)
            }
        }
    }

    ShortcutsOverlay {
        id: shortcuts
        onClosed: Qt.callLater(win.focusEditor)
    }

    DialogFrame {
        id: about
        title: "Quill"
        implicitWidth: 420
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: theme.foreground
            text: qsTr("A text editor for Omarchy. Opens plain text, Markdown, HTML, Word, and OpenDocument files, converts between them, and exports PDF. It follows your Omarchy theme as you change it.")
        }
        Label {
            color: theme.dimForeground
            text: qsTr("Version %1").arg(backend.version)
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: theme.dimForeground
            text: qsTr("From a terminal: quill convert notes.md notes.docx")
            font.family: backend.sourceFont
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            DialogButton { text: qsTr("Close"); primary: true; onClicked: about.close() }
        }
    }

    Component.onCompleted: Qt.callLater(focusEditor)
}
