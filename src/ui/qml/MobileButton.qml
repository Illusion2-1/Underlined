pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: button
    required property string glyph
    property bool primary: false
    property bool labeled: false
    property bool tonal: false
    property color ink: primary ? MobileStyle.paper : labeled ? MobileStyle.accent : MobileStyle.ink
    property int iconSize: 24
    readonly property int glyphSpace: glyph ? iconSize + 8 : 0
    implicitWidth: labeled ? Math.max(48, label.implicitWidth + glyphSpace + leftPadding + rightPadding) : 48
    implicitHeight: 48
    horizontalPadding: !labeled ? 0 : primary ? 20 : 12
    Accessible.name: text
    // Consume a long press so lifting a finger after reading a hint cannot clear or submit.
    onPressAndHold: ToolTip.show(text, 1500)
    background: Rectangle {
        radius: height / 2
        color: button.primary ? (!button.enabled ? MobileStyle.disabled : button.down ? MobileStyle.accentDown : MobileStyle.accent)
             : button.tonal ? MobileStyle.paper : "transparent"
        border.width: button.visualFocus ? 2 : 0
        border.color: MobileStyle.accent
        Rectangle {
            visible: button.down && !button.primary
            anchors.fill: parent; radius: height / 2; color: MobileStyle.pressed
        }
    }
    contentItem: Item {
        Row {
            anchors.centerIn: parent
            spacing: 8
            MobileIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!button.glyph
                name: button.glyph; size: button.iconSize; color: button.enabled ? button.ink : MobileStyle.faint
            }
            Text {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                visible: button.labeled
                width: Math.max(0, Math.min(implicitWidth, button.availableWidth - button.glyphSpace))
                text: button.text; color: button.enabled ? button.ink : MobileStyle.faint
                textFormat: Text.PlainText; elide: Text.ElideRight
                font.pixelSize: MobileStyle.body; font.weight: Font.DemiBold
            }
        }
    }
}
