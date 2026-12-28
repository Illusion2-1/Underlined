import QtQuick

Window {
    id: overlay
    objectName: "overlay"
    required property Controller controller
    required property var desktop
    transientParent: null
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    property bool ocr: false
    property bool dragging: false
    property point start
    property point end

    Connections {
        target: overlay.controller
        function onHidden() { hint.hide(); overlay.hide() }
    }
    Connections {
        target: overlay.desktop
        function onNativeHint() { overlay.desktop.showHint(hint) }
        function onSelectionEnded() { hint.hide() }
        function onSelecting(ocr) {
            overlay.ocr = ocr
            overlay.dragging = false
            overlay.desktop.showOverlay(overlay)
        }
    }
    Window {
        id: hint
        transientParent: null
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint |
               Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
        color: "transparent"
        width: message.implicitWidth + 44; height: 44
        Rectangle {
            anchors.fill: parent
            color: "#ef18233f"; radius: 14
            Text {
                id: message
                anchors.centerIn: parent
                text: qsTrId("selection.native")
                color: "white"; font.pixelSize: 15
            }
        }
    }
    onClosing: controller.dismiss()
    Shortcut { sequence: "Esc"; enabled: overlay.visible; onActivated: overlay.controller.dismiss() }

    Rectangle {
        anchors.fill: parent
        color: overlay.ocr ? "#55152238" : "#18152238"
        visible: !overlay.dragging || !overlay.ocr
    }
    Rectangle {
        visible: !overlay.dragging
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 38 }
        width: 342; height: 46; radius: 14; color: "#ef18233f"
        Text {
            anchors.centerIn: parent
            text: overlay.ocr ? qsTrId("selection.ocr") : qsTrId("selection.text")
            color: "white"; font.pixelSize: 15
        }
    }
    Rectangle {
        visible: overlay.dragging && !overlay.ocr
        x: Math.min(overlay.start.x, overlay.end.x)
        y: Math.min(overlay.start.y, overlay.end.y) - 10
        width: Math.max(2, Math.abs(overlay.end.x - overlay.start.x))
        height: Math.abs(overlay.end.y - overlay.start.y) + 20
        radius: 3; color: "#4f5388ff"
        border.color: "#945388ff"
    }
    Rectangle {
        visible: overlay.dragging && overlay.ocr
        x: Math.min(overlay.start.x, overlay.end.x); y: Math.min(overlay.start.y, overlay.end.y)
        width: Math.abs(overlay.start.x - overlay.end.x); height: Math.abs(overlay.start.y - overlay.end.y)
        border.width: 2; border.color: "#27dab2"; color: "#2227dab2"
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: overlay.ocr ? Qt.CrossCursor : Qt.IBeamCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        function point(x, y) {
            return Qt.point(Math.min(width - 1, Math.max(0, x)), Math.min(height - 1, Math.max(0, y)))
        }
        onPressed: mouse => {
            if (mouse.button === Qt.RightButton) {
                overlay.controller.dismiss()
                return
            }
            overlay.start = overlay.end = point(mouse.x, mouse.y)
            overlay.dragging = true
        }
        onPositionChanged: mouse => { if (overlay.dragging) overlay.end = point(mouse.x, mouse.y) }
        onReleased: mouse => {
            if (!overlay.dragging || mouse.button !== Qt.LeftButton)
                return
            overlay.dragging = false
            overlay.end = point(mouse.x, mouse.y)
            overlay.hide()
            overlay.desktop.select(overlay.start, overlay.end)
        }
        onCanceled: { if (overlay.dragging) overlay.controller.dismiss() }
    }
}
