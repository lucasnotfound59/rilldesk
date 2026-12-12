import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: input
    implicitHeight: 39
    leftPadding: 12
    rightPadding: 12
    font.family: T.sans
    font.pixelSize: 14
    color: T.body
    placeholderTextColor: T.soft
    selectByMouse: true
    selectionColor: T.tint
    selectedTextColor: T.active
    background: Rectangle {
        radius: 8
        border.color: input.activeFocus ? T.accent : T.line
        color: "white"
    }
}
