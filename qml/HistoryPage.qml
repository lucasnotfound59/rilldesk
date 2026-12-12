pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: page
    required property var dialog
    readonly property var desk: dialog.shell.desk
    property var results: []
    spacing: 10
    function choose(index) {
        const selected = results[index]
        if (selected) {
            dialog.close()
            desk.select(selected.id)
        }
    }
    function refresh() {
        results = desk.history(term.text)
        list.currentIndex = 0
        list.positionViewAtBeginning()
    }
    Timer { id: timer; interval: 160; onTriggered: page.refresh() }
    Component.onCompleted: { refresh(); term.forceActiveFocus() }
    Connections {
        target: page.dialog.shell.language
        function onChanged() { page.refresh() }
    }
    Field {
        id: term
        objectName: "search"
        Layout.fillWidth: true
        placeholderText: qsTr("搜索工作区、智能体或消息正文")
        onTextEdited: timer.restart()
        onAccepted: {
            if (timer.running)
                page.refresh()
            page.choose(list.currentIndex)
        }
        Keys.onDownPressed: list.incrementCurrentIndex()
        Keys.onUpPressed: list.decrementCurrentIndex()
    }
    ListView {
        id: list
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(386, page.dialog.shell.height - 222)
        boundsBehavior: Flickable.StopAtBounds
        model: page.results
        clip: true
        ScrollBar.vertical: ScrollBar { width: 8 }
        LabelText { visible: !list.count; text: qsTr("没有匹配的会话"); anchors.centerIn: parent; color: T.muted }
        delegate: AbstractButton {
            id: row
            required property var modelData
            required property int index
            width: list.width - 6
            height: 53
            hoverEnabled: true
            padding: 9
            Accessible.name: modelData.title
            onClicked: page.choose(index)
            background: Rectangle {
                color: row.hovered || list.currentIndex === row.index ? T.surface : "transparent"
                radius: 8
            }
            contentItem: RowLayout {
                spacing: 9
                Glyph { name: T.agentIcon(row.modelData.agent); size: 16 }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    LabelText {
                        text: row.modelData.title
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        size: 14
                    }
                    LabelText {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: [row.modelData.name, row.modelData.agent, row.modelData.archived ? qsTr("已归档") : "",
                               row.modelData.closed ? qsTr("已关闭") : "", row.modelData.demo ? qsTr("演示") : ""].filter(Boolean).join("  ·  ")
                        size: 12
                        color: T.muted
                    }
                }
                LabelText { text: row.modelData.updated; size: 12; color: T.muted }
            }
        }
    }
    LabelText {
        color: T.muted
        size: 12
        text: qsTr("选中已归档的工作区或已关闭的标签即可恢复。")
        Layout.fillWidth: true
        wrapMode: Text.Wrap
    }
}
