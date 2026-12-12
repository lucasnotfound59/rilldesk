import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

ColumnLayout {
    id: composer
    required property var window
    readonly property var desk: window.desk
    property bool switching: false
    spacing: 11
    function focusEditor() { editor.forceActiveFocus() }
    function restore() {
        switching = true
        editor.text = composer.desk.current.draft || ""
        editor.cursorPosition = editor.length
        switching = false
    }
    function submit() {
        if (editor.inputMethodComposing || !editor.text.trim() || composer.desk.current.busy)
            return
        if (composer.desk.current.waiting) {
            composer.desk.notice("请先处理审批请求")
            return
        }
        if (composer.desk.send(editor.text))
            editor.clear()
        editor.forceActiveFocus()
    }
    Component.onCompleted: restore()
    Connections {
        target: composer.desk
        function onSelected() { composer.restore(); composer.focusEditor() }
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: box.implicitHeight + 24
        border.color: editor.activeFocus ? "#998dec" : "#cfd3df"
        radius: 15
        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: 18
            color: "transparent"
            border.width: 3
            border.color: editor.activeFocus ? "#125d50dc" : "#06000022"
        }
        ColumnLayout {
            id: box
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8
            ScrollView {
                Layout.fillWidth: true
                Layout.leftMargin: 5
                Layout.rightMargin: 5
                Layout.preferredHeight: Math.max(composer.window.shortHeight ? 32 : 47, Math.min(135, editor.implicitHeight))
                contentWidth: availableWidth
                clip: true
                TextArea {
                    id: editor
                    objectName: "editor"
                    color: T.ink
                    font.family: T.sans
                    font.pixelSize: 15
                    padding: 0
                    topPadding: 2
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    textFormat: TextEdit.PlainText
                    selectionColor: T.tint
                    selectedTextColor: T.active
                    placeholderText: "发送消息给 " + composer.desk.current.agent + "…"
                    placeholderTextColor: T.soft
                    Accessible.name: "输入消息"
                    background: null
                    onTextChanged: if (!composer.switching) composer.desk.saveDraft(text)
                    Keys.onPressed: event => {
                        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !(event.modifiers & Qt.ShiftModifier) && !inputMethodComposing) {
                            event.accepted = true
                            composer.submit()
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 2
                ActionButton {
                    text: composer.desk.current.agent
                    tip: "选择智能体"
                    glyph: "bot"; iconSize: 17; bold: true
                    fill: T.surface
                    onClicked: composer.window.agents()
                }
                ActionButton {
                    visible: composer.width > 430
                    text: composer.desk.current.model ? (composer.desk.current.model.length > 12 ? composer.desk.current.model.slice(0, 11) + "…" : composer.desk.current.model) : (composer.desk.current.demo ? "演示模型" : "默认模型")
                    tip: composer.desk.current.model || "模型设置"
                    glyph: "chevron-down"; iconSize: 14
                    tone: T.muted
                    onClicked: composer.window.settings()
                }
                Item { Layout.fillWidth: true }
                ActionButton {
                    tip: "会话权限"
                    text: composer.desk.current.demo ? "模拟审批" : composer.desk.current.writable ? "项目可写" : "只读"
                    glyph: "shield-check"; iconSize: 15
                    tone: T.muted
                    size: 12
                    onClicked: composer.window.settings()
                }
                ActionButton {
                    objectName: "submit"
                    implicitHeight: 35; implicitWidth: 35
                    glyph: composer.desk.current.busy ? "square" : "arrow-up"
                    iconSize: composer.desk.current.busy ? 16 : 20
                    variant: "primary"; radius: 11
                    tip: composer.desk.current.busy ? "停止生成  Esc" : "发送  Enter"
                    enabled: composer.desk.current.busy ? !composer.desk.current.stopping : !!editor.text.trim() && !composer.desk.current.waiting
                    onClicked: composer.desk.current.busy ? composer.desk.stop() : composer.submit()
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 4
        Layout.rightMargin: 3
        spacing: 6
        Glyph { name: composer.desk.current.demo ? "flask-conical" : "hard-drive"; size: 13; color: T.soft }
        LabelText {
            Layout.fillWidth: true; elide: Text.ElideRight
            text: composer.desk.current.demo ? "离线演示 · 不会执行真实命令" : "本地项目 · " + composer.desk.current.path
            size: 11; color: T.muted
        }
        LabelText { text: "Enter 发送   Shift + Enter 换行"; size: 11; color: T.soft }
    }
}
