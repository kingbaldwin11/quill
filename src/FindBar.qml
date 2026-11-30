import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Find and replace in the current document, docked under the text.
Rectangle {
    id: bar
    property var document
    property bool replacing: false
    property alias findText: findField.text
    property bool caseSensitive: false
    property bool wholeWords: false
    property bool regex: false
    readonly property bool invalid: regex && findField.text !== "" && document && !document.isValidPattern(findField.text)
    readonly property int matches: document && findField.text !== "" && !invalid
                                   ? document.countMatches(findField.text, caseSensitive, wholeWords, regex) + 0 * revision
                                   : 0
    property int revision: 0
    signal closed()

    implicitHeight: column.implicitHeight + 14
    color: theme.darkBackground
    Material.roundedScale: theme.radius

    function open(withReplace) {
        replacing = withReplace
        visible = true
        if (document && document.selectedText() !== "" && document.selectedText().indexOf("\n") < 0)
            findField.text = document.selectedText()
        findField.forceActiveFocus()
        findField.selectAll()
    }
    function next() { if (document && findField.text !== "" && !invalid) document.find(findField.text, false, caseSensitive, wholeWords, regex) }
    function previous() { if (document && findField.text !== "" && !invalid) document.find(findField.text, true, caseSensitive, wholeWords, regex) }
    function close() { visible = false; closed() }

    Connections {
        target: bar.document ? bar.document : null
        function onStatsChanged() { bar.revision++ }
    }

    Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: theme.muted }

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 7
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 6

        RowLayout {
            spacing: 6
            InputField {
                id: findField
                Layout.fillWidth: true
                Layout.maximumWidth: 420
                placeholderText: qsTr("Find")
                selectByMouse: true
                color: bar.invalid ? theme.red : theme.foreground
                Keys.onReturnPressed: (event) => event.modifiers & Qt.ShiftModifier ? bar.previous() : bar.next()
                Keys.onEnterPressed: bar.next()
                Keys.onEscapePressed: bar.close()
                onTextChanged: if (text !== "" && !bar.invalid) findTimer.restart()
                Timer {
                    id: findTimer
                    interval: 200
                    onTriggered: bar.next()
                }
            }
            Label {
                Layout.minimumWidth: 80
                color: bar.invalid ? theme.red : findField.text !== "" && bar.matches === 0 ? theme.red : theme.dimForeground
                text: findField.text === "" ? ""
                    : bar.invalid ? qsTr("Bad pattern")
                    : bar.matches === 0 ? qsTr("No matches")
                    : qsTr("%n matches", "", bar.matches)
            }
            FormatButton { text: "↑"; tip: qsTr("Previous match (Shift+Enter)"); onClicked: bar.previous() }
            FormatButton { text: "↓"; tip: qsTr("Next match (Enter)"); onClicked: bar.next() }
            FormatButton { text: "Aa"; tip: qsTr("Match case"); on: bar.caseSensitive; onClicked: bar.caseSensitive = !bar.caseSensitive }
            FormatButton { text: "W"; tip: qsTr("Whole words"); on: bar.wholeWords; onClicked: bar.wholeWords = !bar.wholeWords }
            FormatButton { text: ".*"; tip: qsTr("Regular expression"); on: bar.regex; onClicked: bar.regex = !bar.regex }
            FormatButton {
                text: bar.replacing ? qsTr("Hide Replace") : qsTr("Replace…")
                onClicked: bar.replacing = !bar.replacing
            }
            Item { Layout.fillWidth: true }
            FormatButton { text: "✕"; tip: qsTr("Close (Esc)"); onClicked: bar.close() }
        }

        RowLayout {
            visible: bar.replacing
            spacing: 6
            InputField {
                id: replaceField
                Layout.fillWidth: true
                Layout.maximumWidth: 420
                placeholderText: bar.regex ? qsTr("Replace with (\\1 for groups)") : qsTr("Replace with")
                selectByMouse: true
                color: theme.foreground
                Keys.onReturnPressed: replaceOne.clicked()
                Keys.onEscapePressed: bar.close()
            }
            DialogButton {
                id: replaceOne
                text: qsTr("Replace")
                enabled: findField.text !== "" && !bar.invalid
                onClicked: bar.document.replace(findField.text, replaceField.text, bar.caseSensitive, bar.wholeWords, bar.regex)
            }
            DialogButton {
                text: qsTr("Replace All")
                enabled: findField.text !== "" && !bar.invalid
                onClicked: bar.document.replaceAll(findField.text, replaceField.text, bar.caseSensitive, bar.wholeWords, bar.regex)
            }
            Item { Layout.fillWidth: true }
        }
    }
}
