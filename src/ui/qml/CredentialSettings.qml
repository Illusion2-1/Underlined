pragma ComponentBehavior: Bound
import QtQuick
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
    visible: !!service
    Layout.fillWidth: true
    spacing: mobile ? 0 : 6

    function clearInput() {
        apiKey.clearInput()
    }

    function submit(options: var) {
        if (!service)
            return
        apiKey.submit(options)
        if (editor.error)
            return
        for (let i = 0; i < endpoints.count; ++i) {
            const endpoint = endpoints.itemAt(i) as Endpoint
            if (endpoint.modelData.id === service.id)
                options.baseUrls[service.id] = endpoint.checkedUrl()
        }
        if (effort.applies)
            options.reasoningEffort = effort.value
        if (service.inference)
            options.models[service.id] = editor.modelFor(service).trim()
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
    SettingsControls.ApiKey {
        id: apiKey
        editor: credential.editor
        keyInfo: credential.modelData
        actions: credential.actions
        removalLabel: credential.service?.label || ""
        visible: !credential.editor.advanced
    }
    ColumnLayout {
        visible: !!credential.service?.inference && !credential.editor.advanced
        Layout.topMargin: credential.mobile ? 0 : 5; Layout.fillWidth: true
        spacing: credential.mobile ? 0 : 5
        SettingsControls.Caption { visible: !credential.mobile; text: qsTrId("settings.model") }
        SettingsControls.Input {
            editor: credential.editor
            heading: qsTrId("mobile.model")
            field.objectName: "modelName-" + credential.modelData.id
            text: credential.editor.modelFor(credential.service)
            field.placeholderText: qsTrId("settings.modelId")
            onTextChanged: {
                if (credential.service?.inference && text !== credential.editor.modelFor(credential.service))
                    credential.editor.setModel(credential.service, text)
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
        SettingsControls.Input {
            id: address
            editor: credential.editor
            heading: qsTrId("mobile.url")
            field.objectName: "baseUrl-" + endpoint.modelData.id
            text: credential.editor.config.baseUrls[endpoint.modelData.id] || ""
            field.placeholderText: endpoint.modelData.defaultBaseUrl
            onTextChanged: trust.checked = false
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
