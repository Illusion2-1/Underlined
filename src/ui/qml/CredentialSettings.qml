pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: credential
    required property SettingsDraft editor
    required property Item actions
    required property var modelData
    readonly property bool mobile: editor.mobile
    readonly property bool translates: editor.translator?.key === modelData.id
    readonly property bool defines: editor.lexicon?.key === modelData.id
    readonly property var service: translates ? editor.translator : defines ? editor.lexicon : null
    readonly property bool missing: !!editor.preset && !modelData.ready && !secret.text.trim()
    property bool removeKey: false
    visible: !!service
    Layout.fillWidth: true
    spacing: mobile ? 0 : 6

    function clearInput() {
        secret.clear()
        removeKey = false
    }

    // Return one active service's contribution. Do not retain a copy of the key.
    function changes(): var {
        if (!service)
            return null
        if (missing) {
            editor.issue(qsTrId("setup.keyRequired").arg(modelData.label), secret)
            return null
        }
        let url
        for (let i = 0; i < endpoints.count; ++i) {
            const endpoint = endpoints.itemAt(i) as Endpoint
            if (endpoint.modelData.id === service.id) {
                url = endpoint.checkedUrl()
                if (editor.error)
                    return null
            }
        }
        return { id: modelData.id, remove: removeKey, key: secret.text,
                 serviceId: service.id, url: url, effort: effort.applies ? effort.value : "" }
    }

    function toggleRemoval() {
        editor.edit()
        removeKey = !removeKey
        if (removeKey)
            secret.clear()
    }

    component FieldRow: Item {
        id: row
        required property string heading
        required property TextField field
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: credential.mobile ? 56 : 40
        SettingsControls.Surface {
            anchors.fill: parent
            visible: credential.mobile
            pressed: row.field.activeFocus && (row.field.focusReason === Qt.TabFocusReason
                                                || row.field.focusReason === Qt.BacktabFocusReason)
            Text {
                id: label
                x: MobileStyle.gutter; height: parent.height
                width: Math.min(implicitWidth, row.width * 0.45)
                verticalAlignment: Text.AlignVCenter
                text: row.heading; wrapMode: Text.Wrap; font.pixelSize: MobileStyle.body
                color: row.field.enabled ? MobileStyle.ink : MobileStyle.faint
                TapHandler { enabled: row.field.enabled; onTapped: row.field.forceActiveFocus() }
            }
        }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: credential.mobile ? label.x + label.width + 12 : 0
            anchors.rightMargin: credential.mobile ? MobileStyle.gutter : 0
            children: [row.field]
        }
    }
    component Field: TextField {
        Layout.fillWidth: true; Layout.fillHeight: true
        Layout.preferredWidth: 1
        leftPadding: credential.mobile ? 0 : 12; rightPadding: leftPadding
        color: credential.mobile ? (enabled ? MobileStyle.ink : MobileStyle.faint) : "#1e2841"
        placeholderTextColor: credential.mobile ? (enabled ? MobileStyle.hint : MobileStyle.faint) : "#8490a7"
        font.pixelSize: credential.mobile ? MobileStyle.body : 14
        horizontalAlignment: credential.mobile ? TextInput.AlignRight : TextInput.AlignLeft
        clip: credential.mobile
        selectByMouse: true
        // Service fields contain case-sensitive identifiers, URLs or keys.
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        onTextEdited: credential.editor.edit()
        onActiveFocusChanged: if (activeFocus && credential.editor.mobile) Qt.callLater(credential.editor.reveal, this)
        background: Rectangle {
            visible: !credential.mobile
            radius: 9; color: "#f9fafe"; border.color: parent.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    SettingsControls.Divider { visible: !credential.mobile && !credential.translates }
    SettingsControls.Header {
        visible: credential.mobile && credential.editor.multipleGroups
        text: credential.service?.label || ""
    }
    RowLayout {
        visible: !credential.mobile
        Layout.bottomMargin: 4
        Text {
            Layout.fillWidth: true
            text: credential.service?.label || ""
            color: "#202a42"; font.pixelSize: 17; font.bold: true
            fontSizeMode: Text.HorizontalFit; minimumPixelSize: 13
        }
        Rectangle {
            implicitHeight: 23; implicitWidth: role.implicitWidth + 16
            radius: 7; color: "#eeedff"
            Text {
                id: role
                anchors.centerIn: parent
                text: credential.translates && credential.defines ? qsTrId("settings.shared")
                      : credential.translates ? qsTrId("settings.translation") : qsTrId("settings.definition")
                color: "#5149dd"; font.pixelSize: 12
            }
        }
    }
    RowLayout {
        visible: !credential.mobile
        SettingsControls.Caption { text: qsTrId("settings.key").arg(credential.modelData.label) }
        Item { Layout.fillWidth: true }
        AbstractButton {
            visible: !credential.editor.preset && credential.modelData.managed
            objectName: credential.mobile ? "" : "remove-" + credential.modelData.id
            implicitWidth: contentItem.implicitWidth
            implicitHeight: 21
            contentItem: Text {
                verticalAlignment: Text.AlignVCenter
                text: credential.removeKey ? qsTrId("settings.undo") : qsTrId("settings.remove")
                color: credential.removeKey ? "#5149dd" : "#b25038"; font.pixelSize: 12
            }
            onClicked: credential.toggleRemoval()
        }
    }
    FieldRow {
        visible: !credential.editor.advanced
        heading: qsTrId("mobile.key")
        field: Field {
            id: secret
            objectName: credential.modelData.id
            echoMode: TextInput.Password
            enabled: !credential.removeKey
            placeholderText: credential.mobile ? (credential.removeKey ? qsTrId("mobile.removing")
                : credential.modelData.ready ? qsTrId("mobile.set") : qsTrId("mobile.notSet"))
                : credential.removeKey ? qsTrId("settings.removing")
                : !credential.modelData.ready ? qsTrId("settings.enterKey")
                : !credential.modelData.managed ? qsTrId("settings.envKey")
                : credential.modelData.stored ? qsTrId("settings.keepKey") : qsTrId("settings.temporary")
        }
    }
    SettingsControls.Action {
        parent: credential.actions
        visible: credential.editor.advanced && !!credential.service && !credential.editor.preset && credential.modelData.managed
        objectName: credential.mobile ? "remove-" + credential.modelData.id : ""
        danger: !credential.removeKey
        text: (credential.removeKey ? qsTrId("settings.undo") : qsTrId("settings.remove"))
              + (credential.editor.multipleGroups && credential.service ? " · " + credential.service.label : "")
        onClicked: credential.toggleRemoval()
    }
    ColumnLayout {
        visible: !!credential.service?.inference && !credential.editor.advanced
        Layout.topMargin: credential.mobile ? 0 : 5; Layout.fillWidth: true
        spacing: credential.mobile ? 0 : 5
        SettingsControls.Caption { visible: !credential.mobile; text: qsTrId("settings.model") }
        FieldRow {
            heading: qsTrId("mobile.model")
            field: Field {
                objectName: "modelName-" + credential.modelData.id
                text: credential.editor.modelName
                placeholderText: qsTrId("settings.modelId")
                onTextChanged: {
                    if (visible && text !== credential.editor.modelName)
                        credential.editor.modelName = text
                }
            }
        }
    }
    SettingsControls.ReasoningChoice {
        editor: credential.editor
        id: effort
        applies: credential.translates && !!credential.service?.supportsEffort
    }
    Repeater {
        id: endpoints
        model: credential.editor.config.endpoints.filter(item => item.key === credential.modelData.id)
        delegate: Endpoint {}
    }

    component Endpoint: ColumnLayout {
        id: endpoint
        required property var modelData
        visible: credential.service?.id === modelData.id && (!credential.mobile || credential.editor.advanced !== imported)
        Layout.topMargin: credential.mobile ? 0 : 5; Layout.fillWidth: true
        spacing: credential.mobile ? 0 : 5
        SettingsControls.Caption { visible: !credential.mobile; text: qsTrId("settings.baseUrl").arg(endpoint.modelData.label) }
        FieldRow {
            heading: qsTrId("mobile.url")
            field: Field {
                id: address
                objectName: "baseUrl-" + endpoint.modelData.id
                text: credential.editor.config.baseUrls[endpoint.modelData.id] || ""
                placeholderText: endpoint.modelData.defaultBaseUrl
                onTextChanged: trust.checked = false
            }
        }
        readonly property string destination: address.text.trim() || modelData.defaultBaseUrl
        readonly property string saved: credential.editor.controller.preferences.baseUrls[modelData.id] || modelData.defaultBaseUrl
        readonly property bool imported: !!credential.editor.preset &&
            (credential.editor.config.baseUrls[modelData.id] || modelData.defaultBaseUrl) !== saved
        readonly property bool changed: !!credential.editor.preset && destination !== saved
        SettingsControls.Hint {
            mobile: credential.mobile
            visible: endpoint.changed
            color: mobile ? MobileStyle.danger : "#a13d28"
            textFormat: Text.PlainText
            text: (mobile ? qsTrId("mobile.destination") : qsTrId("setup.destination")).arg(endpoint.destination)
        }
        SettingsControls.Option {
            editor: credential.editor
            id: trust
            property string confirmedDestination: ""
            onCheckedChanged: confirmedDestination = checked ? endpoint.destination : ""
            objectName: "trust-" + endpoint.modelData.id
            visible: endpoint.changed
            text: qsTrId("setup.trust")
        }
        function checkedUrl(): string {
            if (changed && trust.confirmedDestination !== destination)
                credential.editor.issue(qsTrId("setup.confirmAddress"), trust)
            return address.text.trim()
        }
    }
}
