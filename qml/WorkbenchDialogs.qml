pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: dialog
    objectName: "controls"
    required property var window
    readonly property var desk: window.desk
    property string page
    property bool writable: false
    readonly property bool config: page === "会话设置"
    readonly property bool session: page === "会话选项"
    readonly property bool agents: page === "选择智能体"
    readonly property bool shortcuts: page === "键盘快捷键"
    function openSettings() {
        page = "会话设置"
        writable = dialog.desk.current.writable
        path.text = dialog.desk.executable
        modelId.text = dialog.desk.current.model
        open()
    }
    function openSession() {
        page = "会话选项"
        title.text = dialog.desk.current.title
        open()
        title.forceActiveFocus()
        title.selectAll()
    }
    function openShortcuts() { page = "键盘快捷键"; open() }
    function openAgents() { page = "选择智能体"; open() }
    function save() {
        if (session)
            dialog.desk.rename(title.text)
        if (config) {
            dialog.desk.executable = path.text
            if (!dialog.desk.current.demo)
                dialog.desk.configure(modelId.text, writable)
        }
        close()
    }
    anchors.centerIn: Overlay.overlay
    width: 470
    modal: true
    focus: true
    padding: 23
    Shortcut { sequence: "Escape"; enabled: dialog.visible; onActivated: dialog.close() }
    Overlay.modal: Rectangle { color: "#510f1427" }
    background: Rectangle { radius: 17; color: "white"; border.color: T.line }
    contentItem: ColumnLayout {
        spacing: 15
        RowLayout {
            Layout.fillWidth: true
            LabelText { text: dialog.page; size: 18; strong: true; Layout.fillWidth: true }
            ActionButton { glyph: "x"; tip: "关闭"; onClicked: dialog.close() }
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: dialog.session
            spacing: 9
            LabelText { text: "会话名称"; color: T.muted; size: 13 }
            Field {
                id: title; Layout.fillWidth: true
                maximumLength: 96; Accessible.name: "会话名称"
                onAccepted: if (text.trim()) dialog.save()
            }
            LabelText { text: dialog.desk.current.path; color: T.soft; size: 12; Layout.fillWidth: true; elide: Text.ElideMiddle }
            ActionButton {
                glyph: "sliders-horizontal"; text: "模型和权限设置"; tone: T.active
                onClicked: dialog.openSettings()
            }
        }
        ColumnLayout {
            visible: dialog.config
            Layout.fillWidth: true
            spacing: 10
            LabelText {
                Layout.fillWidth: true; wrapMode: Text.Wrap
                text: dialog.desk.current.demo ? "演示项目使用预设回复。打开本地项目后，消息会交给已登录的 Codex CLI 处理。" : "当前项目   " + dialog.desk.current.path
                color: T.muted; size: 13
            }
            LabelText { text: "Codex 可执行文件"; size: 13; strong: true; Layout.topMargin: 5 }
            Field {
                id: path; objectName: "codexPath"
                Layout.fillWidth: true; placeholderText: "留空时从 PATH 查找 codex"
                Accessible.name: "Codex 可执行文件"
            }
            ColumnLayout {
                visible: !dialog.desk.current.demo; enabled: !dialog.desk.current.busy
                spacing: 10
                LabelText { text: "模型 ID"; size: 13; strong: true }
                Field {
                    id: modelId; Layout.fillWidth: true
                    placeholderText: "留空时使用 Codex 的默认模型"
                    Accessible.name: "模型 ID"
                }
                LabelText { text: "会话权限"; size: 13; strong: true }
                RowLayout {
                    Layout.fillWidth: true
                    ActionButton {
                        Layout.fillWidth: true
                        text: "只读"; glyph: "lock"
                        variant: dialog.writable ? "outline" : "tinted"
                        onClicked: dialog.writable = false
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        text: "项目可写"; glyph: "file-pen"
                        variant: dialog.writable ? "tinted" : "outline"
                        onClicked: dialog.writable = true
                    }
                }
                LabelText {
                    text: "Codex 在沙箱内操作，超出权限的请求需单独审批。"
                    color: T.muted; size: 12
                }
            }
        }
        ColumnLayout {
            visible: dialog.agents
            Layout.fillWidth: true
            spacing: 9
            LabelText {
                text: dialog.desk.current.demo ? "在此演示项目中新建会话，不会启动外部进程。" : "在当前项目中新建 Codex 会话。Pi 和 ACP 暂仅支持演示。"
                size: 13; color: T.muted; Layout.fillWidth: true; wrapMode: Text.Wrap
            }
            Repeater {
                model: ["Codex", "Pi", "ACP"]
                delegate: ActionButton {
                    required property string modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: 43
                    text: modelData
                    glyph: "bot"
                    variant: "outline"
                    enabled: dialog.desk.current.demo || modelData === "Codex"
                    onClicked: { dialog.close(); dialog.desk.newSession(dialog.desk.current.project, modelData) }
                }
            }
        }
        ColumnLayout {
            visible: dialog.shortcuts
            spacing: 14
            Repeater {
                model: [["新建会话", T.ctrl + " N"], ["打开本地项目", T.ctrl + " O"], ["搜索会话", T.ctrl + " K"],
                        ["聚焦输入框", T.ctrl + " L"], ["切换侧栏", T.ctrl + " B"], ["切换文件变更", T.ctrl + " Shift D"],
                        ["会话设置", T.ctrl + " ,"], ["发送消息", "Enter"], ["换行", "Shift Enter"], ["退出展开或停止生成", "Esc"]]
                delegate: RowLayout {
                    id: shortcut
                    required property var modelData
                    Layout.fillWidth: true
                    LabelText { text: shortcut.modelData[0]; color: T.body; Layout.fillWidth: true; size: 13 }
                    LabelText { text: shortcut.modelData[1]; color: T.active; strong: true; size: 13 }
                }
            }
        }
        RowLayout {
            visible: dialog.config || dialog.session
            Layout.topMargin: 7
            ActionButton {
                visible: dialog.desk.current.demo && dialog.config
                text: "打开本地项目"; glyph: "folder-open"; tone: T.active
                onClicked: { dialog.save(); dialog.window.openFolder() }
            }
            Item { Layout.fillWidth: true }
            ActionButton { text: "取消"; onClicked: dialog.close() }
            ActionButton {
                objectName: "saveSettings"
                text: "保存"; variant: "primary"; implicitWidth: 78
                enabled: !dialog.session || !!title.text.trim()
                onClicked: dialog.save()
            }
        }
    }
}
