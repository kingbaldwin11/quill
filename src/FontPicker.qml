import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A searchable font list with a size and a live sample.
DialogFrame {
    id: picker
    property string family
    property real size: 12
    property bool monospaceOnly: false
    signal picked(string family, real size)
    implicitWidth: 460

    onOpened: {
        filter.text = ""
        list.currentIndex = Math.max(0, families.indexOf(family))
        list.positionViewAtIndex(list.currentIndex, ListView.Center)
        filter.forceActiveFocus()
    }

    readonly property var families: backend.fontFamilies.filter(f =>
        filter.text === "" || f.toLowerCase().indexOf(filter.text.toLowerCase()) >= 0)

    InputField {
        id: filter
        Layout.fillWidth: true
        placeholderText: qsTr("Search fonts")
        color: theme.foreground
        selectByMouse: true
        Keys.onDownPressed: list.incrementCurrentIndex()
        Keys.onUpPressed: list.decrementCurrentIndex()
        Keys.onReturnPressed: ok.clicked()
    }
    ListView {
        id: list
        Layout.fillWidth: true
        Layout.preferredHeight: 240
        clip: true
        model: picker.families
        highlightMoveDuration: 0
        ScrollBar.vertical: ScrollBar {}
        delegate: ItemDelegate {
            required property string modelData
            required property int index
            width: ListView.view.width
            height: 30
            highlighted: ListView.isCurrentItem
            onClicked: list.currentIndex = index
            onDoubleClicked: { list.currentIndex = index; ok.clicked() }
            contentItem: Label {
                text: modelData
                font.family: modelData
                color: highlighted ? theme.accent : theme.foreground
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { color: highlighted ? Qt.alpha(theme.accent, 0.15) : "transparent" }
        }
    }
    RowLayout {
        spacing: 10
        Label { text: qsTr("Size"); color: theme.dimForeground }
        SpinBox {
            id: sizeBox
            from: 6
            to: 96
            value: Math.round(picker.size)
            editable: true
        }
        Item { Layout.fillWidth: true }
    }
    Label {
        Layout.fillWidth: true
        Layout.preferredHeight: 56
        text: qsTr("The quick brown fox jumps over the lazy dog")
        font.family: list.currentIndex >= 0 ? picker.families[list.currentIndex] || picker.family : picker.family
        font.pointSize: sizeBox.value
        color: theme.foreground
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
    RowLayout {
        Layout.fillWidth: true
        Item { Layout.fillWidth: true }
        DialogButton { text: qsTr("Cancel"); onClicked: picker.close() }
        DialogButton {
            id: ok
            primary: true
            text: qsTr("Apply")
            onClicked: {
                const chosen = list.currentIndex >= 0 && picker.families[list.currentIndex] ? picker.families[list.currentIndex] : picker.family
                picker.picked(chosen, sizeBox.value)
                picker.close()
            }
        }
    }
}
