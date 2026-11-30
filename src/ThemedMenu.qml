import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A menu drawn in the Omarchy palette rather than Material's own greys.
Menu {
    id: menu
    Material.roundedScale: theme.radius
    delegate: MenuEntry {}
    topPadding: 6
    bottomPadding: 6
    background: Rectangle {
        implicitWidth: 240
        color: theme.lighterBackground
        border.color: theme.muted
        border.width: 1
        radius: Math.min(8, theme.radius)
    }
}
