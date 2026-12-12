import QtQuick
import QtQuick.Layouts

Rectangle {
    id: approval
    required property var desk
    required property bool condensed
    readonly property int inset: condensed ? 12 : 16
    readonly property var request: approval.desk.current.approval
    color: "#fffdfa"
    border.color: "#ebd9bb"
    radius: 13
    implicitHeight: content.implicitHeight + 2 * inset
    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: approval.inset
        spacing: approval.condensed ? 8 : 12
        RowLayout {
            spacing: 8
            Glyph { name: "shield-alert"; size: 19; color: T.amber }
            LabelText { text: approval.request.title || ""; strong: true; size: 14 }
            Item { Layout.fillWidth: true }
            LabelText { text: "等待审批"; color: T.amber; size: 12 }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: command.implicitHeight + 19
            radius: 7
            color: "#f6f4f1"
            LabelText {
                id: command
                x: 12
                width: parent.width - 54
                anchors.verticalCenter: parent.verticalCenter
                text: approval.request.detail || ""
                wrapMode: Text.Wrap
                font.family: T.mono; size: 13; color: T.body
            }
            ActionButton {
                glyph: "copy"; iconSize: 15; tip: "复制请求"
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right; anchors.rightMargin: 4
                onClicked: approval.desk.copy(command.text)
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 9
            LabelText {
                text: approval.request.reason || ""
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                size: 12; color: T.muted
            }
            ActionButton {
                objectName: "decline"
                variant: "outline"; text: "拒绝"; implicitWidth: 66
                enabled: !approval.desk.current.stopping
                onClicked: approval.desk.decide(false)
            }
            ActionButton {
                objectName: "approve"
                variant: "primary"; text: approval.request.scope || "允许一次"; glyph: "check"; iconSize: 15
                enabled: !approval.desk.current.stopping && approval.request.canAccept !== false
                onClicked: approval.desk.decide(true)
            }
        }
    }
}
