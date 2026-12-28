import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

QtObject {
    component Caption: Text {
        color: "#475571"; font.pixelSize: 13; font.weight: Font.Medium
    }
    component Hint: Text {
        Layout.fillWidth: true; wrapMode: Text.Wrap
        color: "#68738a"; font.pixelSize: 12; lineHeight: 1.15
    }
    component Divider: Rectangle {
        Layout.fillWidth: true
        Layout.topMargin: 9; Layout.bottomMargin: 9
        implicitHeight: 1; color: "#e7eaf2"
    }
    component Choice: ComboBox {
        id: choice
        required property SettingsDraft editor
        required property string selectedId
        required property string heading
        Accessible.name: heading
        Connections {
            target: choice
            function onActivated() { choice.editor.edit() }
        }
        contentItem: Text {
            text: choice.displayText
            verticalAlignment: Text.AlignVCenter
            wrapMode: choice.editor.mobile ? Text.WordWrap : Text.NoWrap
            maximumLineCount: choice.editor.mobile ? 2 : 1
            elide: Text.ElideRight
            color: "#202a42"
            font.pixelSize: 14
            leftPadding: choice.editor.mobile ? 0 : 12
            opacity: choice.enabled ? 1 : 0.55
        }
        Component.onCompleted: {
            if (choice.editor.choicePopup)
                popup = choice.editor.choicePopup.createObject(choice, { field: choice })
        }
        currentIndex: model ? model.findIndex(item => item.id === selectedId) : -1
        textRole: "label"; valueRole: "id"
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: choice.editor.mobile ? 48 : choice.editor.compact ? 32 : 40; leftPadding: 12; font.pixelSize: 14
        palette.text: "#1e2841"; palette.buttonText: "#1e2841"
        palette.base: "#ffffff"; palette.window: "#ffffff"; palette.windowText: "#1e2841"
        palette.highlight: "#5149dd"; palette.highlightedText: "white"
        background: Rectangle {
            radius: 9; color: "#f9fafe"; border.color: parent.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    component Option: CheckBox {
        id: option
        required property SettingsDraft editor
        font.pixelSize: 13
        leftPadding: 0; spacing: 8
        indicator: Rectangle {
            implicitWidth: 19; implicitHeight: 19
            anchors.verticalCenter: parent.verticalCenter
            radius: 5
            border.color: option.checked || option.visualFocus ? "#5149dd" : "#bec7d7"
            color: option.checked ? "#5149dd" : "white"
            Text {
                anchors.centerIn: parent
                text: "✓"; color: "white"; font.pixelSize: 13; font.bold: true
            }
        }
        contentItem: Text {
            leftPadding: option.indicator.width + option.spacing
            verticalAlignment: Text.AlignVCenter
            text: option.text; color: "#475571"; font.pixelSize: 13
        }
        onToggled: editor.edit()
        Layout.minimumHeight: editor.mobile ? 48 : 0
    }
    component ReasoningChoice: ColumnLayout {
        id: reasoning
        required property SettingsDraft editor
        readonly property string value: effort.currentValue || "default"
        Layout.fillWidth: true
        Layout.topMargin: 5
        spacing: 6
        Caption { text: qsTrId("settings.reasoningEffort") }
        Choice {
            id: effort
            editor: reasoning.editor
            heading: qsTrId("settings.reasoningEffort")
            objectName: reasoning.visible ? "reasoningEffort" : ""
            model: reasoning.editor.config.effortLevels
            selectedId: reasoning.editor.effortFor(reasoning.editor.translator)
            onActivated: reasoning.editor.setEffort(currentValue)
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap; color: "#68738a"; font.pixelSize: 12
            text: qsTrId("settings.effortHint")
        }
    }
}
