pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Window {
    id: popup
    objectName: "popup"
    required property Controller controller
    required property var desktop
    transientParent: null
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    readonly property resultModel answer: controller.result
    readonly property bool dictionary: answer.dictionary
    readonly property bool switchable: answer.switchable
    readonly property bool error: answer.error
    readonly property bool retryable: answer.retryable
    readonly property bool preview: answer.preview
    property bool moved: false
    property size manualSize: Qt.size(0, 0)
    readonly property size minimum: Qt.size(280, Math.max(128, 96 + result.progressHeight + (preview ? 32 : 0)))
    readonly property size preferred: Qt.size(manualSize.width || 374,
        Math.max(minimum.height, manualSize.height || 96 + Math.min(310, Math.ceil(result.implicitHeight))))
    property rect frame: Qt.rect(0, 0, 374, 128)
    function place(dx = 0, dy = 0, edges = 0) {
        frame = desktop.place(popup, preferred, minimum, moved, Qt.point(dx, dy), edges)
    }
    onPreferredChanged: {
        if (visible && (frame.width !== preferred.width || frame.height !== preferred.height))
            place()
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
        }
    }
    onAnswerChanged: {
        if (answer.active && !visible)
            place()
    }
    Rectangle {
        id: card
        x: popup.frame.x; y: popup.frame.y
        width: popup.frame.width; height: popup.frame.height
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
                x: 16; y: 16; width: parent.width - 24; height: 22
                elide: Text.ElideRight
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
                visible: popup.answer.complete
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
            // Align the painted viewport, including the Wayland card offset.
            x: Math.round((card.x + 17) * deviceScale) / deviceScale - card.x
            y: Math.round((card.y + 48) * deviceScale) / deviceScale - card.y
            width: parent.width - 34
            height: parent.height - 96
        }
        Text {
            x: 17; y: parent.height - 32; color: "#6b758e"; font.pixelSize: 12
            width: parent.width - 48; elide: Text.ElideRight
            text: popup.switchable ? (popup.dictionary ? qsTrId("result.back") : qsTrId("result.more")) : qsTrId("result.close")
        }
        TapHandler {
            acceptedButtons: Qt.RightButton
            enabled: popup.switchable
            onTapped: popup.controller.toggle()
        }
        component ResizeHandle: MouseArea {
            required property int edges
            readonly property bool horizontal: !!(edges & (Qt.LeftEdge | Qt.RightEdge))
            readonly property bool vertical: !!(edges & (Qt.TopEdge | Qt.BottomEdge))
            property point grabPoint
            width: horizontal ? (vertical ? 18 : 6) : card.width
            height: vertical ? (horizontal ? 18 : 6) : card.height
            x: edges & Qt.RightEdge ? card.width - width : 0
            y: edges & Qt.BottomEdge ? card.height - height : 0
            cursorShape: !horizontal ? Qt.SizeVerCursor : !vertical ? Qt.SizeHorCursor
                         : edges === (Qt.TopEdge | Qt.LeftEdge) || edges === (Qt.BottomEdge | Qt.RightEdge)
                           ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
            onPressed: mouse => grabPoint = Qt.point(mouse.x, mouse.y)
            onPositionChanged: mouse => {
                if (!pressed)
                    return
                popup.moved = true
                if (!popup.manualSize.width)
                    popup.manualSize = Qt.size(card.width, card.height)
                popup.place(mouse.x - grabPoint.x, mouse.y - grabPoint.y, edges)
                popup.manualSize = Qt.size(card.width, card.height)
            }
            onDoubleClicked: popup.manualSize = Qt.size(0, 0)
        }
        ResizeHandle { edges: Qt.LeftEdge }
        ResizeHandle { edges: Qt.RightEdge }
        ResizeHandle { edges: Qt.TopEdge }
        ResizeHandle { edges: Qt.BottomEdge }
        ResizeHandle { edges: Qt.TopEdge | Qt.LeftEdge }
        ResizeHandle { edges: Qt.TopEdge | Qt.RightEdge }
        ResizeHandle { edges: Qt.BottomEdge | Qt.LeftEdge }
        ResizeHandle {
            edges: Qt.BottomEdge | Qt.RightEdge
            Rectangle { x: 0; y: 4; width: 12; height: 2; radius: 1; rotation: -45; color: "#abb3cb" }
            Rectangle { x: 6; y: 8; width: 7; height: 2; radius: 1; rotation: -45; color: "#abb3cb" }
        }
    }
}
