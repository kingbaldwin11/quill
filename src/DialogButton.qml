import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Button {
    id: button
    property bool primary: false
    property bool danger: false
    flat: true
    focusPolicy: Qt.StrongFocus
    Material.roundedScale: theme.radius
    contentItem: Label {
        text: button.text
        color: button.primary ? theme.accentForeground : button.danger ? theme.red : theme.foreground
        font.bold: button.primary
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        implicitWidth: 88
        implicitHeight: 34
        radius: Math.min(6, theme.radius)
        color: button.primary ? (button.down ? Qt.darker(theme.accent, 1.2) : theme.accent)
             : button.down ? Qt.alpha(theme.foreground, 0.18)
             : button.hovered || button.visualFocus ? Qt.alpha(theme.foreground, 0.1) : "transparent"
        border.color: button.visualFocus ? theme.accent : button.primary ? "transparent" : theme.muted
        border.width: 1
    }
}
