pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: credential
    required property SettingsDraft editor
    required property var modelData
    readonly property bool translates: editor.translator?.key === modelData.id
    readonly property bool defines: editor.lexicon?.key === modelData.id
    readonly property var service: translates ? editor.translator : defines ? editor.lexicon : null
    readonly property bool missing: !!editor.preset && !modelData.ready && !secret.text.trim()
    property bool removeKey: false
    visible: !!service
    Layout.fillWidth: true
    spacing: 6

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
                 serviceId: service.id, url: url, effort: effort.visible ? effort.value : "" }
    }

    component Field: TextField {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: credential.editor.mobile ? 48 : 40; leftPadding: 12; rightPadding: 12
        color: "#1e2841"; placeholderTextColor: "#8490a7"; font.pixelSize: 14
        selectByMouse: true
        // Service fields contain case-sensitive identifiers, URLs or keys.
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        onTextEdited: credential.editor.edit()
        onActiveFocusChanged: if (activeFocus && credential.editor.mobile) Qt.callLater(credential.editor.reveal, this)
        background: Rectangle {
            radius: 9; color: "#f9fafe"; border.color: parent.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    SettingsControls.Divider { visible: !credential.translates }
    RowLayout {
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
        SettingsControls.Caption { text: qsTrId("settings.key").arg(credential.modelData.label) }
        Item { Layout.fillWidth: true }
        AbstractButton {
            visible: !credential.editor.preset && credential.modelData.managed
            objectName: "remove-" + credential.modelData.id
            implicitWidth: contentItem.implicitWidth
            implicitHeight: credential.editor.mobile ? 48 : 21
            contentItem: Text {
                verticalAlignment: Text.AlignVCenter
                text: credential.removeKey ? qsTrId("settings.undo") : qsTrId("settings.remove")
                color: credential.removeKey ? "#5149dd" : "#b25038"; font.pixelSize: 12
            }
            onClicked: {
                credential.editor.edit()
                credential.removeKey = !credential.removeKey
                if (credential.removeKey)
                    secret.clear()
            }
        }
    }
    Field {
        id: secret
        objectName: credential.modelData.id
        echoMode: TextInput.Password
        enabled: !credential.removeKey
        placeholderText: credential.removeKey ? qsTrId("settings.removing")
            : !credential.modelData.ready ? qsTrId("settings.enterKey")
            : !credential.modelData.managed ? qsTrId("settings.envKey")
            : credential.modelData.stored ? qsTrId("settings.keepKey") : qsTrId("settings.temporary")
    }
    ColumnLayout {
        visible: !!credential.service?.inference
        Layout.topMargin: 5; Layout.fillWidth: true
        SettingsControls.Caption { text: qsTrId("settings.model") }
        Field {
            objectName: "modelName-" + credential.modelData.id
            text: credential.editor.modelName
            placeholderText: qsTrId("settings.modelId")
            onTextChanged: {
                if (visible && text !== credential.editor.modelName)
                    credential.editor.modelName = text
            }
        }
    }
    SettingsControls.ReasoningChoice {
        editor: credential.editor
        id: effort
        visible: credential.translates && !!credential.service?.supportsEffort
    }
    Repeater {
        id: endpoints
        model: credential.editor.config.endpoints.filter(item => item.key === credential.modelData.id)
        delegate: Endpoint {}
    }

    component Endpoint: ColumnLayout {
        id: endpoint
        required property var modelData
        visible: credential.service?.id === modelData.id
        Layout.topMargin: 5; Layout.fillWidth: true
        SettingsControls.Caption { text: qsTrId("settings.baseUrl").arg(endpoint.modelData.label) }
        Field {
            id: address
            objectName: "baseUrl-" + endpoint.modelData.id
            text: credential.editor.config.baseUrls[endpoint.modelData.id] || ""
            placeholderText: endpoint.modelData.defaultBaseUrl
            onTextChanged: trust.checked = false
        }
        readonly property string destination: address.text.trim() || modelData.defaultBaseUrl
        readonly property bool changed: !!credential.editor.preset && destination !==
            (credential.editor.controller.preferences.baseUrls[modelData.id] || modelData.defaultBaseUrl)
        SettingsControls.Hint {
            visible: endpoint.changed
            color: "#a13d28"
            textFormat: Text.PlainText
            text: qsTrId("setup.destination").arg(endpoint.destination)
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
