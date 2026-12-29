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
        Rectangle {
            id: box
            z: 1
            x: preview.area.x * pixels.width
            y: preview.area.y * pixels.height
            width: preview.area.width * pixels.width
            height: preview.area.height * pixels.height
            color: "transparent"
            border.color: MobileStyle.paper
            border.width: preview.cropped ? 1 : 0
            Repeater {
                model: preview.cropped ? 4 : 0
                Item {
                    required property int index
                    x: index % 2 ? box.width + 3 - width : -3
                    y: index >= 2 ? box.height + 3 - height : -3
                    width: 22; height: 22
                    rotation: [0, 90, 270, 180][index]
                    Rectangle { width: 22; height: 3; color: MobileStyle.mark }
                    Rectangle { width: 3; height: 22; color: MobileStyle.mark }
                }
            }
        }
        component Shade: Rectangle { color: Qt.alpha(MobileStyle.canvas, 0.53) }
        Shade { width: pixels.width; height: box.y }
        Shade { y: box.y + box.height; width: pixels.width; height: pixels.height - y }
        Shade { y: box.y; width: box.x; height: box.height }
        Shade { x: box.x + box.width; y: box.y; width: pixels.width - x; height: box.height }
        MouseArea {
            anchors.fill: parent
            property bool moving
            property point start
            property point origin
            property rect previous
            function updateArea(x: real, y: real) {
                if (!width || !height || Math.abs(x - start.x) + Math.abs(y - start.y) <= 3)
                    return
                if (moving) {
                    const left = Math.min(1 - previous.width, Math.max(0, previous.x + (x - origin.x) / width))
                    const top = Math.min(1 - previous.height, Math.max(0, previous.y + (y - origin.y) / height))
                    preview.area = Qt.rect(left, top, previous.width, previous.height)
                    return
                }
                const right = Math.max(0, Math.min(x, width))
                const bottom = Math.max(0, Math.min(y, height))
                preview.area = Qt.rect(Math.min(origin.x, right) / width, Math.min(origin.y, bottom) / height,
                                       Math.abs(right - origin.x) / width, Math.abs(bottom - origin.y) / height)
            }
            onPressed: event => {
                previous = preview.area
                moving = false
                start = Qt.point(event.x, event.y)
                origin = start
                if (!preview.cropped)
                    return
                // Resize about the opposite corner. Reserve the center of small crops for moving.
                const right = box.x + box.width
                const bottom = box.y + box.height
                const leftSide = event.x <= box.x + box.width / 2
                const topSide = event.y <= box.y + box.height / 2
                const dx = Math.abs(event.x - (leftSide ? box.x : right))
                const dy = Math.abs(event.y - (topSide ? box.y : bottom))
                const inside = box.contains(box.mapFromItem(pixels, event.x, event.y))
                if (dx < 22 && dy < 22 && (!inside || dx < box.width / 3 && dy < box.height / 3))
                    origin = Qt.point(leftSide ? right : box.x, topSide ? bottom : box.y)
                else
                    moving = inside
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
