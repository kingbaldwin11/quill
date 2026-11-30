import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Quill

// One document's editor: a banner for messages, the line-number gutter, the
// text itself, and (for Markdown and HTML) a live preview beside it.
Item {
    id: editor
    required property var document
    property alias area: area
    readonly property bool rich: document.kind === 3
    readonly property bool previewable: document.kind === 1 || document.kind === 2
    readonly property bool showPreview: backend.preview && previewable && !backend.focusMode
    readonly property real fontSize: (rich ? backend.richFontSize : backend.sourceFontSize) * backend.zoom

    function focusText() { area.forceActiveFocus() }

    Material.roundedScale: theme.radius

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Messages for this document: what went wrong, what changed on disk.
        Rectangle {
            Layout.fillWidth: true
            visible: editor.document.message !== "" || editor.document.changedOnDisk
            implicitHeight: banner.implicitHeight + 16
            color: editor.document.messageIsError || editor.document.changedOnDisk
                   ? Qt.alpha(theme.red, 0.16) : Qt.alpha(theme.accent, 0.12)
            RowLayout {
                id: banner
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 8
                spacing: 10
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: theme.foreground
                    text: editor.document.changedOnDisk
                          ? qsTr("%1 changed on disk, and you have unsaved changes here.").arg(editor.document.title)
                          : editor.document.message
                }
                DialogButton {
                    visible: editor.document.changedOnDisk
                    text: qsTr("Reload")
                    onClicked: editor.document.reload()
                }
                DialogButton {
                    visible: editor.document.changedOnDisk
                    text: qsTr("Keep Mine")
                    onClicked: editor.document.keepMine()
                }
                FormatButton {
                    visible: !editor.document.changedOnDisk
                    text: "✕"
                    tip: qsTr("Dismiss")
                    onClicked: editor.document.clearMessage()
                }
            }
        }

        SplitView {
            id: split
            Layout.fillWidth: true
            Layout.fillHeight: true
            orientation: Qt.Horizontal
            handle: Rectangle {
                implicitWidth: 1
                color: SplitHandle.hovered || SplitHandle.pressed ? theme.accent : theme.muted
            }

            Item {
                SplitView.fillWidth: true
                SplitView.minimumWidth: 200

                Rectangle {
                    anchors.fill: parent
                    color: theme.background
                }

                LineNumbers {
                    id: gutter
                    visible: backend.lineNumbers && !editor.rich && !backend.focusMode
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: visible ? implicitWidth : 0
                    document: area.textDocument
                    contentY: scroll.contentItem.contentY
                    textTopPadding: area.topPadding
                    currentLine: editor.document.line
                    font: area.font
                    color: theme.muted
                    currentColor: theme.dimForeground
                }

                ScrollView {
                    id: scroll
                    anchors.left: gutter.right
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    clip: true
                    ScrollBar.horizontal.policy: backend.wordWrap ? ScrollBar.AlwaysOff : ScrollBar.AsNeeded

                    TextArea {
                        id: area
                        // A readable column for prose; code keeps the full width.
                        readonly property real column: editor.rich || backend.focusMode ? 760 * backend.zoom : 0
                        readonly property real sidePadding: column > 0 ? Math.max(28, (scroll.width - column) / 2) : 12

                        textFormat: editor.rich ? TextEdit.RichText : TextEdit.PlainText
                        wrapMode: backend.wordWrap || editor.rich ? TextEdit.Wrap : TextEdit.NoWrap
                        font.family: editor.rich ? backend.richFont : backend.sourceFont
                        font.pointSize: Math.max(6, editor.fontSize)
                        color: theme.foreground
                        selectionColor: Qt.alpha(theme.accent, 0.32)
                        selectedTextColor: theme.brightForeground
                        placeholderText: editor.rich ? qsTr("Start writing…") : ""
                        placeholderTextColor: theme.muted
                        persistentSelection: true
                        selectByMouse: true
                        leftPadding: sidePadding
                        rightPadding: sidePadding
                        topPadding: editor.rich ? 28 : 10
                        bottomPadding: 120
                        tabStopDistance: fontMetrics.averageCharacterWidth * backend.tabWidth
                        palette.link: theme.blue
                        background: null
                        Material.accent: theme.accent

                        FontMetrics {
                            id: fontMetrics
                            font: area.font
                        }

                        // The line the cursor is on, behind the text.
                        Rectangle {
                            z: -1
                            visible: backend.highlightLine && !editor.rich && area.selectionStart === area.selectionEnd
                                     && area.activeFocus
                            x: 0
                            width: area.width
                            y: area.cursorRectangle.y
                            height: area.cursorRectangle.height
                            color: Qt.alpha(theme.foreground, 0.05)
                        }

                        Component.onCompleted: {
                            editor.document.textDocument = area.textDocument
                            // Open at the top, not wherever loading left the cursor.
                            area.cursorPosition = 0
                            editor.document.cursorPosition = 0
                        }
                        Component.onDestruction: editor.document.textDocument = null

                        onCursorPositionChanged: editor.document.cursorPosition = cursorPosition
                        onSelectionStartChanged: editor.document.selectionStart = selectionStart
                        onSelectionEndChanged: editor.document.selectionEnd = selectionEnd
                        onTextChanged: if (editor.showPreview) previewTimer.restart()

                        Keys.onPressed: (event) => {
                            // Enter in a list continues it, as in any Markdown editor.
                            if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                                    && event.modifiers === Qt.NoModifier && editor.document.kind === 1) {
                                const line = editor.document.currentLineText()
                                const match = line.match(/^(\s*)([-*+]|(\d+)[.)])\s+(\[[ xX]\]\s+)?(.*)$/)
                                if (match) {
                                    if (match[5] === "") {
                                        // An empty item ends the list.
                                        editor.document.replaceCurrentLine(match[1])
                                    } else {
                                        const marker = match[3] !== undefined
                                                ? (parseInt(match[3]) + 1) + match[2].slice(-1) : match[2]
                                        area.insert(area.cursorPosition, "\n" + match[1] + marker + " "
                                                    + (match[4] ? "[ ] " : ""))
                                    }
                                    event.accepted = true
                                }
                            }
                        }

                        Connections {
                            target: editor.document
                            // Selects without taking focus: find-as-you-type
                            // must leave the keyboard in the find field.
                            function onSelectRequested(start, end) { area.select(start, end) }
                            function onContentReplaced() { previewTimer.restart() }
                        }
                    }
                }
            }

            // Live preview of Markdown or HTML source, in the theme.
            Rectangle {
                visible: editor.showPreview
                SplitView.preferredWidth: split.width / 2
                SplitView.minimumWidth: 200
                color: theme.darkBackground

                ScrollView {
                    id: previewScroll
                    anchors.fill: parent
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    TextArea {
                        id: preview
                        readOnly: true
                        textFormat: TextEdit.RichText
                        wrapMode: TextEdit.Wrap
                        font.family: backend.richFont
                        font.pointSize: Math.max(6, backend.richFontSize * backend.zoom)
                        color: theme.foreground
                        palette.link: theme.blue
                        selectionColor: Qt.alpha(theme.accent, 0.32)
                        selectByMouse: true
                        leftPadding: 24
                        rightPadding: 24
                        topPadding: 20
                        bottomPadding: 40
                        background: null
                        onLinkActivated: (link) => Qt.openUrlExternally(link)
                        HoverHandler {
                            cursorShape: preview.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.IBeamCursor
                        }
                    }
                }

                Timer {
                    id: previewTimer
                    interval: 250
                    onTriggered: preview.text = backend.previewHtml(editor.document.kind, area.text)
                }
                onVisibleChanged: if (visible) previewTimer.restart()
                Connections {
                    target: theme
                    function onChanged() { previewTimer.restart() }
                }

                // Keep the preview roughly level with the source as you scroll.
                Connections {
                    target: scroll.contentItem
                    enabled: editor.showPreview
                    function onContentYChanged() {
                        const source = scroll.contentItem
                        const target = previewScroll.contentItem
                        const range = source.contentHeight - source.height
                        if (range > 0)
                            target.contentY = Math.max(0, (target.contentHeight - target.height) * source.contentY / range)
                    }
                }
            }
        }
    }
}
