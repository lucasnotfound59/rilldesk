import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: btn
    property string glyph: ""
    property string tip: ""
    property string variant: "ghost"
    property int iconSize: 17
    property int size: 13
    property bool primary: variant === "primary"
    property color tone: primary ? "white" : variant === "tinted" ? T.active : text ? T.body : T.muted
    property color fill: primary ? T.accent : variant === "tinted" ? T.tint
                                    : variant === "outline" ? "#ffffff" : "transparent"
    property int radius: 8
    property bool bold: primary
    implicitHeight: 32
    implicitWidth: Math.max(implicitHeight, parts.implicitWidth + (text ? 24 : 8))
    activeFocusOnTab: true
    Accessible.name: text || tip
    hoverEnabled: true
    ToolTip.visible: hovered && !!tip
    ToolTip.text: tip
    ToolTip.delay: 550
    opacity: enabled ? 1 : 0.52
    background: Rectangle {
        radius: btn.radius
        color: btn.down ? (btn.primary ? "#4635c6" : "#e1e3ef")
             : btn.hovered ? (btn.primary ? "#5243cf" : T.hover) : btn.fill
        border.width: btn.visualFocus || btn.variant === "outline" ? 1 : 0
        border.color: btn.visualFocus ? T.accent : "#dfe2ea"
        Behavior on color { ColorAnimation { duration: 90 } }
    }
    contentItem: Item {
        Row {
            id: parts
            anchors.centerIn: parent
            spacing: 7
            Glyph {
                name: btn.glyph
                visible: !!name
                size: btn.iconSize
                color: btn.tone
                anchors.verticalCenter: parent.verticalCenter
            }
            LabelText {
                visible: !!text
                text: btn.text
                size: btn.size
                strong: btn.bold
                color: btn.tone
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
