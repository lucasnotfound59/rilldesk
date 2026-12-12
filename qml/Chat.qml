pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: chat
    required property var window
    readonly property var desk: window.desk
    readonly property int gutter: Math.max(width > 600 ? 36 : 22, (width - 800) / 2)
    function focusEditor() { composer.focusEditor() }
    function queueEnd() {
        if (thread.follow)
            Qt.callLater(thread.end)
    }
    Connections {
        target: chat.desk.messages
        function onTailChanged() { chat.queueEnd() }
    }
    Connections {
        target: chat.desk
        function onSelected() { thread.follow = true; chat.queueEnd() }
        function onCurrentChanged() { chat.queueEnd() }
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ListView {
                id: thread
                objectName: "conversation"
                property bool follow: true
                function end() {
                    if (follow) {
                        forceLayout()
                        positionViewAtEnd()
                    }
                }
                anchors.fill: parent
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: chat.desk.messages
                spacing: 0
                cacheBuffer: 900
                ScrollBar.vertical: ScrollBar {
                    width: 8
                    onPressedChanged: thread.follow = !pressed && thread.atYEnd
                }
                onContentHeightChanged: chat.queueEnd()
                onHeightChanged: chat.queueEnd()
                onMovementStarted: follow = false
                onMovementEnded: follow = atYEnd
                header: Item {
                    width: thread.width
                    height: chat.desk.messages.hasEarlier ? 68 : chat.window.shortHeight ? 16 : 28
                    ActionButton {
                        anchors.centerIn: parent
                        visible: chat.desk.messages.hasEarlier
                        text: "加载更早的消息"
                        onClicked: {
                            thread.follow = false
                            const prior = chat.desk.messages.earlier()
                            thread.positionViewAtIndex(prior, ListView.Beginning)
                        }
                    }
                }
                delegate: MessageItem {
                    window: chat.window
                    width: thread.width
                    margin: chat.gutter
                }
                footer: Item {
                    width: thread.width
                    height: chat.desk.current.waiting ? request.implicitHeight + (chat.window.shortHeight ? 16 : 28) : chat.desk.current.busy ? 53 : 17
                    ApprovalCard {
                        id: request
                        desk: chat.desk
                        condensed: chat.window.shortHeight
                        objectName: "approvalCard"
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: chat.window.shortHeight ? 3 : 9
                        width: thread.width - 2 * chat.gutter
                        visible: chat.desk.current.waiting
                    }
                    Row {
                        x: chat.gutter; y: 9; spacing: 10
                        visible: chat.desk.current.busy && !chat.desk.current.waiting
                        Glyph {
                            id: generating
                            name: "loader"; color: T.accent; size: 16
                            anchors.verticalCenter: parent.verticalCenter
                            RotationAnimator on rotation { running: generating.visible; from: 0; to: 360; duration: 1350; loops: Animation.Infinite }
                        }
                        LabelText { text: chat.desk.current.stopping ? "正在停止…" : chat.desk.current.agent + " 正在处理…"; color: T.muted; size: 13 }
                    }
                }
            }
            ActionButton {
                visible: !thread.follow && !thread.atYEnd
                anchors.bottom: parent.bottom; anchors.bottomMargin: 9
                anchors.horizontalCenter: parent.horizontalCenter
                glyph: "arrow-down"; variant: "outline"; radius: 17
                tip: "回到最新消息"
                onClicked: { thread.follow = true; thread.end() }
            }
            Column {
                width: parent.width - 2 * chat.gutter
                anchors.centerIn: parent
                visible: !thread.count
                spacing: 14
                Image { width: 48; height: 48; source: "qrc:/assets/relay.svg"; sourceSize: Qt.size(96,96); anchors.horizontalCenter: parent.horizontalCenter }
                LabelText {
                    width: parent.width
                    text: "在 " + chat.desk.current.name + " 中开始"
                    size: 22; strong: true
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideMiddle
                }
                LabelText {
                    width: parent.width
                    text: chat.desk.current.demo ? "离线演示 · 选择示例任务，或打开本地项目使用 Codex。" : chat.desk.current.path
                    color: T.muted; size: 13
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideMiddle
                }
                Row {
                    visible: chat.desk.current.demo
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10
                    ActionButton { glyph: "code"; text: "查看代码"; variant: "outline"; onClicked: chat.desk.send("查看代码") }
                    ActionButton { glyph: "terminal"; text: "运行测试"; variant: "outline"; onClicked: chat.desk.send("运行测试") }
                }
            }
        }
        Composer {
            id: composer
            window: chat.window
            Layout.fillWidth: true
            Layout.leftMargin: chat.gutter
            Layout.rightMargin: chat.gutter
            Layout.bottomMargin: chat.window.shortHeight ? 10 : 16
        }
    }
}
