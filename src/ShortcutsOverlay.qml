import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Every keyboard shortcut, grouped the way the menus are (F1 or Ctrl+/).
DialogFrame {
    id: overlay
    title: qsTr("Keyboard Shortcuts")
    implicitWidth: 900
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    readonly property var groups: [
        { name: qsTr("File"), keys: [
            ["Ctrl+N", qsTr("New document")],
            ["Ctrl+Shift+N", qsTr("New rich text document")],
            ["Ctrl+O", qsTr("Open")],
            ["Ctrl+S", qsTr("Save")],
            ["Ctrl+Shift+S", qsTr("Save as (also converts)")],
            ["Ctrl+Alt+S", qsTr("Save all")],
            ["Ctrl+E", qsTr("Export a copy")],
            ["Ctrl+W", qsTr("Close tab")],
            ["Ctrl+Tab", qsTr("Next tab")],
            ["Ctrl+Shift+Tab", qsTr("Previous tab")],
            ["Alt+1…9", qsTr("Go to tab")],
            ["Ctrl+Q", qsTr("Quit")] ] },
        { name: qsTr("Edit"), keys: [
            ["Ctrl+Z", qsTr("Undo")],
            ["Ctrl+Shift+Z", qsTr("Redo")],
            ["Ctrl+Shift+V", qsTr("Paste as plain text")],
            ["Ctrl+F", qsTr("Find")],
            ["Ctrl+H", qsTr("Replace")],
            ["F3 / Shift+F3", qsTr("Next / previous match")],
            ["Ctrl+G", qsTr("Go to line")],
            ["Ctrl+Shift+D", qsTr("Duplicate line")],
            ["Ctrl+Shift+K", qsTr("Delete line")],
            ["Alt+↑ / Alt+↓", qsTr("Move line up / down")],
            ["Ctrl+J", qsTr("Join lines")],
            ["F5", qsTr("Insert date and time")] ] },
        { name: qsTr("Format"), keys: [
            ["Ctrl+B", qsTr("Bold")],
            ["Ctrl+I", qsTr("Italic")],
            ["Ctrl+U", qsTr("Underline")],
            ["Ctrl+Shift+X", qsTr("Strikethrough")],
            ["Ctrl+`", qsTr("Code")],
            ["Ctrl+Alt+0…6", qsTr("Body text, heading 1–6")],
            ["Ctrl+Shift+8", qsTr("Bulleted list")],
            ["Ctrl+Shift+7", qsTr("Numbered list")],
            ["Ctrl+Shift+9", qsTr("Quote")],
            ["Ctrl+] / Ctrl+[", qsTr("Indent / outdent")],
            ["Ctrl+Shift+L E R J", qsTr("Align left, center, right, justify")],
            ["Ctrl+T", qsTr("Font")],
            ["Ctrl+Shift+> / <", qsTr("Bigger / smaller text")],
            ["Ctrl+K", qsTr("Insert link")],
            ["Ctrl+\\", qsTr("Clear formatting")] ] },
        { name: qsTr("View"), keys: [
            ["Ctrl+Shift+M", qsTr("Markdown / HTML preview")],
            ["Alt+Z", qsTr("Word wrap")],
            ["Ctrl+= / Ctrl+-", qsTr("Zoom in / out")],
            ["Ctrl+0", qsTr("Actual size")],
            ["Ctrl+Shift+F", qsTr("Focus mode")],
            ["F11", qsTr("Full screen")],
            ["F1 / Ctrl+/", qsTr("This list")] ] }
    ]

    Flickable {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(grid.implicitHeight, (overlay.parent ? overlay.parent.height : 700) - 160)
        contentHeight: grid.implicitHeight
        clip: true
        ScrollBar.vertical: ScrollBar {}

        GridLayout {
            id: grid
            width: parent.width
            columns: width > 700 ? 4 : 2
            columnSpacing: 28
            rowSpacing: 18

            Repeater {
                model: overlay.groups
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.alignment: Qt.AlignTop
                    Layout.fillWidth: true
                    spacing: 6
                    Label {
                        text: modelData.name
                        color: theme.accent
                        font.bold: true
                    }
                    Repeater {
                        model: modelData.keys
                        delegate: RowLayout {
                            required property var modelData
                            spacing: 10
                            Layout.fillWidth: true
                            Label {
                                text: modelData[1]
                                color: theme.foreground
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                            }
                            Label {
                                text: modelData[0]
                                color: theme.dimForeground
                                font.family: backend.sourceFont
                                font.pointSize: Math.max(6, Qt.application.font.pointSize - 1)
                            }
                        }
                    }
                }
            }
        }
    }
}
