import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A menu item with its keyboard shortcut on the right and, for toggles, a
// check that follows the setting instead of the click.
MenuItem {
    id: item
    property string hint
    property bool toggle: false
    property bool on: false
    implicitHeight: 30
    leftPadding: 10
    rightPadding: item.subMenu ? 30 : 14

    contentItem: RowLayout {
        spacing: 10
        Label {
            text: item.toggle && item.on ? "✓" : ""
            color: theme.accent
            font.bold: true
            Layout.preferredWidth: 14
            horizontalAlignment: Text.AlignHCenter
        }
        Label {
            text: item.text
            color: item.enabled ? theme.foreground : theme.muted
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Label {
            text: item.hint
            visible: item.hint !== ""
            color: item.enabled ? theme.dimForeground : theme.muted
            font.pointSize: Math.max(6, Qt.application.font.pointSize - 1)
        }
    }
    arrow: Label {
        x: item.width - width - 10
        y: (item.height - height) / 2
        visible: item.subMenu
        text: "›"
        color: theme.dimForeground
        font.pointSize: Qt.application.font.pointSize + 3
    }
    indicator: Item {}
    background: Rectangle {
        color: item.highlighted ? Qt.alpha(theme.accent, 0.18) : "transparent"
        radius: Math.min(4, theme.radius)
        anchors.fill: parent
        anchors.leftMargin: 4
        anchors.rightMargin: 4
    }
}
