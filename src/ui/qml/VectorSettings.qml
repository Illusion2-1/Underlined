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
        color: DesktopStyle.ink; font.pixelSize: 17; font.weight: Font.DemiBold
        Layout.bottomMargin: 4
    }
    SettingsControls.Input {
        id: address
        editor: panel.editor
        heading: panel.mobile ? qsTrId("mobile.url") : qsTrId("settings.baseUrl").arg(qsTrId("vector.service"))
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
    SettingsControls.Input {
        id: embedding
        editor: panel.editor
        heading: qsTrId("vector.embedding")
        field.objectName: "embeddingModel"
        field.placeholderText: qsTrId("settings.modelId")
        text: panel.editor.config.embeddingModel
    }
    SettingsControls.Input {
        id: rerank
        editor: panel.editor
        heading: qsTrId("vector.rerank")
        field.objectName: "rerankModel"
        field.placeholderText: qsTrId("settings.modelId")
        text: panel.editor.config.rerankModel
    }
    SettingsControls.Hint {
        indented: true
        mobile: panel.mobile
        text: qsTrId("vector.apiHint")
    }
    SettingsControls.Hint {
        indented: true
        visible: panel.mobile && !panel.editor.config.storeAvailable
        mobile: true
        text: qsTrId("mobile.noStore")
    }
}
