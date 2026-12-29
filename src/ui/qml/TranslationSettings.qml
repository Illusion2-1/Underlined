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

    visible: !!editor.translator?.inference && (!editor.mobile || editor.advanced)
    Layout.fillWidth: true
    spacing: editor.mobile ? 0 : 7
    SettingsControls.Divider { visible: !policy.editor.mobile }
    SettingsControls.Caption { visible: !policy.editor.mobile; text: qsTrId("settings.glossaryStrategy") }
    SettingsControls.Choice {
        editor: policy.editor
        id: strategy
        visible: !policy.editor.mobile
        objectName: "glossaryStrategy"
        heading: qsTrId("settings.glossaryStrategy")
        selectedId: policy.editor.config.glossaryStrategy
        model: [{id: "reader", label: qsTrId("strategy.reader")},
                {id: "translator", label: qsTrId("strategy.translator")},
                {id: "innovator", label: qsTrId("strategy.innovator")}]
    }
    SettingsControls.Hint {
        visible: !policy.editor.mobile
        text: strategy.currentValue === "reader" ? qsTrId("strategy.readerHint")
              : strategy.currentValue === "innovator" ? qsTrId("strategy.innovatorHint")
              : qsTrId("strategy.translatorHint")
    }
    SettingsControls.Caption { visible: !policy.editor.mobile; text: qsTrId("settings.sourceTolerance"); Layout.topMargin: 6 }
    SettingsControls.Choice {
        editor: policy.editor
        id: tolerance
        visible: !policy.editor.mobile
        objectName: "sourceTolerance"
        heading: qsTrId("settings.sourceTolerance")
        selectedId: policy.editor.config.sourceTolerance
        model: [{id: "strict", label: qsTrId("tolerance.strict")},
                {id: "names", label: qsTrId("tolerance.names")},
                {id: "unchecked", label: qsTrId("tolerance.unchecked")}]
    }
    SettingsControls.Hint {
        visible: !policy.editor.mobile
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
    SettingsControls.Option {
        editor: policy.editor
        objectName: "allowOriginal"
        visible: policy.editor.mobile
        text: qsTrId("mobile.allowOriginal")
        checked: tolerance.currentValue === "unchecked"
        onToggled: tolerance.currentIndex = tolerance.indexOfValue(checked ? "unchecked" : "names")
    }
    SettingsControls.Hint { visible: !policy.editor.mobile; text: qsTrId("settings.reviewHint") }
}
