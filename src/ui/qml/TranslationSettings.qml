pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: policy
    required property SettingsDraft editor

    function values(): var {
        return {
            glossaryStrategy: strategy.currentValue, sourceTolerance: tolerance.currentValue,
            sequentialThinking: thinking.checked, loopConfirm: review.checked
        }
    }

    visible: !!policy.editor.translator?.inference
    Layout.fillWidth: true
    spacing: 7
    SettingsControls.Divider {}
    SettingsControls.Caption { text: qsTrId("settings.glossaryStrategy") }
    SettingsControls.Choice {
        editor: policy.editor
        id: strategy
        objectName: "glossaryStrategy"
        heading: qsTrId("settings.glossaryStrategy")
        selectedId: policy.editor.config.glossaryStrategy
        model: [{id: "reader", label: qsTrId("strategy.reader")},
                {id: "translator", label: qsTrId("strategy.translator")},
                {id: "innovator", label: qsTrId("strategy.innovator")}]
    }
    SettingsControls.Hint {
        text: strategy.currentValue === "reader" ? qsTrId("strategy.readerHint")
              : strategy.currentValue === "innovator" ? qsTrId("strategy.innovatorHint")
              : qsTrId("strategy.translatorHint")
    }
    SettingsControls.Caption { text: qsTrId("settings.sourceTolerance"); Layout.topMargin: 6 }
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
        text: tolerance.currentValue === "strict" ? qsTrId("tolerance.strictHint")
              : tolerance.currentValue === "unchecked" ? qsTrId("tolerance.uncheckedHint")
              : qsTrId("tolerance.namesHint")
    }
    SettingsControls.Option {
        editor: policy.editor
        id: thinking
        objectName: "sequentialThinking"
        text: qsTrId("settings.sequentialThinking")
        checked: policy.editor.config.sequentialThinking
    }
    SettingsControls.Option {
        editor: policy.editor
        id: review
        objectName: "loopConfirm"
        text: qsTrId("settings.loopConfirm")
        checked: policy.editor.config.loopConfirm
    }
    SettingsControls.Hint { text: qsTrId("settings.reviewHint") }
}
