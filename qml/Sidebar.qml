pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Rectangle {
    id: side
    required property var window
    readonly property var desk: window.desk
    property var collapsed: ({})
    color: T.surface
    function toggle(id) {
        collapsed[id] = !collapsed[id]
        collapsedChanged()
    }
    function searchFocus() {
        finder.forceActiveFocus()
        finder.selectAll()
    }
    function choose(id) {
        side.desk.select(id)
        if (window.narrow)
            window.sideOpen = false
    }
    function add(project) {
        finder.clear()
        collapsed[project] = false
        collapsedChanged()
        side.desk.newSession(project, "Codex")
        if (window.narrow)
            window.sideOpen = false
    }
    Connections {
        target: side.desk
        function onSelected() {
            if (side.collapsed[side.desk.current.project])
                side.toggle(side.desk.current.project)
        }
    }
    Rectangle { anchors.right: parent.right; height: parent.height; width: 1; color: T.line }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 15
        anchors.rightMargin: 16
        spacing: 0
        RowLayout {
            Layout.preferredHeight: 72
            Layout.leftMargin: 5
            spacing: 9
            Image {
                source: "qrc:/assets/relay.svg"
                sourceSize: Qt.size(72, 72)
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
            }
            LabelText { text: "Relay"; size: 22; font.letterSpacing: -0.7; strong: true }
            Item { Layout.fillWidth: true }
            ActionButton {
                glyph: "panel-left"
                tip: "收起侧栏  " + T.ctrl + "+B"
                onClicked: side.window.sideOpen = false
            }
        }
        ActionButton {
            objectName: "newSession"
            Layout.fillWidth: true
            Layout.preferredHeight: 41
            variant: "primary"
            text: "新建会话"
            contentItem: RowLayout {
                spacing: 9
                Glyph { Layout.leftMargin: 13; name: "square-pen"; size: 17; color: "white" }
                LabelText { text: "新建会话"; strong: true; color: "white" }
                Item { Layout.fillWidth: true }
                LabelText { Layout.rightMargin: 13; text: T.ctrl + " N"; color: "#dedcff"; size: 12 }
            }
            onClicked: side.add(side.desk.current.project)
        }
        Field {
            id: finder
            objectName: "search"
            Layout.fillWidth: true
            Layout.topMargin: 11
            leftPadding: 37
            rightPadding: 53
            placeholderText: "搜索会话"
            font.pixelSize: 13
            Accessible.name: "搜索会话"
            Keys.onEscapePressed: { clear(); focus = false }
            Glyph { anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 16 }
            LabelText {
                visible: !finder.text
                color: T.soft
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                text: T.ctrl + " K"
                size: 12
            }
            ActionButton {
                visible: !!finder.text
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                glyph: "x"; tip: "清空搜索"; iconSize: 14
                onClicked: finder.clear()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 19
            Layout.bottomMargin: 5
            LabelText { text: finder.text ? "搜索结果" : "项目"; color: T.muted; size: 12; strong: true; Layout.leftMargin: 7 }
            Item { Layout.fillWidth: true }
            ActionButton {
                glyph: "folder-plus"
                tip: "打开本地项目  " + T.ctrl + "+O"
                onClicked: side.window.openFolder()
            }
        }
        Flickable {
            id: projectScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: tree.implicitHeight
            contentWidth: width
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { width: 5 }
            Column {
                id: tree
                width: parent.width
                spacing: 13
                Repeater {
                    model: side.desk.projects
                    delegate: Column {
                        id: project
                        required property var modelData
                        property string query: finder.text.trim().toLowerCase()
                        property var matches: modelData.sessions.filter(s => !query || (s.title + " " + s.agent + " " + modelData.name).toLowerCase().includes(query))
                        property bool expanded: !!query || !side.collapsed[modelData.id]
                        visible: matches.length > 0
                        width: tree.width
                        spacing: 2
                        RowLayout {
                            width: parent.width
                            spacing: 0
                            ActionButton {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 35
                                text: project.modelData.name
                                tip: project.modelData.demo ? "演示项目" : project.modelData.path
                                contentItem: RowLayout {
                                    spacing: 8
                                    Glyph { name: project.expanded ? "chevron-down" : "chevron-right"; size: 14; Layout.leftMargin: 5 }
                                    Glyph { name: project.expanded ? "folder-open" : "folder"; color: "#667085"; size: 17 }
                                    LabelText {
                                        strong: true
                                        text: project.modelData.name
                                        Layout.fillWidth: true
                                        elide: Text.ElideMiddle
                                    }
                                }
                                onClicked: side.toggle(project.modelData.id)
                            }
                            ActionButton {
                                glyph: "plus"; iconSize: 16
                                tip: "在 " + project.modelData.name + " 新建会话"
                                onClicked: side.add(project.modelData.id)
                            }
                        }
                        Column {
                            width: parent.width
                            visible: project.expanded
                            spacing: 2
                            Repeater {
                                model: project.matches
                                delegate: ActionButton {
                                    id: entry
                                    required property var modelData
                                    property bool active: side.desk.current.id === modelData.id
                                    x: 8
                                    width: project.width - 8
                                    height: 37
                                    radius: 7
                                    text: modelData.title
                                    tip: modelData.agent + " · " + modelData.title
                                    fill: active ? T.tint : "transparent"
                                    contentItem: RowLayout {
                                        spacing: 8
                                        Item {
                                            Layout.preferredWidth: 16
                                            Layout.leftMargin: 8
                                            Layout.fillHeight: true
                                            Rectangle {
                                                anchors.centerIn: parent
                                                width: 6; height: 6; radius: 3
                                                color: entry.modelData.waiting ? "#e29726" : entry.modelData.busy ? T.green : entry.active ? T.accent : "#c6cbd6"
                                            }
                                        }
                                        LabelText {
                                            text: entry.text; size: 14
                                            color: entry.active ? T.active : "#4c5567"
                                            strong: entry.active
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                        LabelText {
                                            text: entry.modelData.busy && !entry.modelData.waiting ? "运行中" : entry.modelData.updated
                                            size: 11
                                            color: entry.active ? T.accent : T.soft
                                            Layout.rightMargin: 9
                                        }
                                    }
                                    onClicked: side.choose(modelData.id)
                                }
                            }
                        }
                    }
                }
            }
            LabelText {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 24
                visible: tree.implicitHeight === 0 && !!finder.text
                text: "没有匹配的会话"
                color: T.muted
                size: 13
            }
        }
        ActionButton {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            Layout.topMargin: 8
            Layout.bottomMargin: 12
            text: "打开本地项目"
            variant: "outline"
            glyph: "folder-plus"
            onClicked: side.window.openFolder()
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: T.line }
        RowLayout {
            Layout.preferredHeight: 60
            spacing: 3
            ActionButton {
                text: "设置"; glyph: "settings"; tone: T.muted
                onClicked: side.window.settings()
            }
            Item { Layout.fillWidth: true }
            ActionButton { glyph: "keyboard"; tip: "键盘快捷键"; onClicked: side.window.shortcuts() }
        }
    }
}
