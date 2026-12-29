import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

QtObject {
    component Caption: Text {
        color: "#475571"; font.pixelSize: 13; font.weight: Font.Medium
    }
    component Hint: Text {
        property bool mobile: false
        Layout.fillWidth: true; wrapMode: Text.Wrap
        leftPadding: mobile ? MobileStyle.gutter : 0; rightPadding: leftPadding
        topPadding: mobile ? 8 : 0; bottomPadding: mobile ? 4 : 0
        color: mobile ? MobileStyle.soft : "#68738a"
        font.pixelSize: mobile ? MobileStyle.body : 12; lineHeight: 1.15
        textFormat: mobile ? Text.PlainText : Text.AutoText
        Rectangle {
            visible: parent.mobile
            z: -1; y: -1; width: parent.width; height: parent.height + 1
            color: MobileStyle.ground
        }
    }
    component Header: Hint {
        mobile: true
        topPadding: 22; bottomPadding: 8; font.weight: Font.DemiBold
    }
    component Divider: Rectangle {
        property bool mobile: false
        Layout.fillWidth: true
        Layout.topMargin: mobile ? -1 : 9; Layout.bottomMargin: mobile ? 0 : 9
        z: mobile ? 1 : 0
        implicitHeight: mobile ? 11 : 1; color: mobile ? MobileStyle.ground : "#e7eaf2"
    }
    component Surface: Rectangle {
        property bool pressed: false
        color: MobileStyle.paper
        Rectangle { anchors.fill: parent; visible: parent.pressed; color: MobileStyle.pressed }
        Rectangle {
            anchors { left: parent.left; leftMargin: MobileStyle.gutter; right: parent.right; bottom: parent.bottom }
            height: 1; color: MobileStyle.line
        }
    }
    component Action: AbstractButton {
        id: action
        property bool danger: false
        property string value
        property bool navigation: false
        Layout.fillWidth: true
        implicitHeight: Math.max(56, contentItem.implicitHeight + 16)
        horizontalPadding: MobileStyle.gutter
        background: Surface { pressed: action.down || action.visualFocus }
        contentItem: RowLayout {
            spacing: 12
            Text {
                Layout.fillWidth: true
                text: action.text; textFormat: Text.PlainText; wrapMode: Text.Wrap
                color: !action.enabled ? MobileStyle.faint : action.navigation ? MobileStyle.ink
                     : action.danger ? MobileStyle.danger : MobileStyle.accent
                font.pixelSize: MobileStyle.body
            }
            Text {
                visible: !!text
                text: action.value; textFormat: Text.PlainText
                color: !action.enabled ? MobileStyle.faint : action.navigation ? MobileStyle.accent : MobileStyle.soft
                font.pixelSize: MobileStyle.body
            }
            Text { visible: action.navigation && !action.value; text: "›"; color: MobileStyle.faint; font.pixelSize: MobileStyle.reading }
        }
    }
    component Picker: ComboBox {
        id: choice
        required property bool mobile
        required property string heading
        property Component choicePopup
        property bool reselect: false
        property bool searchable: false
        Accessible.name: heading
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: mobile ? 56 : 38
        leftPadding: mobile ? MobileStyle.gutter : 12
        font.pixelSize: mobile ? MobileStyle.body : 14
        palette.text: "#1e2841"; palette.buttonText: "#1e2841"
        palette.base: "#ffffff"; palette.window: "#ffffff"; palette.windowText: "#1e2841"
        palette.highlight: "#5149dd"; palette.highlightedText: "white"
        Component {
            id: row
            RowLayout {
                id: labels
                required property Picker field
                spacing: 10
                Text {
                    Layout.maximumWidth: labels.field.availableWidth * 0.46
                    text: labels.field.heading; textFormat: Text.PlainText; wrapMode: Text.Wrap
                    font.pixelSize: MobileStyle.body; color: labels.field.enabled ? MobileStyle.ink : MobileStyle.faint
                }
                Text {
                    Layout.fillWidth: true
                    text: labels.field.displayText; textFormat: Text.PlainText; elide: Text.ElideRight
                    horizontalAlignment: Text.AlignRight
                    font.pixelSize: MobileStyle.body; color: labels.field.enabled ? MobileStyle.soft : MobileStyle.faint
                }
                Text { text: "›"; color: MobileStyle.faint; font.pixelSize: MobileStyle.reading }
            }
        }
        Component {
            id: surface
            Surface {}
        }
        Component.onCompleted: {
            if (!mobile)
                return
            indicator = null
            rightPadding = MobileStyle.gutter
            contentItem = row.createObject(choice, {field: choice})
            background = surface.createObject(choice, {pressed: Qt.binding(() => choice.down || choice.visualFocus)})
            if (choicePopup)
                popup = choicePopup.createObject(choice, {field: choice})
        }
    }
    component Choice: Picker {
        id: choice
        required property SettingsDraft editor
        required property string selectedId
        mobile: editor.mobile
        choicePopup: editor.choicePopup
        Connections {
            target: choice
            function onActivated() { choice.editor.edit() }
        }
        contentItem: Text {
            text: choice.displayText
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.NoWrap
            maximumLineCount: 1
            elide: Text.ElideRight
            color: "#202a42"
            font.pixelSize: 14
            leftPadding: 12
            opacity: choice.enabled ? 1 : 0.55
        }
        currentIndex: model ? model.findIndex(item => item.id === selectedId) : -1
        textRole: "label"; valueRole: "id"
        implicitHeight: mobile ? 56 : editor.compact ? 32 : 40
        background: Rectangle {
            radius: 9; color: "#f9fafe"; border.color: choice.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    component Toggle: CheckBox {
        id: option
        required property bool mobile
        font.pixelSize: mobile ? MobileStyle.body : 13
        leftPadding: mobile ? MobileStyle.gutter : 0; spacing: 8
        Layout.fillWidth: mobile
        background: Surface { visible: option.mobile; pressed: option.down || option.visualFocus }
        indicator: Rectangle {
            implicitWidth: option.mobile ? 44 : 19; implicitHeight: option.mobile ? 26 : 19
            x: option.mobile ? option.width - width - MobileStyle.gutter : 0
            anchors.verticalCenter: parent.verticalCenter
            radius: option.mobile ? 13 : 5
            border.width: option.mobile ? 0 : 1
            border.color: option.checked || option.visualFocus ? "#5149dd" : "#bec7d7"
            color: option.mobile ? (option.checked && option.enabled ? MobileStyle.accent : MobileStyle.disabled)
                 : option.checked ? "#5149dd" : "white"
            Rectangle {
                visible: option.mobile
                x: option.checked ? 20 : 2; y: 2
                width: 22; height: 22; radius: 11; color: MobileStyle.paper
                Behavior on x { NumberAnimation { duration: 120 } }
            }
            Text {
                visible: !option.mobile
                anchors.centerIn: parent
                text: "✓"; color: "white"; font.pixelSize: 13; font.bold: true
            }
        }
        contentItem: Text {
            leftPadding: option.mobile ? 0 : option.indicator.width + option.spacing
            rightPadding: option.mobile ? 72 : 0
            wrapMode: option.mobile ? Text.Wrap : Text.NoWrap
            verticalAlignment: Text.AlignVCenter
            text: option.text; color: option.mobile ? (option.enabled ? MobileStyle.ink : MobileStyle.faint) : "#475571"
            font.pixelSize: option.mobile ? MobileStyle.body : 13
        }
        Layout.minimumHeight: mobile ? 56 : 0
    }
    component Option: Toggle {
        required property SettingsDraft editor
        mobile: editor.mobile
        onToggled: editor.edit()
    }
    component ReasoningChoice: ColumnLayout {
        id: reasoning
        required property SettingsDraft editor
        required property bool applies
        visible: applies && (!editor.mobile || editor.advanced)
        readonly property string value: effort.currentValue || "default"
        Layout.fillWidth: true
        Layout.topMargin: editor.mobile ? 0 : 5
        spacing: editor.mobile ? 0 : 6
        Caption { visible: !reasoning.editor.mobile; text: qsTrId("settings.reasoningEffort") }
        Choice {
            id: effort
            editor: reasoning.editor
            heading: mobile ? qsTrId("mobile.reasoning") : qsTrId("settings.reasoningEffort")
            objectName: reasoning.applies ? "reasoningEffort" : ""
            model: mobile ? editor.config.effortLevels.map(item => ({
                id: item.id, label: item.id === "default" ? qsTrId("mobile.default") : item.label.split(" · ")[0]
            })) : editor.config.effortLevels
            selectedId: reasoning.editor.effortFor(reasoning.editor.translator)
            onActivated: reasoning.editor.setEffort(currentValue)
        }
        Text {
            visible: !reasoning.editor.mobile
            Layout.fillWidth: true
            wrapMode: Text.Wrap; color: "#68738a"; font.pixelSize: 12
            text: qsTrId("settings.effortHint")
        }
    }
}
