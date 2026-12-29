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
        if (models.visible) {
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
        implicitHeight: 40
        leftPadding: 12; rightPadding: 12
        font.pixelSize: 14; color: "#1e2841"; placeholderTextColor: "#8490a7"
        placeholderText: qsTrId("settings.modelId")
        selectByMouse: true
        onTextEdited: policy.editor.edit()
        background: Rectangle {
            radius: 9; color: "#f9fafe"; border.color: parent.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    ColumnLayout {
        id: models
        Layout.fillWidth: true
        visible: !policy.editor.mobile && !policy.editor.preset && !!policy.editor.translator?.key
        spacing: 7
        SettingsControls.Divider {}
        SettingsControls.Caption { text: qsTrId("history.embedding") }
        ModelField {
            id: embedding
            objectName: "embeddingModel"
            text: policy.editor.config.embeddingModel
        }
        SettingsControls.Caption { text: qsTrId("history.rerank") }
        ModelField {
            id: rerank
            objectName: "rerankModel"
            text: policy.editor.config.rerankModel
        }
        SettingsControls.Hint { text: qsTrId("history.apiHint") }
    }
}
