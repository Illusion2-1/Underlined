pragma ComponentBehavior: Bound
import QtQuick

Image {
    id: preview
    fillMode: Image.PreserveAspectFit
    cache: false
    property rect area: Qt.rect(0, 0, 1, 1)
    readonly property bool cropped: area.width < 1 || area.height < 1
    function reset() { area = Qt.rect(0, 0, 1, 1) }
    onSourceChanged: reset()

    // Track the painted pixels, excluding letterboxing. Persist fractions on rotation.
    Item {
        id: pixels
        width: preview.paintedWidth
        height: preview.paintedHeight
        anchors.centerIn: parent
        visible: preview.status === Image.Ready
        clip: true
        Rectangle {
            id: box
            x: preview.area.x * pixels.width
            y: preview.area.y * pixels.height
            width: preview.area.width * pixels.width
            height: preview.area.height * pixels.height
            color: "transparent"
            border.color: "#47e4bc"
            border.width: preview.cropped ? 2 : 0
        }
        Rectangle { width: pixels.width; height: box.y; color: "#88061228" }
        Rectangle { y: box.y + box.height; width: pixels.width; height: pixels.height - y; color: "#88061228" }
        Rectangle { y: box.y; width: box.x; height: box.height; color: "#88061228" }
        Rectangle { x: box.x + box.width; y: box.y; width: pixels.width - x; height: box.height; color: "#88061228" }
        MouseArea {
            anchors.fill: parent
            property point origin
            property rect previous
            function updateArea(x: real, y: real) {
                const right = Math.max(0, Math.min(x, width))
                const bottom = Math.max(0, Math.min(y, height))
                preview.area = Qt.rect(Math.min(origin.x, right) / width, Math.min(origin.y, bottom) / height,
                                       Math.abs(right - origin.x) / width, Math.abs(bottom - origin.y) / height)
            }
            onPressed: event => {
                previous = preview.area
                origin = Qt.point(event.x, event.y)
            }
            onPositionChanged: event => updateArea(event.x, event.y)
            onReleased: event => {
                updateArea(event.x, event.y)
                if (box.width < 5 || box.height < 5)
                    preview.area = previous
            }
            onCanceled: preview.area = previous
        }
    }
}
