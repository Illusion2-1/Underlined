pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: button
    required property string glyph
    property bool primary: false
    property bool labeled: false
    property bool raised: false
    property string trailing: ""
    property color ink: primary ? "white" : raised || checked ? "#5149dd" : "#374460"
    property color fill: primary ? "#5149dd" : raised ? "white" : checked ? "#ecebff" : "transparent"
    property int iconSize: 22
    readonly property bool iconOnly: !labeled
    readonly property int glyphSpace: glyph ? iconSize + 8 : 0
    implicitWidth: iconOnly ? 48 : Math.max(48, label.implicitWidth + glyphSpace + (trailing ? 24 : 0) + leftPadding + rightPadding)
    implicitHeight: 48
    font.pixelSize: 15
    leftPadding: iconOnly ? 0 : 14
    rightPadding: leftPadding
    opacity: enabled ? 1 : 0.45
    Accessible.name: text
    // Consume a long press so lifting a finger after reading a hint cannot clear or submit.
    onPressAndHold: ToolTip.show(text, 1500)
    background: Rectangle {
        radius: button.iconOnly ? width / 2 : 15
        color: button.down ? (button.primary ? "#3932b4" : "#e3e5f8") : button.fill
        border.color: button.visualFocus ? "#8e8aed" : button.raised ? "#e1e5ef" : "transparent"
        Behavior on color { ColorAnimation { duration: 85 } }
    }
    contentItem: Item {
        Row {
            anchors.verticalCenter: parent.verticalCenter
            x: button.trailing ? 0 : (parent.width - width) / 2
            spacing: 8
            MobileIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!button.glyph
                name: button.glyph; size: button.iconSize; color: button.ink
            }
            Text {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                visible: button.labeled
                width: Math.max(0, Math.min(implicitWidth, button.availableWidth - button.glyphSpace - (button.trailing ? 24 : 0)))
                text: button.text; color: button.ink
                textFormat: Text.PlainText; elide: Text.ElideRight
                font.pixelSize: button.font.pixelSize; font.weight: Font.DemiBold
                fontSizeMode: button.trailing ? Text.FixedSize : Text.HorizontalFit
                minimumPixelSize: 13
                wrapMode: button.trailing ? Text.WordWrap : Text.NoWrap
                maximumLineCount: button.trailing ? 2 : 1
            }
        }
        MobileIcon {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            visible: !!button.trailing; name: button.trailing; size: 16; color: "#76829d"
        }
    }
}
