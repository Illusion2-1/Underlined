pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: paper
    default property alias content: surface.data
    property color color: MobileStyle.paper
    property bool stage: false
    clip: true
    onVisibleChanged: if (visible) reveal.restart()

    children: [
        Rectangle {
            radius: MobileStyle.radius
            y: paper.stage ? 0 : -radius
            width: paper.width; height: paper.height - y
            color: paper.color
        },
        Item {
            id: surface
            anchors.fill: parent
            transform: Translate { y: (1 - surface.opacity) * 8 }
            NumberAnimation on opacity {
                id: reveal
                from: 0; to: 1; duration: 180; easing.type: Easing.OutCubic
            }
        }
    ]
}
