pragma Singleton
import QtQuick

QtObject {
    readonly property color ink: "#1c2130"
    readonly property color body: "#303747"
    readonly property color muted: "#667085"
    readonly property color soft: "#838b9d"
    readonly property color line: "#e5e7ef"
    readonly property color surface: "#f7f8fb"
    readonly property color hover: "#edeff5"
    readonly property color accent: "#5d50dc"
    readonly property color active: "#5143cb"
    readonly property color tint: "#ebeafd"
    readonly property color light: "#f3f2ff"
    readonly property color green: "#12805c"
    readonly property color red: "#cb444e"
    readonly property color amber: "#b36313"
    readonly property string sans: "Inter"
    readonly property string mono: "JetBrains Mono"
    readonly property bool mac: Qt.platform.os === "osx"
    readonly property string ctrl: mac ? "⌘" : "Ctrl"
}
