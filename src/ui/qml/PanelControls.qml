import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

QtObject {
    component Mark: Item {
        id: mark
        property bool lined: true
        property bool filled: false
        property int weight: 2
        property color line: DesktopStyle.line
        property color fill: DesktopStyle.mark
        property int bleed: 3
        z: -1
        Rectangle {
            anchors.bottom: parent.bottom
            x: -mark.bleed; width: mark.width + mark.bleed * 2
            height: mark.filled ? mark.height : 0
            color: mark.fill
            Behavior on height { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        }
        Rectangle {
            anchors.bottom: parent.bottom
            x: -mark.bleed; width: mark.width + mark.bleed * 2
            height: mark.weight; color: mark.line; visible: mark.lined
        }
    }

    component Trace: Item {
        id: trace
        property real ratio: 1
        Behavior on ratio { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        property bool running: false
        property int weight: 3
        property color color: DesktopStyle.line
        property real phase: 0
        implicitHeight: weight
        NumberAnimation on phase {
            running: trace.running; from: 0; to: 2
            duration: 1500; loops: Animation.Infinite
        }
        Rectangle { anchors.fill: parent; color: DesktopStyle.rule }
        Rectangle {
            height: parent.height; color: trace.color
            x: trace.running ? trace.width * Math.max(0, trace.phase - 1) : 0
            width: trace.running ? trace.width * Math.min(1, trace.phase) - x : trace.width * trace.ratio
        }
    }

    component Action: AbstractButton {
        id: action
        property bool primary: false
        property bool danger: false
        property bool selected: false
        property bool tab: false
        hoverEnabled: true
        readonly property bool hot: hovered || visualFocus || down
        horizontalPadding: primary ? 14 : 0
        implicitHeight: Math.max(32, font.pixelSize + 12, primary ? 36 : 0)
        implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
        font.pixelSize: DesktopStyle.body; font.weight: Font.DemiBold
        contentItem: Text {
            id: word
            text: action.text; textFormat: Text.PlainText; elide: Text.ElideRight
            font: action.font
            color: !action.enabled ? DesktopStyle.faint : action.danger ? DesktopStyle.danger
                 : action.tab && !action.selected && !action.hot ? DesktopStyle.soft : DesktopStyle.ink
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
        background: Item {
            Mark {
                anchors.centerIn: parent
                bleed: action.primary ? 0 : 3
                width: action.primary ? parent.width : word.paintedWidth
                height: action.primary ? parent.height : action.font.pixelSize + 10
                filled: action.enabled && (action.primary || action.selected || (!action.tab && action.hot))
                lined: !action.tab || filled || action.hot
                weight: action.primary && action.hot ? 4 : 2
                line: !action.enabled ? DesktopStyle.rule : action.danger ? DesktopStyle.danger : DesktopStyle.line
                fill: action.danger ? DesktopStyle.dangerWash
                    : action.down ? Qt.darker(DesktopStyle.mark, 1.08) : DesktopStyle.mark
            }
            Rectangle {
                visible: action.visualFocus
                anchors.fill: parent; anchors.margins: -3
                color: "transparent"; border.width: 2; border.color: DesktopStyle.line
            }
        }
    }

    component Baseline: Item {
        id: baseline
        required property bool focused
        Rectangle {
            anchors.bottom: parent.bottom; width: parent.width
            height: baseline.focused ? 2 : 1
            color: baseline.focused ? DesktopStyle.line : DesktopStyle.hint
        }
    }
    component Field: TextField {
        id: field
        property bool mobile: false
        Layout.fillWidth: true
        implicitHeight: 36
        leftPadding: 0; selectByMouse: true
        font.pixelSize: DesktopStyle.field
        color: DesktopStyle.ink; placeholderTextColor: DesktopStyle.hint
        selectionColor: mobile ? palette.highlight : DesktopStyle.mark
        selectedTextColor: mobile ? palette.highlightedText : DesktopStyle.ink
        background: Baseline { visible: !field.mobile; focused: field.activeFocus }
    }

    component NumberField: SpinBox {
        id: spin
        implicitWidth: 144; implicitHeight: 36
        editable: true
        palette.text: DesktopStyle.ink; palette.highlight: DesktopStyle.mark; palette.highlightedText: DesktopStyle.ink
        font.pixelSize: DesktopStyle.field
        background: Baseline { focused: spin.activeFocus }
        up.indicator: Step { x: spin.width - width; text: "+" }
        down.indicator: Step { text: "−" }
    }
    component Step: Text {
        width: 36; height: parent.height
        color: DesktopStyle.line; font.pixelSize: DesktopStyle.prose
        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
    }

    component Bar: ScrollBar {
        id: bar
        property bool mobile: false
        visible: mobile ? policy !== ScrollBar.AlwaysOff : size < 1
        Component {
            id: thumb
            Rectangle {
                required property ScrollBar control
                implicitWidth: 3; implicitHeight: 3
                color: control.hovered || control.pressed ? DesktopStyle.ink : DesktopStyle.faint
            }
        }
        Component.onCompleted: {
            if (!mobile) {
                padding = 0
                contentItem = thumb.createObject(bar, {control: bar})
            }
        }
    }
    component Hanging: Popup {
        padding: 12
        margins: 8
        focus: true
        background: Rectangle {
            color: DesktopStyle.paper; border.color: DesktopStyle.edge
            Rectangle { width: parent.width; height: 3; color: DesktopStyle.line }
        }
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 100 } }
    }
    component Sheet: Hanging {
        parent: Overlay.overlay
        modal: true
        margins: 0
        width: Math.min(520, parent?.width || 520)
        height: Math.min(implicitHeight, (parent?.height || 580) - 24)
        x: Math.round(((parent?.width || 520) - width) / 2)
        padding: 32
        closePolicy: Popup.CloseOnEscape
        Overlay.modal: Rectangle { color: "#5215162a" }
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 160 }
            NumberAnimation { property: "y"; from: -24; to: 0; duration: 160; easing.type: Easing.OutCubic }
        }
    }

    component Options: ListView {
        required property ComboBox field
        clip: true
        model: field.delegateModel
        currentIndex: field.highlightedIndex
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: Bar {}
    }
    component Choice: ComboBox {
        id: choice
        property string heading
        property string label
        property int labelWidth: 0
        property int size: DesktopStyle.field
        property int weight: 2
        readonly property real lineY: (height + value.height) / 2 - weight
        readonly property real windowWidth: Window.width
        Accessible.name: heading
        hoverEnabled: true
        indicator: null
        padding: 0
        leftPadding: labelWidth || (label ? prefix.implicitWidth + Math.round(size * 0.4) : 0)
        implicitWidth: leftPadding + value.implicitWidth
        implicitHeight: Math.max(36, size * 1.4)
        font.pixelSize: size
        font.weight: Font.DemiBold
        verticalPadding: Math.max(0, Math.round((height - size * 1.28 - weight) / 2))
        contentItem: Text {
            id: value
            text: choice.displayText; textFormat: Text.PlainText
            font: choice.font; elide: Text.ElideRight
            fontSizeMode: Text.HorizontalFit; minimumPixelSize: Math.max(13, choice.size * 0.7)
            verticalAlignment: Text.AlignVCenter
            color: choice.enabled ? DesktopStyle.ink : DesktopStyle.faint
        }
        background: Item {
            Text {
                id: prefix
                anchors.verticalCenter: parent.verticalCenter
                width: choice.labelWidth ? choice.labelWidth - 12 : implicitWidth
                text: choice.label; textFormat: Text.PlainText; wrapMode: Text.Wrap
                font.pixelSize: choice.labelWidth ? 13 : choice.size
                font.weight: choice.size > DesktopStyle.prose ? Font.DemiBold : Font.Normal
                color: choice.size > DesktopStyle.prose ? DesktopStyle.hint : DesktopStyle.soft
            }
            Mark {
                x: choice.leftPadding; y: value.y; width: value.paintedWidth; height: value.height
                weight: choice.weight
                line: choice.enabled ? DesktopStyle.line : DesktopStyle.rule
                filled: choice.enabled && (choice.hovered || choice.visualFocus || choice.popup.visible)
            }
        }
        popup: Hanging {
            x: choice.leftPadding - padding
            y: choice.lineY
            width: Math.min(choice.windowWidth - margins * 2, Math.max(value.paintedWidth + padding * 2, 220))
            height: Math.min(320, choice.count * 34 + padding * 2)
            contentItem: Options { field: choice }
        }
        delegate: Option {
            required property int index
            readonly property ComboBox field: (ListView.view as Options)?.field ?? null
            width: ListView.view?.width || 0
            text: field?.textAt(index) || ""
            selected: index === field?.currentIndex
            highlighted: index === field?.highlightedIndex
        }
    }
    component Option: ItemDelegate {
        id: option
        property bool selected
        property string code
        hoverEnabled: true
        height: 34; padding: 0
        background: null
        contentItem: RowLayout {
            Text {
                Layout.fillWidth: true
                text: option.text; textFormat: Text.PlainText; elide: Text.ElideRight
                font.pixelSize: DesktopStyle.body; color: DesktopStyle.ink
                Mark {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.paintedWidth; height: 24
                    filled: option.selected
                    lined: option.hovered || option.highlighted || filled
                }
            }
            Text {
                visible: !!text
                text: option.code; color: DesktopStyle.soft; font.pixelSize: 11
            }
        }
    }

    component Blank: Rectangle {
        required property CheckBox control
        implicitWidth: 18; implicitHeight: 18
        y: Math.round((control.height - height) / 2)
        color: control.checked ? DesktopStyle.mark : control.hovered || control.visualFocus ? DesktopStyle.wash : DesktopStyle.ground
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 2; color: DesktopStyle.line }
        Text {
            anchors.centerIn: parent; visible: parent.control.checked
            text: "✓"; color: DesktopStyle.ink; font.pixelSize: DesktopStyle.body
        }
    }
    component Check: CheckBox {
        id: check
        padding: 0; spacing: 8
        implicitHeight: 32
        indicator: Blank { control: check }
        contentItem: Text {
            leftPadding: check.indicator.width + check.spacing
            verticalAlignment: Text.AlignVCenter
            text: check.text; color: DesktopStyle.ink; font.pixelSize: DesktopStyle.body
        }
    }

    component Corners: Item {
        property int arm: 10
        property int weight: 3
        property color color: DesktopStyle.line
        Repeater {
            model: 4
            delegate: Item {
                id: elbow
                required property int index
                readonly property Corners corners: parent as Corners
                width: corners.arm; height: width
                x: index === 1 || index === 2 ? corners.width - width : 0
                y: index >= 2 ? corners.height - height : 0
                rotation: index * 90
                Rectangle { width: elbow.corners.arm; height: elbow.corners.weight; color: elbow.corners.color }
                Rectangle { width: elbow.corners.weight; height: elbow.corners.arm; color: elbow.corners.color }
            }
        }
    }
}
