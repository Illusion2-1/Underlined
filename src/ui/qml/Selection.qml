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
    component Hint: Rectangle {
        property alias text: message.text
        implicitWidth: message.implicitWidth + 44; implicitHeight: 44
        color: DesktopStyle.night
        Rectangle { width: parent.width; height: 3; color: DesktopStyle.mark }
        Text {
            id: message
            anchors.centerIn: parent
            color: DesktopStyle.paper; font.pixelSize: DesktopStyle.field
        }
    }
    Window {
        id: hint
        transientParent: null
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint |
               Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
        color: "transparent"
        width: nativeHint.width; height: nativeHint.height
        Hint { id: nativeHint; text: qsTrId("selection.native") }
    }
    onClosing: controller.dismiss()
    Shortcut { sequence: "Esc"; enabled: overlay.visible; onActivated: overlay.controller.dismiss() }

    Rectangle {
        anchors.fill: parent
        color: overlay.ocr ? "#55152238" : "#18152238"
        visible: !overlay.dragging || !overlay.ocr
    }
    Hint {
        visible: !overlay.dragging
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 38 }
        text: overlay.ocr ? qsTrId("selection.ocr") : qsTrId("selection.text")
    }
    Rectangle {
        visible: overlay.dragging && !overlay.ocr
        x: Math.min(overlay.start.x, overlay.end.x)
        y: Math.min(overlay.start.y, overlay.end.y) - 10
        width: Math.max(2, Math.abs(overlay.end.x - overlay.start.x))
        height: Math.abs(overlay.end.y - overlay.start.y) + 20
        color: "#667df3d1"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 3; color: DesktopStyle.line }
    }
    Rectangle {
        visible: overlay.dragging && overlay.ocr
        x: Math.min(overlay.start.x, overlay.end.x); y: Math.min(overlay.start.y, overlay.end.y)
        width: Math.abs(overlay.start.x - overlay.end.x); height: Math.abs(overlay.start.y - overlay.end.y)
        border.color: "#997df3d1"; color: "#1f7df3d1"
        PanelControls.Corners { anchors.fill: parent; arm: 16; color: DesktopStyle.mark }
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
