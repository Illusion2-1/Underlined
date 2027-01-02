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
    readonly property var catalog: editor.controller.modelCatalogs[service?.id] || ({})
    readonly property var endpoint: endpoints.count ? endpoints.itemAt(0) : null
    readonly property var choices: catalog.endpoint && endpoint
        && catalog.endpoint.replace(/\/+$/, "") === endpoint.destination.replace(/\/+$/, "") ? catalog.models : []
    readonly property var selected: choices.find(item => item.id === editor.modelFor(service)
        || (service?.id === "gemini" && "models/" + item.id === editor.modelFor(service)))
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
        spacing: 12
        Text {
            text: credential.service?.label || ""
            color: DesktopStyle.ink; font.pixelSize: DesktopStyle.title; font.weight: Font.DemiBold
        }
        Text {
            text: credential.translates && credential.defines ? qsTrId("settings.shared")
                  : credential.translates ? qsTrId("settings.translation") : qsTrId("settings.definition")
            color: DesktopStyle.soft; font.pixelSize: 13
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
        Layout.fillWidth: true
        spacing: credential.mobile ? 0 : 5
        RowLayout {
            spacing: 12
            Layout.fillWidth: true
            SettingsControls.Choice {
                id: modelChoice
                modelSearch: true
                popup: LanguageMenu { field: modelChoice; modelSearch: true }
                objectName: "modelChoices-" + credential.modelData.id
                visible: credential.choices.length > 0
                editor: credential.editor
                heading: credential.mobile ? qsTrId("mobile.model") : qsTrId("settings.model")
                model: credential.choices.concat([{id: "__custom__", label: qsTrId("models.custom")}])
                selectedId: credential.selected?.id || "__custom__"
                onActivated: index => credential.editor.setModel(credential.service,
                    index === credential.choices.length ? "" : model[index].id)
            }
            SettingsControls.Hint {
                visible: !credential.choices.length
                mobile: credential.mobile
                text: credential.catalog.loading ? qsTrId("models.loading")
                    : credential.catalog.failed ? qsTrId("models.failed") : qsTrId("models.hint")
            }
            PanelControls.Action {
                objectName: "refreshModels-" + credential.modelData.id
                Layout.rightMargin: credential.mobile ? MobileStyle.gutter : 0
                enabled: !credential.catalog.loading && !credential.editor.controller.keyringBusy
                    && !apiKey.removeKey && !!credential.endpoint
                    && (apiKey.hasInput || (credential.modelData.ready
                        && credential.endpoint.destination === credential.endpoint.saved))
                text: qsTrId("quota.refresh")
                onClicked: {
                    credential.editor.error = ""
                    credential.endpoint.checkedUrl()
                    if (!credential.editor.error)
                        apiKey.listModels(credential.service.id, credential.endpoint.destination)
                }
            }
        }
        SettingsControls.ModelLimits {
            objectName: "modelLimits-" + credential.modelData.id
            mobile: credential.mobile; info: credential.selected
        }
        SettingsControls.Input {
            visible: !credential.selected
            editor: credential.editor
            heading: credential.mobile ? qsTrId("mobile.model") : qsTrId("settings.model")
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
        Layout.fillWidth: true
        spacing: credential.mobile ? 0 : 5
        SettingsControls.Input {
            id: address
            editor: credential.editor
            heading: credential.mobile ? qsTrId("mobile.url") : qsTrId("settings.baseUrl").arg(endpoint.modelData.label)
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
            indented: true
            mobile: credential.mobile
            visible: endpoint.changed
            color: mobile ? MobileStyle.danger : DesktopStyle.danger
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
