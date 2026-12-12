import QtQuick

Rectangle {
    id: badge
    required property string filename
    readonly property string suffix: filename.split(".").pop().toLowerCase()
    readonly property bool ts: ["ts", "tsx"].includes(suffix)
    readonly property bool js: ["js", "jsx"].includes(suffix)
    implicitWidth: 19
    implicitHeight: 19
    radius: 4
    color: ts ? "#e0edff" : js ? "#fff3c3" : T.tint
    LabelText {
        anchors.centerIn: parent
        text: badge.ts ? "TS" : badge.js ? "JS" : badge.suffix.slice(0, 2).toUpperCase()
        size: 10
        strong: true
        color: badge.ts ? "#276ecd" : badge.js ? "#90600c" : T.accent
    }
}
