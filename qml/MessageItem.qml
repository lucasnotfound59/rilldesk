import QtQuick
import QtQuick.Layouts

Item {
    id: card
    required property string kind
    required property string body
    required property string details
    required property string statusText
    required property string stamp
    required property bool heading
    required property var window
    readonly property var desk: window.desk
    required property int margin
    readonly property bool user: kind === "user"
    readonly property bool assistant: kind === "assistant"
    readonly property bool issue: kind === "error"
    readonly property bool prose: user || assistant || issue
    readonly property bool headerVisible: heading && !user
    property bool unfolded: false
    height: stack.implicitHeight + (window.shortHeight ? (user ? 16 : prose ? 9 : 0) : (user ? 26 : prose ? 16 : 3))

    ColumnLayout {
        id: stack
        objectName: "messageContent"
        width: parent.width - 2 * card.margin
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: card.window.shortHeight ? 8 : 13
        RowLayout {
            visible: card.headerVisible
            Layout.fillWidth: true
            spacing: 10
            Rectangle {
                implicitWidth: 31; implicitHeight: 31; radius: 9
                color: "#25293c"
                Glyph { anchors.centerIn: parent; name: "terminal"; color: "white"; size: 20 }
            }
            LabelText { text: card.desk.current.agent; strong: true; size: 16 }
            LabelText { text: card.stamp; size: 12; color: T.soft }
            Item { Layout.fillWidth: true }
            ActionButton {
                visible: card.assistant; tip: "复制回复"
                glyph: "copy"; iconSize: 15; tone: T.soft
                onClicked: card.desk.copy(card.body)
            }
        }
        Rectangle {
            id: bubble
            visible: card.prose
            Layout.alignment: card.user ? Qt.AlignRight : Qt.AlignLeft
            Layout.preferredWidth: card.user ? Math.min(stack.width * 0.94, measure.implicitWidth + 36) : stack.width
            Layout.preferredHeight: message.contentHeight + (card.user || card.issue ? 26 : 0)
            Layout.topMargin: !card.headerVisible && !card.user ? (card.window.shortHeight ? 6 : 11) : 0
            color: card.user ? "#f0effe" : card.issue ? "#fff2f2" : "transparent"
            radius: 14
            LabelText { id: measure; visible: false; text: card.user ? card.body : ""; size: 15 }
            TextEdit {
                id: message
                anchors.centerIn: parent
                width: parent.width - (card.user || card.issue ? 34 : 0)
                readOnly: true
                selectByMouse: true
                selectionColor: T.tint
                selectedTextColor: T.active
                wrapMode: TextEdit.Wrap
                textFormat: card.assistant && card.statusText !== "running" ? TextEdit.RichText : TextEdit.PlainText
                text: textFormat === TextEdit.RichText ? card.desk.markdown(card.body) : card.body
                font.family: T.sans
                font.pixelSize: 15
                color: card.issue ? T.red : T.body
                activeFocusOnTab: false
            }
        }
        ColumnLayout {
            visible: !card.prose
            Layout.fillWidth: true
            spacing: 5
            ActionButton {
                id: tool
                Layout.fillWidth: true
                Layout.preferredHeight: card.window.shortHeight ? 32 : 37
                text: card.body
                enabled: !!card.details
                opacity: 1
                contentItem: RowLayout {
                    spacing: 10
                    Glyph {
                        Layout.leftMargin: 6
                        name: ({"read":"file-text", "edit":"file-pen", "search":"search", "terminal":"terminal", "approval":"shield-check"})[card.kind] || "info"
                        color: T.muted; size: 17
                    }
                    LabelText {
                        text: card.body; color: T.muted; size: 14
                        elide: Text.ElideRight
                        Layout.maximumWidth: Math.max(100, tool.width - 148)
                    }
                    Row {
                        visible: card.kind === "edit" && card.desk.current.demo
                        spacing: 6
                        LabelText { text: "+" + card.window.additions; size: 12; strong: true; color: T.green }
                        LabelText { text: "−" + card.window.removals; size: 12; strong: true; color: T.red }
                    }
                    Glyph {
                        visible: !!card.details
                        name: card.unfolded ? "chevron-down" : "chevron-right"
                        color: T.soft; size: 14
                    }
                    Item { Layout.fillWidth: true }
                    Glyph {
                        visible: !!card.statusText
                        name: card.statusText === "completed" ? "check" : card.statusText === "running" ? "loader" : "circle-alert"
                        color: card.statusText === "completed" ? T.green : card.statusText === "running" ? T.accent : T.amber
                        size: 16
                        Layout.rightMargin: 8
                    }
                }
                onClicked: card.unfolded = !card.unfolded
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: detail.implicitHeight + 24
                visible: card.unfolded
                color: T.surface; radius: 8
                LabelText {
                    id: detail
                    x: 14; y: 12; width: parent.width - 58
                    wrapMode: Text.Wrap
                    text: card.unfolded ? card.details : ""
                    font.family: T.mono
                    size: 12; color: T.muted
                }
                ActionButton {
                    anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 4
                    glyph: "copy"; tip: "复制详情"; iconSize: 14
                    onClicked: card.desk.copy(card.details)
                }
            }
        }
    }
}
