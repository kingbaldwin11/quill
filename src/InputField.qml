import QtQuick
import QtQuick.Controls
import QtQuick.Templates as T

// A compact, theme-colored text field: Material's floats its placeholder
// into a label, which makes it too tall for the find bar and dialogs.
T.TextField {
    id: field
    implicitWidth: 220
    implicitHeight: 32
    leftPadding: 10
    rightPadding: 10
    verticalAlignment: TextInput.AlignVCenter
    color: theme.foreground
    selectionColor: Qt.alpha(theme.accent, 0.35)
    selectedTextColor: theme.brightForeground
    placeholderTextColor: theme.muted
    selectByMouse: true
    // The style's own control font, so fields match the labels beside them.
    font: styleFont.font
    Label {
        id: styleFont
        visible: false
    }

    Text {
        x: field.leftPadding
        width: field.width - field.leftPadding - field.rightPadding
        height: field.height
        verticalAlignment: Text.AlignVCenter
        text: field.placeholderText
        color: field.placeholderTextColor
        font: field.font
        elide: Text.ElideRight
        visible: field.text === "" && field.preeditText === ""
    }
    background: Rectangle {
        color: theme.background
        radius: Math.min(6, theme.radius)
        border.width: field.activeFocus ? 2 : 1
        border.color: field.activeFocus ? theme.accent : theme.muted
    }
}
