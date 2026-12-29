pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: policy
    required property SettingsDraft editor

    function values(): var {
        const options = {
            glossaryStrategy: strategy.currentValue, sourceTolerance: tolerance.currentValue,
            sequentialThinking: thinking.checked, loopConfirm: review.checked
        }
        if (models.applies) {
            options.embeddingModel = embedding.text.trim()
            options.rerankModel = rerank.text.trim()
        }
        return options
    }

    visible: !!editor.translator?.inference && (!editor.mobile || editor.advanced)
    Layout.fillWidth: true
    spacing: editor.mobile ? 0 : 7
    SettingsControls.Divider { visible: !policy.editor.mobile }
    SettingsControls.Caption { visible: !policy.editor.mobile; text: qsTrId("settings.glossaryStrategy") }
    SettingsControls.Choice {
        editor: policy.editor
        id: strategy
        objectName: "glossaryStrategy"
        heading: qsTrId("settings.glossaryStrategy")
        displayText: mobile ? currentText.split(" · ")[0] : currentText
        selectedId: policy.editor.config.glossaryStrategy
        model: [{id: "reader", label: qsTrId("strategy.reader")},
                {id: "translator", label: qsTrId("strategy.translator")},
                {id: "innovator", label: qsTrId("strategy.innovator")}]
    }
    SettingsControls.Hint {
        mobile: policy.editor.mobile
        text: strategy.currentValue === "reader" ? qsTrId("strategy.readerHint")
              : strategy.currentValue === "innovator" ? qsTrId("strategy.innovatorHint")
              : qsTrId("strategy.translatorHint")
    }
    SettingsControls.Caption { visible: !policy.editor.mobile; text: qsTrId("settings.sourceTolerance"); Layout.topMargin: 6 }
    SettingsControls.Choice {
        editor: policy.editor
        id: tolerance
        objectName: "sourceTolerance"
        heading: qsTrId("settings.sourceTolerance")
        selectedId: policy.editor.config.sourceTolerance
        model: [{id: "strict", label: qsTrId("tolerance.strict")},
                {id: "names", label: qsTrId("tolerance.names")},
                {id: "unchecked", label: qsTrId("tolerance.unchecked")}]
    }
    SettingsControls.Hint {
        mobile: policy.editor.mobile
        text: tolerance.currentValue === "strict" ? qsTrId("tolerance.strictHint")
              : tolerance.currentValue === "unchecked" ? qsTrId("tolerance.uncheckedHint")
              : qsTrId("tolerance.namesHint")
    }
    SettingsControls.Option {
        editor: policy.editor
        id: thinking
        objectName: "sequentialThinking"
        text: policy.editor.mobile ? qsTrId("mobile.think") : qsTrId("settings.sequentialThinking")
        checked: policy.editor.config.sequentialThinking
    }
    SettingsControls.Option {
        editor: policy.editor
        id: review
        objectName: "loopConfirm"
        text: policy.editor.mobile ? qsTrId("mobile.proofread") : qsTrId("settings.loopConfirm")
        checked: policy.editor.config.loopConfirm
    }
    SettingsControls.Hint { visible: !policy.editor.mobile; text: qsTrId("settings.reviewHint") }
    component ModelField: TextField {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: policy.editor.mobile ? 52 : 40
        leftPadding: policy.editor.mobile ? MobileStyle.gutter : 12; rightPadding: leftPadding
        font.pixelSize: policy.editor.mobile ? MobileStyle.body : 14
        color: policy.editor.mobile ? MobileStyle.ink : "#1e2841"
        placeholderTextColor: policy.editor.mobile ? MobileStyle.hint : "#8490a7"
        placeholderText: qsTrId("settings.modelId")
        selectByMouse: true
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        onTextEdited: policy.editor.edit()
        onActiveFocusChanged: if (activeFocus && policy.editor.mobile) Qt.callLater(policy.editor.reveal, this)
        background: Rectangle {
            radius: policy.editor.mobile ? 0 : 9
            color: policy.editor.mobile ? MobileStyle.paper : "#f9fafe"
            border.width: policy.editor.mobile ? 0 : 1
            border.color: parent.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    ColumnLayout {
        id: models
        readonly property bool applies: !policy.editor.preset && !!policy.editor.translator?.inference
                                        && !!policy.editor.translator?.key
        Layout.fillWidth: true
        visible: applies
        spacing: policy.editor.mobile ? 0 : 7
        SettingsControls.Divider { visible: !policy.editor.mobile }
        SettingsControls.Caption { visible: !policy.editor.mobile; text: qsTrId("history.embedding") }
        SettingsControls.Header { visible: policy.editor.mobile; text: qsTrId("history.embedding") }
        ModelField {
            id: embedding
            objectName: "embeddingModel"
            Accessible.name: qsTrId("history.embedding")
            text: policy.editor.config.embeddingModel
        }
        SettingsControls.Caption { visible: !policy.editor.mobile; text: qsTrId("history.rerank") }
        SettingsControls.Header { visible: policy.editor.mobile; text: qsTrId("history.rerank") }
        ModelField {
            id: rerank
            objectName: "rerankModel"
            Accessible.name: qsTrId("history.rerank")
            text: policy.editor.config.rerankModel
        }
        SettingsControls.Hint {
            mobile: policy.editor.mobile
            text: mobile ? qsTrId("mobile.historyModels") : qsTrId("history.apiHint")
        }
    }
}
