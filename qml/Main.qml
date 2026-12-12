import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: root
    required property var desk
    title: "Relay  ·  " + root.desk.current.title
    width: Math.max(minimumWidth, Math.min(1400, Screen.desktopAvailableWidth - 65))
    height: Math.max(minimumHeight, Math.min(900, Screen.desktopAvailableHeight - 85))
    minimumWidth: 760
    minimumHeight: 555
    visible: true
    color: "white"
    property bool narrow: width < 955
    property bool sideOpen: !narrow
    property bool compact: width - (sideOpen && !narrow ? side.width : 0) < 872
    property bool reviewOpen: !compact
    property bool expanded: false
    property int additions: review.additions
    property int removals: review.removals
    readonly property real reviewWidth: compact ? Math.min(500, workspace.width * 0.78)
                                                : Math.max(362, Math.min(514, workspace.width * 0.36))
    readonly property bool shortHeight: height < 800
    readonly property int headerHeight: shortHeight ? 55 : 63
    readonly property bool shortcutsActive: !dialogs.visible && !picker.visible
    function hideReview() { reviewOpen = false; expanded = false }
    function toggleReview() {
        if (reviewOpen)
            hideReview()
        else {
            reviewOpen = true
            if (narrow)
                sideOpen = false
        }
    }
    function settings() { dialogs.openSettings() }
    function shortcuts() { dialogs.openShortcuts() }
    function agents() { dialogs.openAgents() }
    function openFolder() { picker.open() }
    function showSearch() {
        sideOpen = true
        Qt.callLater(side.searchFocus)
    }
    onNarrowChanged: sideOpen = !narrow
    onCompactChanged: reviewOpen = !compact
    onReviewOpenChanged: if (!reviewOpen) expanded = false

    FolderDialog {
        id: picker
        objectName: "folderPicker"
        title: "打开本地项目"
        options: FolderDialog.DontUseNativeDialog
        onAccepted: {
            root.desk.openProject(selectedFolder)
            if (root.narrow)
                root.sideOpen = false
            root.hideReview()
        }
    }
    Shortcut { enabled: root.shortcutsActive; sequence: "Ctrl+K"; onActivated: root.showSearch() }
    Shortcut { enabled: root.shortcutsActive; sequences: [StandardKey.New]; onActivated: side.add(root.desk.current.project) }
    Shortcut { enabled: root.shortcutsActive; sequences: [StandardKey.Open]; onActivated: root.openFolder() }
    Shortcut { enabled: root.shortcutsActive; sequence: "Ctrl+B"; onActivated: root.sideOpen = !root.sideOpen }
    Shortcut { enabled: root.shortcutsActive; sequence: "Ctrl+Shift+D"; onActivated: root.toggleReview() }
    Shortcut { enabled: root.shortcutsActive; sequence: "Ctrl+L"; onActivated: chat.focusEditor() }
    Shortcut { enabled: root.shortcutsActive; sequence: "Ctrl+,"; onActivated: root.settings() }
    Shortcut {
        enabled: root.shortcutsActive
        sequence: "Escape"
        onActivated: {
            if (root.expanded)
                root.expanded = false
            else if (root.sideOpen && root.narrow)
                root.sideOpen = false
            else if (root.reviewOpen && root.compact)
                root.hideReview()
            else if (root.desk.current.busy)
                root.desk.stop()
        }
    }
    Item {
        id: workspace
        anchors.fill: parent
        anchors.leftMargin: root.sideOpen && !root.narrow ? side.width : 0
        RowLayout {
            id: toolbar
            width: parent.width
            height: root.headerHeight
            spacing: 10
            Item { implicitWidth: root.sideOpen ? 15 : 7 }
            ActionButton {
                visible: !root.sideOpen
                glyph: "panel-left"; tip: "展开侧栏  " + T.ctrl + "+B"
                onClicked: root.sideOpen = true
            }
            Glyph { name: "folder"; size: 17 }
            LabelText { text: root.desk.current.name; size: 14; color: T.muted; Layout.maximumWidth: 154; elide: Text.ElideMiddle }
            Glyph { name: "chevron-right"; size: 15; color: "#a5aaba" }
            LabelText {
                text: root.desk.current.title; size: 16; strong: true
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            ActionButton {
                id: mode
                glyph: root.desk.current.demo ? "flask-conical" : "hard-drive"
                text: root.desk.current.demo ? "演示模式" : "本地模式"
                fill: root.desk.current.demo ? T.light : "#edf9f2"
                tone: root.desk.current.demo ? T.accent : T.green
                radius: 15; size: 12; iconSize: 14; implicitHeight: 29
                onClicked: root.settings()
            }
            Rectangle { implicitWidth: 1; implicitHeight: 20; color: T.line; Layout.leftMargin: 4 }
            ActionButton {
                objectName: "toggleReview"
                glyph: "panel-right"
                variant: root.reviewOpen ? "tinted" : "ghost"
                tip: "文件变更  " + T.ctrl + "+Shift+D"
                iconSize: 18
                onClicked: root.toggleReview()
            }
            ActionButton {
                glyph: "ellipsis"; tip: "会话选项"; iconSize: 19
                onClicked: dialogs.openSession()
            }
            Item { implicitWidth: 9 }
        }
        Rectangle { width: parent.width; height: 1; y: root.headerHeight - 1; color: T.line }
        Chat {
            id: chat
            window: root
            anchors.fill: parent
            anchors.topMargin: root.headerHeight
            anchors.rightMargin: !root.compact && root.reviewOpen ? root.reviewWidth : 0
            visible: !root.expanded
        }
        Rectangle {
            anchors.fill: chat
            color: "#300e1231"
            visible: root.compact && root.reviewOpen && !root.expanded
            MouseArea { anchors.fill: parent; onClicked: root.hideReview() }
        }
        ReviewPane {
            id: review
            window: root
            anchors.top: toolbar.bottom
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            width: root.expanded ? parent.width : root.reviewWidth
            visible: root.reviewOpen
        }
    }
    Rectangle {
        anchors.fill: parent
        visible: root.sideOpen && root.narrow
        color: "#300e1231"
        MouseArea { anchors.fill: parent; onClicked: root.sideOpen = false }
    }
    Sidebar {
        id: side
        objectName: "sidebar"
        window: root
        visible: root.sideOpen
        width: root.width >= 1160 ? 252 : 231
        height: parent.height
    }
    WorkbenchDialogs { id: dialogs; window: root }
    Connections {
        target: root.desk
        function onNotice(text) { noticeText.text = text; toast.open(); dismiss.restart() }
    }
    Popup {
        id: toast
        x: Math.round((parent.width - width) / 2); y: 75
        padding: 13
        background: Rectangle { radius: 10; color: "#293044" }
        contentItem: LabelText { id: noticeText; color: "white"; size: 13 }
        Timer { id: dismiss; interval: 1800; onTriggered: toast.close() }
    }
}
