pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property SettingsDraft editor
    required property Item actions
    readonly property bool mobile: editor.mobile
    readonly property bool hasKeyInput: apiKey.hasInput
    visible: !editor.preset && (!mobile || editor.advanced)
    Layout.fillWidth: true
    spacing: mobile ? 0 : 7

    function submit(options: var) {
        if (editor.preset)
            return
        options.vectorBaseUrl = address.text.trim()
        options.embeddingModel = embedding.text.trim()
        options.rerankModel = rerank.text.trim()
        apiKey.submit(options)
    }
    function clearInput() {
        apiKey.clearInput()
    }

    SettingsControls.Divider { visible: !panel.mobile }
    SettingsControls.Header { visible: panel.mobile; text: qsTrId("vector.service") }
    Text {
        visible: !panel.mobile
        text: qsTrId("vector.service")
        color: "#202a42"; font.pixelSize: 17; font.bold: true
        Layout.bottomMargin: 4
    }
    SettingsControls.Caption { visible: !panel.mobile; text: qsTrId("settings.baseUrl").arg(qsTrId("vector.service")) }
    SettingsControls.Input {
        id: address
        editor: panel.editor
        heading: qsTrId("mobile.url")
        field.objectName: "vectorBaseUrl"
        field.placeholderText: "https://api.example.com/v1"
        text: panel.editor.config.vectorBaseUrl
    }
    SettingsControls.ApiKey {
        id: apiKey
        editor: panel.editor
        keyInfo: panel.editor.config.vectorCredential
        actions: panel.actions
        removalLabel: qsTrId("vector.service")
    }
    SettingsControls.Caption { visible: !panel.mobile; text: qsTrId("vector.embedding") }
    SettingsControls.Input {
        id: embedding
        editor: panel.editor
        heading: qsTrId("vector.embedding")
        field.objectName: "embeddingModel"
        field.placeholderText: qsTrId("settings.modelId")
        text: panel.editor.config.embeddingModel
    }
    SettingsControls.Caption { visible: !panel.mobile; text: qsTrId("vector.rerank") }
    SettingsControls.Input {
        id: rerank
        editor: panel.editor
        heading: qsTrId("vector.rerank")
        field.objectName: "rerankModel"
        field.placeholderText: qsTrId("settings.modelId")
        text: panel.editor.config.rerankModel
    }
    SettingsControls.Hint {
        mobile: panel.mobile
        text: qsTrId("vector.apiHint")
    }
    SettingsControls.Hint {
        visible: panel.mobile && !panel.editor.config.storeAvailable
        mobile: true
        text: qsTrId("mobile.noStore")
    }
}
