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
    readonly property size minimum: Qt.size(280, Math.max(112, 80 + result.progressHeight + (preview ? 32 : 0)))
    readonly property size preferred: Qt.size(manualSize.width || 374,
        Math.max(minimum.height, manualSize.height || 80 + Math.min(330, Math.ceil(result.implicitHeight))))
    property rect frame: Qt.rect(0, 0, 374, 112)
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
        color: DesktopStyle.paper; border.color: DesktopStyle.edge
        PanelControls.Trace {
            width: parent.width
            running: popup.answer.active && !popup.answer.complete && !popup.error
            color: popup.error ? DesktopStyle.danger : DesktopStyle.line
        }
        component MoveHandle: MouseArea {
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
        }
        MoveHandle { width: parent.width; height: 26 }
        component View: PanelControls.Action {
            required property bool dictionary
            visible: popup.switchable && (tab || popup.dictionary !== dictionary)
            Layout.maximumWidth: footer.viewWidth
            tab: footer.tabs; selected: tab && popup.dictionary === dictionary
            font.pixelSize: footer.wordSize
            text: dictionary ? qsTrId("result.dictionary") : qsTrId("result.translation")
            onClicked: if (!selected) popup.controller.toggle()
        }
        RowLayout {
            id: footer
            readonly property bool narrow: card.width < 324
            readonly property int wordSize: narrow && manage.visible && retry.visible ? 11 : 13
            function actionWidth(button: AbstractButton): int {
                return button.visible ? Math.max(button.Layout.minimumWidth, Math.ceil(button.implicitWidth)) + spacing : 0
            }
            readonly property real viewWidth: Math.max(0, width - closeButton.implicitWidth - 2 * spacing
                - actionWidth(copy) - actionWidth(manage) - actionWidth(retry))
            readonly property bool tabs: Math.ceil(translation.implicitWidth) + spacing
                                         + Math.ceil(definition.implicitWidth) <= viewWidth
            anchors {
                left: parent.left; leftMargin: narrow ? 12 : 20
                right: parent.right; rightMargin: 12; bottom: parent.bottom
            }
            spacing: narrow || manage.visible ? 8 : 12
            height: 44
            View { id: translation; objectName: "viewTranslation"; dictionary: false }
            View { id: definition; objectName: "viewDictionary"; dictionary: true }
            Text {
                visible: !popup.switchable
                Layout.maximumWidth: footer.viewWidth
                wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight
                text: popup.error ? qsTrId("result.error") : popup.preview ? qsTrId("result.preview")
                      : popup.dictionary ? qsTrId("result.dictionary") : qsTrId("result.translation")
                color: popup.error ? DesktopStyle.danger : DesktopStyle.soft
                font.pixelSize: footer.wordSize
            }
            MoveHandle { Layout.fillWidth: true; Layout.fillHeight: true }
            PanelControls.Action {
                id: copy
                objectName: "copyResult"
                visible: popup.answer.complete
                text: qsTrId("result.copy"); font.pixelSize: footer.wordSize
                onClicked: popup.controller.copy(result.plainText())
            }
            PanelControls.Action {
                id: manage
                visible: popup.error && !!popup.controller.chatgpt.limited &&
                         (popup.dictionary ? popup.controller.preferences.dictionaryChatGpt
                                           : popup.controller.preferences.translationChatGpt)
                text: qsTrId("chatgpt.manageUsage"); font.pixelSize: footer.wordSize
                onClicked: popup.controller.manageChatGptUsage()
            }
            PanelControls.Action {
                id: retry
                objectName: "retry"
                visible: popup.retryable
                Layout.minimumWidth: 28
                text: qsTrId("result.retry"); font.pixelSize: footer.wordSize
                onClicked: popup.controller.retry()
            }
            AbstractButton {
                id: closeButton
                implicitWidth: 28; implicitHeight: 28
                focusPolicy: Qt.StrongFocus
                Accessible.name: qsTrId("mobile.close")
                background: PanelControls.Mark { visible: closeButton.visualFocus }
                contentItem: Text {
                    text: "×"; font.pixelSize: 20; color: DesktopStyle.soft
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                onClicked: popup.controller.dismiss()
            }
        }
        ResultBody {
            id: result
            answer: popup.answer
            // Align the painted viewport, including the Wayland card offset.
            x: Math.round((card.x + 20) * deviceScale) / deviceScale - card.x
            y: Math.round((card.y + 26) * deviceScale) / deviceScale - card.y
            width: parent.width - 40
            height: parent.height - 80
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
            Rectangle { x: 5; y: 12; width: 9; height: 2; color: DesktopStyle.faint }
            Rectangle { x: 12; y: 5; width: 2; height: 9; color: DesktopStyle.faint }
        }
    }
}
