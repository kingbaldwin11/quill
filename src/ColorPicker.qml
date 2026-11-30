import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Text or highlight color, offered from the current Omarchy palette first.
DialogFrame {
    id: picker
    property bool highlight: false
    signal picked(color value)
    title: highlight ? qsTr("Highlight Color") : qsTr("Text Color")
    implicitWidth: 380

    readonly property var swatches: [theme.red, theme.orange, theme.yellow, theme.green, theme.cyan, theme.blue,
        theme.magenta, theme.accent, theme.foreground, theme.dimForeground,
        "#e53935", "#fb8c00", "#fdd835", "#43a047", "#00acc1", "#1e88e5", "#8e24aa", "#6d4c41", "#000000", "#ffffff"]

    function choose(value) { picked(value); close() }

    Label {
        text: qsTr("From the theme")
        color: theme.dimForeground
    }
    GridLayout {
        columns: 10
        rowSpacing: 8
        columnSpacing: 8
        Repeater {
            model: picker.swatches
            delegate: AbstractButton {
                required property var modelData
                required property int index
                implicitWidth: 26
                implicitHeight: 26
                focusPolicy: Qt.StrongFocus
                onClicked: picker.choose(modelData)
                Keys.onReturnPressed: picker.choose(modelData)
                ToolTip.visible: hovered
                ToolTip.text: String(modelData)
                ToolTip.delay: 500
                hoverEnabled: true
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: modelData
                    border.width: parent.hovered || parent.visualFocus ? 2 : 1
                    border.color: parent.hovered || parent.visualFocus ? theme.brightForeground : theme.muted
                }
            }
        }
    }
    RowLayout {
        spacing: 8
        InputField {
            id: hex
            Layout.fillWidth: true
            placeholderText: "#rrggbb"
            color: theme.foreground
            selectByMouse: true
            validator: RegularExpressionValidator { regularExpression: /#?[0-9a-fA-F]{0,6}/ }
            Keys.onReturnPressed: apply.clicked()
        }
        Rectangle {
            implicitWidth: 26
            implicitHeight: 26
            radius: Math.min(4, theme.radius)
            border.color: theme.muted
            color: /^#?[0-9a-fA-F]{6}$/.test(hex.text) ? (hex.text[0] === "#" ? hex.text : "#" + hex.text) : "transparent"
        }
        DialogButton {
            id: apply
            text: qsTr("Apply")
            enabled: /^#?[0-9a-fA-F]{6}$/.test(hex.text)
            onClicked: picker.choose(hex.text[0] === "#" ? hex.text : "#" + hex.text)
        }
    }
    RowLayout {
        Layout.fillWidth: true
        DialogButton {
            text: picker.highlight ? qsTr("No Highlight") : qsTr("Automatic")
            onClicked: picker.choose("transparent")
        }
        Item { Layout.fillWidth: true }
        DialogButton { text: qsTr("Cancel"); onClicked: picker.close() }
    }
}
