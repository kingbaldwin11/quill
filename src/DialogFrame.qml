import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The frame every dialog shares: centered, modal, in the theme's colors.
Popup {
    id: dialog
    property string title
    default property alias body: content.data
    modal: true
    focus: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(implicitWidth, (parent ? parent.width : 600) - 48)
    padding: 22
    closePolicy: Popup.CloseOnEscape
    Material.roundedScale: theme.radius
    Overlay.modal: Rectangle { color: Qt.alpha(theme.darkerBackground, 0.6) }
    background: Rectangle {
        color: theme.lighterBackground
        border.color: theme.muted
        radius: Math.min(10, theme.radius)
    }
    contentItem: ColumnLayout {
        id: content
        spacing: 14
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        Label {
            text: dialog.title
            visible: text !== ""
            font.bold: true
            font.pointSize: Qt.application.font.pointSize + 2
            color: theme.brightForeground
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
    }
}
