import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Window {
    id: popup
    objectName: "popup"
    required property Controller controller
    transientParent: null
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    property var answer: null
    readonly property bool dictionary: !!answer?.dictionary
    readonly property bool switchable: !!answer?.switchable
    readonly property bool error: !!answer?.error
    readonly property bool retryable: !!answer?.retryable
    readonly property bool preview: !!answer?.preview
    property bool moved: false
    property point offset
    function place(dx = 0, dy = 0) {
        offset = controller.place(popup, Qt.size(card.width, card.height), moved, Qt.point(dx, dy))
    }
    onClosing: controller.dismiss()
    onActiveChanged: {
        if (visible && !active && controller.preferences.closeOnClickOutside)
            controller.dismiss()
    }
    Shortcut { sequence: "Esc"; enabled: popup.visible; onActivated: popup.controller.dismiss() }

    Connections {
        target: popup.controller
        function onHidden() {
            popup.hide()
            popup.moved = false
            popup.answer = null
        }
        function onResult(content, dictionary, error, switchable, entries, retryable, preview, progress, streamed) {
            popup.answer = { content, dictionary, error, switchable, entries, retryable, preview, progress, streamed }
            if (!popup.visible)
                popup.place()
        }
    }
    Rectangle {
        id: card
        onHeightChanged: {
            if (popup.visible)
                popup.place()
        }
        x: popup.offset.x; y: popup.offset.y
        width: 374; height: Math.ceil(result.height) + 96
        color: "#ffffff"; radius: 15; border.color: "#c7cce0"
        MouseArea {
            width: actions.x; height: 46
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            property point grabPoint
            property bool systemMove: false
            onPressed: mouse => {
                grabPoint = Qt.point(mouse.x, mouse.y)
                systemMove = popup.visibility !== Window.FullScreen && popup.startSystemMove()
                if (systemMove)
                    popup.moved = true
            }
            onPositionChanged: mouse => {
                if (pressed && !systemMove) {
                    popup.moved = true
                    popup.place(mouse.x - grabPoint.x, mouse.y - grabPoint.y)
                }
            }
            Text {
                x: 16; y: 16; height: 22
                verticalAlignment: Text.AlignVCenter
                text: popup.error ? qsTrId("result.error") : popup.preview ? qsTrId("result.preview")
                      : popup.dictionary ? qsTrId("result.dictionary") : qsTrId("result.translation")
                color: popup.error ? "#bd4f30" : "#5149dd"; font.pixelSize: 14; font.bold: true
            }
        }
        RowLayout {
            id: actions
            anchors { right: parent.right; top: parent.top; margins: 16 }
            height: 22
            AbstractButton {
                objectName: "copyResult"
                implicitWidth: 32; implicitHeight: 28
                visible: !popup.error && !popup.preview && popup.controller.status === qsTrId("status.done")
                contentItem: Text {
                    text: qsTrId("result.copy"); font.pixelSize: 12; color: "#69738a"
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: popup.controller.copy(result.plainText())
            }
            Button {
                visible: popup.error && !!popup.controller.chatgpt.limited &&
                         (popup.dictionary ? popup.controller.preferences.dictionaryChatGpt
                                           : popup.controller.preferences.translationChatGpt)
                text: qsTrId("chatgpt.manage")
                font.pixelSize: 12
                onClicked: popup.controller.manageChatGptUsage()
            }
            AbstractButton {
                id: retry
                objectName: "retry"
                visible: popup.retryable
                implicitWidth: 28; implicitHeight: 28
                text: qsTrId("result.retry")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: text
                background: Rectangle { radius: 7; color: retry.hovered ? "#eeedff" : "transparent" }
                contentItem: Text {
                    text: "↻"; font.pixelSize: 20; color: retry.down ? "#3930af" : "#5149dd"
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                onClicked: popup.controller.retry()
            }
            AbstractButton {
                implicitWidth: 22; implicitHeight: 28
                contentItem: Text {
                    text: "×"; font.pixelSize: 21; color: "#525f7d"
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                onClicked: popup.controller.dismiss()
            }
        }
        ResultBody {
            id: result
            answer: popup.answer
            x: 17; y: 48; width: parent.width - 34
            height: Math.min(310, Math.max(32, implicitHeight))
        }
        Text {
            x: 17; y: parent.height - 32; color: "#6b758e"; font.pixelSize: 12
            text: popup.switchable ? (popup.dictionary ? qsTrId("result.back") : qsTrId("result.more")) : qsTrId("result.close")
        }
        TapHandler {
            acceptedButtons: Qt.RightButton
            enabled: popup.switchable
            onTapped: popup.controller.toggle()
        }
    }
}
