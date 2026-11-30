import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A small toolbar button: a glyph or short label, lit when its format is on.
AbstractButton {
    id: button
    property bool on: false
    property string tip
    property color glyphColor: theme.foreground
    property alias label: glyph
    implicitWidth: Math.max(30, glyph.implicitWidth + 14)
    implicitHeight: 30
    focusPolicy: Qt.NoFocus
    hoverEnabled: true
    opacity: enabled ? 1 : 0.35

    ToolTip.visible: hovered && tip !== ""
    ToolTip.text: tip
    ToolTip.delay: 600

    contentItem: Label {
        id: glyph
        text: button.text
        color: button.on ? theme.accent : button.glyphColor
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: Math.min(4, theme.radius)
        color: button.on ? Qt.alpha(theme.accent, 0.16)
             : button.down ? Qt.alpha(theme.foreground, 0.16)
             : button.hovered ? Qt.alpha(theme.foreground, 0.08) : "transparent"
    }
}
