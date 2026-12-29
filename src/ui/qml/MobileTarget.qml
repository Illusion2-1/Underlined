pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

AbstractButton {
    id: link
    Layout.fillWidth: true
    Layout.preferredWidth: 1
    implicitHeight: 48
    implicitWidth: target.implicitWidth + leftPadding + rightPadding
    horizontalPadding: 12
    background: Rectangle { radius: 24; color: link.visualFocus ? MobileStyle.pressed : "transparent" }
    contentItem: Text {
        id: target
        text: link.text; textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        font.pixelSize: MobileStyle.body; font.weight: Font.Medium
        fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; elide: Text.ElideRight
        color: !link.enabled ? MobileStyle.faint : link.down ? MobileStyle.accent : MobileStyle.ink
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: target.baselineOffset + 5
            width: target.contentWidth; height: 3; radius: 1.5; color: MobileStyle.mark
        }
    }
}
