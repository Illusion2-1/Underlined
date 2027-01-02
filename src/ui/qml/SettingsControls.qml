import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

QtObject {
    component Hint: Text {
        property bool mobile: false
        Layout.fillWidth: true; wrapMode: Text.Wrap
        property bool indented: false
        leftPadding: mobile ? MobileStyle.gutter : indented ? DesktopStyle.label : 0
        rightPadding: mobile ? MobileStyle.gutter : 0
        topPadding: mobile ? 8 : 0; bottomPadding: mobile ? 4 : 0
        color: DesktopStyle.soft
        font.pixelSize: mobile ? MobileStyle.body : 12; lineHeight: 1.15
        textFormat: mobile ? Text.PlainText : Text.AutoText
        Rectangle {
            visible: parent.mobile
            z: -1; y: -1; width: parent.width; height: parent.height + 1
            color: MobileStyle.ground
        }
    }
    component ModelLimits: Hint {
        required property var info
        visible: !!info
        indented: true
        text: {
            if (!info)
                return ""
            const parts = []
            if (info.input)
                parts.push(qsTrId("models.input").arg(info.input))
            if (info.context)
                parts.push(qsTrId("models.context").arg(info.context))
            if (info.output)
                parts.push(qsTrId("models.output").arg(info.output))
            return parts.length ? parts.join("   ·   ") + " tokens" : qsTrId("models.unknown")
        }
    }
    component Header: Hint {
        mobile: true
        topPadding: 22; bottomPadding: 8; font.weight: Font.DemiBold
    }
    component Divider: Rectangle {
        property bool mobile: false
        Layout.fillWidth: true
        Layout.topMargin: mobile ? -1 : 0
        z: mobile ? 1 : 0
        implicitHeight: mobile ? 11 : 14; color: mobile ? MobileStyle.ground : "transparent"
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
    component Input: Item {
        id: row
        required property SettingsDraft editor
        required property string heading
        readonly property bool mobile: editor.mobile
        property alias field: input
        property alias text: input.text
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: mobile ? 56 : 40
        Surface {
            anchors.fill: parent
            visible: row.mobile
            pressed: input.activeFocus && (input.focusReason === Qt.TabFocusReason
                                            || input.focusReason === Qt.BacktabFocusReason)
        }
        Text {
            id: label
            x: row.mobile ? MobileStyle.gutter : 0; height: parent.height
            width: row.mobile ? Math.min(implicitWidth, row.width * 0.45) : DesktopStyle.label - 12
            verticalAlignment: Text.AlignVCenter
            text: row.heading; wrapMode: Text.Wrap; font.pixelSize: row.mobile ? MobileStyle.body : 13
            color: !input.enabled ? MobileStyle.faint : row.mobile ? MobileStyle.ink : DesktopStyle.soft
            TapHandler { enabled: input.enabled; onTapped: input.forceActiveFocus() }
        }
        PanelControls.Field {
            id: input
            mobile: row.mobile
            Accessible.name: row.heading
            anchors.fill: parent
            anchors.leftMargin: row.mobile ? label.x + label.width + 12 : DesktopStyle.label
            anchors.rightMargin: row.mobile ? MobileStyle.gutter : 0
            rightPadding: 0
            color: enabled ? MobileStyle.ink : MobileStyle.faint
            placeholderTextColor: enabled ? MobileStyle.hint : MobileStyle.faint
            font.pixelSize: row.mobile ? MobileStyle.body : DesktopStyle.field
            horizontalAlignment: row.mobile ? TextInput.AlignRight : TextInput.AlignLeft
            clip: row.mobile
            selectByMouse: true
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            onTextEdited: row.editor.edit()
            onActiveFocusChanged: if (activeFocus && row.mobile) Qt.callLater(row.editor.reveal, this)
        }
    }
    component ApiKey: ColumnLayout {
        id: key
        required property SettingsDraft editor
        required property var keyInfo
        required property Item actions
        required property string removalLabel
        readonly property bool mobile: editor.mobile
        readonly property bool hasInput: !!secret.text.trim()
        property bool removeKey: false
        Layout.fillWidth: true
        spacing: mobile ? 0 : 6

        function listModels(service: string, destination: string) {
            editor.controller.refreshModels(service, destination, secret.text.trim())
        }
        function clearInput() {
            secret.field.clear()
            removeKey = false
        }
        function toggleRemoval() {
            editor.edit()
            removeKey = !removeKey
            if (removeKey)
                secret.field.clear()
        }
        function submit(options: var) {
            if (editor.preset && !keyInfo.ready && !hasInput)
                editor.issue(qsTrId("setup.keyRequired").arg(keyInfo.label), secret.field)
            else if (removeKey)
                options.removeKeys.push(keyInfo.id)
            else if (hasInput)
                options.keys[keyInfo.id] = secret.text
        }
        RowLayout {
            spacing: key.mobile ? 0 : 14
            Input {
                id: secret
                editor: key.editor
                heading: key.mobile ? qsTrId("mobile.key") : qsTrId("settings.key").arg(key.keyInfo.label)
                field.objectName: key.keyInfo.id
                field.echoMode: TextInput.Password
                field.enabled: !key.removeKey
                field.placeholderText: key.mobile ? (key.removeKey ? qsTrId("mobile.removing")
                    : key.keyInfo.ready ? qsTrId("mobile.set") : qsTrId("mobile.notSet"))
                    : key.removeKey ? qsTrId("settings.removing")
                    : !key.keyInfo.ready ? qsTrId("settings.enterKey")
                    : !key.keyInfo.managed ? qsTrId("settings.envKey")
                    : key.keyInfo.stored ? qsTrId("settings.keepKey") : qsTrId("settings.temporary")
            }
            PanelControls.Action {
                visible: !key.mobile && !key.editor.preset && key.keyInfo.managed
                objectName: key.mobile ? "" : "remove-" + key.keyInfo.id
                text: key.removeKey ? qsTrId("settings.undo") : qsTrId("settings.remove")
                danger: !key.removeKey
                onClicked: key.toggleRemoval()
            }
        }
        Action {
            parent: key.actions
            visible: key.editor.advanced && !key.editor.preset && key.keyInfo.managed && !!key.removalLabel
            objectName: key.mobile ? "remove-" + key.keyInfo.id : ""
            danger: !key.removeKey
            text: (key.removeKey ? qsTrId("settings.undo") : qsTrId("settings.remove")) + " · " + key.removalLabel
            onClicked: key.toggleRemoval()
        }
    }
    component Picker: PanelControls.Choice {
        id: choice
        required property bool mobile
        property Component choicePopup
        property bool reselect: false
        property bool modelSearch: false
        property bool searchable: modelSearch
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: mobile ? 56 : 40
        label: heading
        labelWidth: DesktopStyle.label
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
            leftPadding = MobileStyle.gutter
            verticalPadding = 0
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
        property string phrase
        label: phrase || heading
        labelWidth: phrase ? 0 : DesktopStyle.label
        size: phrase ? DesktopStyle.prose : DesktopStyle.field
        width: !phrase ? implicitWidth : mobile ? parent.width : Math.min(implicitWidth, parent.width - 4)
        mobile: editor.mobile
        choicePopup: editor.choicePopup
        Connections {
            target: choice
            function onActivated() { choice.editor.edit() }
        }
        currentIndex: model ? model.findIndex(item => item.id === selectedId) : -1
        textRole: "label"; valueRole: "id"
    }
    component Toggle: CheckBox {
        id: option
        required property bool mobile
        font.pixelSize: mobile ? MobileStyle.body : DesktopStyle.body
        leftPadding: mobile ? MobileStyle.gutter : 0; spacing: 8
        Layout.fillWidth: mobile
        background: Surface { visible: option.mobile; pressed: option.down || option.visualFocus }
        indicator: PanelControls.Blank { control: option }
        Component {
            id: knob
            Rectangle {
                id: track
                required property Toggle control
                implicitWidth: 44; implicitHeight: 26
                x: control.width - width - MobileStyle.gutter
                anchors.verticalCenter: parent.verticalCenter
                radius: 13; color: control.checked && control.enabled ? MobileStyle.accent : MobileStyle.disabled
                Rectangle {
                    x: track.control.checked ? 20 : 2; y: 2
                    width: 22; height: 22; radius: 11; color: MobileStyle.paper
                    Behavior on x { NumberAnimation { duration: 120 } }
                }
            }
        }
        Component.onCompleted: if (mobile) indicator = knob.createObject(option, {control: option})
        contentItem: Text {
            leftPadding: option.mobile ? 0 : option.indicator.width + option.spacing
            rightPadding: option.mobile ? 72 : 0
            wrapMode: option.mobile ? Text.Wrap : Text.NoWrap
            verticalAlignment: Text.AlignVCenter
            text: option.text; color: option.enabled ? MobileStyle.ink : MobileStyle.faint
            font.pixelSize: option.font.pixelSize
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
        Hint {
            visible: !reasoning.editor.mobile
            indented: true
            text: qsTrId("settings.effortHint")
        }
    }
}
