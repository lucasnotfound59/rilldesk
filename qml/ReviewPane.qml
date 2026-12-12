pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: pane
    required property var window
    readonly property var desk: window.desk
    property int fileIndex: 0
    readonly property var files: pane.desk.changes
    readonly property var file: files[fileIndex]
    readonly property int additions: files.reduce((n, f) => n + f.added, 0)
    readonly property int removals: files.reduce((n, f) => n + f.removed, 0)
    color: "white"
    objectName: "reviewPane"
    Connections {
        target: pane.desk
        function onSelected() { pane.fileIndex = 0; fileList.positionViewAtBeginning() }
        function onChangesChanged() { if (pane.fileIndex >= pane.desk.changes.length) pane.fileIndex = 0 }
    }
    onFileChanged: { if (lines) { lines.contentX = 0; lines.positionViewAtBeginning() } }
    Rectangle { width: 1; color: T.line; height: parent.height }
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 1
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 57
            Layout.leftMargin: 19
            Layout.rightMargin: 13
            spacing: 9
            Glyph { name: "files"; size: 17; color: T.body }
            LabelText { text: "文件变更"; size: 15; strong: true }
            Rectangle {
                implicitWidth: Math.max(22, count.implicitWidth + 12)
                implicitHeight: 21
                radius: 6
                color: "#f0f1f6"
                LabelText { id: count; text: pane.files.length; size: 12; strong: true; color: T.muted; anchors.centerIn: parent }
            }
            Item { Layout.fillWidth: true }
            LabelText { text: "+" + pane.additions; visible: !!pane.file; size: 13; strong: true; color: T.green }
            LabelText { text: "−" + pane.removals; visible: !!pane.file; size: 13; strong: true; color: T.red }
            ActionButton {
                glyph: "x"; iconSize: 16; tip: "关闭审查面板"
                onClicked: pane.window.hideReview()
            }
        }
        Item {
            visible: pane.files.length === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            Column {
                anchors.centerIn: parent
                spacing: 10
                Glyph { anchors.horizontalCenter: parent.horizontalCenter; name: "file-diff"; color: T.soft; size: 30 }
                LabelText { anchors.horizontalCenter: parent.horizontalCenter; text: "还没有文件变更"; color: T.muted }
            }
        }
        ListView {
            id: fileList
            visible: !!pane.file
            Layout.fillWidth: true
            Layout.leftMargin: 11
            Layout.rightMargin: 11
            Layout.preferredHeight: Math.min(contentHeight, pane.height * 0.28)
            Layout.bottomMargin: 16
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            spacing: 3
            ScrollBar.vertical: ScrollBar { width: 5 }
            model: pane.files
            delegate: ActionButton {
                id: item
                required property int index
                required property var modelData
                property bool selected: pane.fileIndex === index
                objectName: "changedFile" + index
                width: fileList.width
                height: 40
                text: modelData.name
                tip: modelData.path
                fill: selected ? T.light : "transparent"
                onClicked: pane.fileIndex = index
                contentItem: RowLayout {
                    spacing: 9
                    FileBadge { Layout.leftMargin: 10; filename: item.text }
                    LabelText {
                        Layout.fillWidth: true
                        text: item.text
                        elide: Text.ElideMiddle
                        size: 13
                        strong: item.selected
                        color: item.selected ? T.active : T.body
                    }
                    LabelText { text: "+" + item.modelData.added; color: T.green; size: 12; strong: true }
                    LabelText { text: "−" + item.modelData.removed; color: T.red; size: 12; strong: true; Layout.rightMargin: 12 }
                }
            }
        }
        Rectangle { color: T.line; Layout.fillWidth: true; implicitHeight: 1; visible: !!pane.file }
        RowLayout {
            visible: !!pane.file
            Layout.fillWidth: true
            Layout.preferredHeight: 49
            Layout.leftMargin: 18
            Layout.rightMargin: 11
            spacing: 2
            LabelText {
                Layout.fillWidth: true
                text: pane.file?.path || ""
                color: T.muted
                font.family: T.mono
                size: 12
                elide: Text.ElideMiddle
            }
            ActionButton {
                glyph: "copy"; iconSize: 15; tip: "复制此文件的 Diff"
                onClicked: pane.desk.copy(pane.file.patch)
            }
            ActionButton {
                objectName: "expandReview"
                glyph: pane.window.expanded ? "minimize-2" : "maximize-2"
                iconSize: 15; tip: pane.window.expanded ? "还原" : "展开审查"
                onClicked: pane.window.expanded = !pane.window.expanded
            }
        }
        ListView {
            id: lines
            visible: !!pane.file
            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            model: pane.file?.lines || []
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: Math.max(width, Math.ceil((pane.file?.lines || []).reduce((longest, l) => Math.max(longest, l.text.length), 0) * 7.8) + 94)
            flickableDirection: Flickable.AutoFlickIfNeeded
            ScrollBar.vertical: ScrollBar { width: 7 }
            ScrollBar.horizontal: ScrollBar { height: 8 }
            LabelText { visible: !lines.count; text: "没有文本差异"; anchors.centerIn: parent; color: T.muted; size: 13 }
            delegate: Rectangle {
                id: line
                required property var modelData
                readonly property string sign: modelData.sign
                readonly property bool hunk: sign === "@"
                readonly property bool minus: sign === "-"
                readonly property bool plus: sign === "+"
                width: lines.contentWidth
                height: hunk ? 30 : 24
                color: hunk ? "#f1f3f9" : plus ? "#e2f7ea" : minus ? "#ffeaeb" : "white"
                LabelText {
                    visible: line.hunk
                    x: 17; height: parent.height
                    text: line.hunk ? line.modelData.text : ""
                    font.family: T.mono; size: 12; color: "#677493"
                }
                Row {
                    visible: !line.hunk
                    height: parent.height
                    LabelText {
                        visible: pane.window.expanded
                        width: 43; height: parent.height
                        font.family: T.mono; size: 11
                        color: T.soft
                        text: line.modelData.old || ""
                        horizontalAlignment: Text.AlignRight
                    }
                    LabelText {
                        width: 34; height: parent.height
                        font.family: T.mono; size: 11
                        color: line.plus ? T.green : line.minus ? T.red : T.soft
                        text: line.modelData.number || (pane.window.expanded ? "" : line.modelData.old || "")
                        horizontalAlignment: Text.AlignRight
                    }
                    LabelText {
                        width: 27; height: parent.height
                        font.family: T.mono; size: 13; color: line.plus ? T.green : T.red
                        text: line.sign
                        horizontalAlignment: Text.AlignHCenter
                    }
                    LabelText {
                        height: parent.height
                        font.family: T.mono; size: 12; color: "#364159"
                        text: pane.desk.highlight(line.modelData.text)
                        textFormat: Text.RichText
                    }
                }
            }
        }
        Rectangle { visible: !!pane.file; color: T.line; Layout.fillWidth: true; implicitHeight: 1 }
        RowLayout {
            visible: !!pane.file
            Layout.preferredHeight: 46
            Layout.leftMargin: 18
            Layout.rightMargin: 12
            spacing: 4
            LabelText { text: "文件 " + (pane.fileIndex + 1) + " / " + pane.files.length; color: T.muted; size: 12 }
            Item { Layout.fillWidth: true }
            ActionButton {
                tip: "上一个文件"; glyph: "chevron-up"; iconSize: 16
                enabled: pane.fileIndex > 0
                onClicked: --pane.fileIndex
            }
            ActionButton {
                tip: "下一个文件"; glyph: "chevron-down"; iconSize: 16
                enabled: pane.fileIndex < pane.files.length - 1
                onClicked: ++pane.fileIndex
            }
        }
    }
}
