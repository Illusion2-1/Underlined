pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: selection
    required property SettingsDraft editor
    readonly property bool mobile: editor.mobile
    property alias credentialSlot: slot
    readonly property var translator: editor.config.translators[provider.currentIndex]
    readonly property var lexicon: editor.offline ? null : editor.config.dictionaries[dictionary.currentIndex]
    readonly property var pair: languages.pair
    readonly property bool valid: provider.currentIndex >= 0
        && source.currentIndex >= 0 && language.currentIndex >= 0
        && (editor.offline ? !!pair : dictionary.currentIndex >= 0)

    TranslationLanguages {
        id: languages
        config: selection.editor.config
        offline: selection.editor.offline
        modelId: selection.editor.offlineModel || config.offlineModel
    }

    function values(): var {
        return {
            translationId: provider.currentValue, offlineModel: languages.modelId,
            sourceLanguage: editor.offline ? editor.config.sourceLanguage : source.currentValue,
            language: editor.offline ? editor.config.language : language.currentValue,
            dictionaryId: editor.offline ? editor.config.dictionaryId : dictionary.currentValue,
            ocr: ocr.currentValue, uiLanguage: uiLanguage.currentValue,
            closeOnClickOutside: closeOnClickOutside.checked
        }
    }

    Layout.fillWidth: true; Layout.preferredWidth: 1
    spacing: 0
    component Phrase: Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1
        visible: !selection.editor.advanced
        spacing: selection.mobile ? 0 : 22
    }
    Phrase {
        SettingsControls.Choice {
            editor: selection.editor
            phrase: qsTrId("prose.provider")
            id: provider
            heading: selection.mobile ? qsTrId("mobile.service") : qsTrId("settings.translator")
            objectName: "provider"
            model: selection.editor.config.translators
            selectedId: selection.editor.translationId || selection.editor.config.translationId
            onActivated: {
                selection.editor.translationId = currentValue
                if (selection.editor.usesKeys)
                    selection.editor.controller.prepareOnline()
            }
        }
        SettingsControls.Choice {
            editor: selection.editor
            phrase: qsTrId("prose.dictionary")
            id: dictionary
            heading: mobile ? qsTrId("settings.definition") : qsTrId("settings.dictionary")
            visible: !selection.editor.advanced && !selection.editor.offline
            objectName: "dictionary"
            model: selection.editor.config.dictionaries
            selectedId: selection.editor.dictionaryId || selection.editor.config.dictionaryId
            onActivated: {
                selection.editor.dictionaryId = currentValue
                if (selection.editor.usesKeys)
                    selection.editor.controller.prepareOnline()
            }
        }
    }
    SettingsControls.Divider { mobile: true; visible: selection.mobile && !selection.editor.advanced }
    Phrase {
        LanguageChoice {
            id: source
            editor: selection.editor
            phrase: qsTrId("prose.from")
            objectName: "sourceLanguage"
            heading: selection.mobile ? qsTrId("mobile.source") : qsTrId("settings.source")
            enabled: !editor.offline || !editor.controller.offline.active
            model: languages.sources
            selectedId: editor.offline ? languages.source : editor.sourceLanguage || languages.source
            onActivated: index => {
                if (editor.offline)
                    editor.offlineModel = languages.modelFor(true, model[index].id)
                else
                    editor.sourceLanguage = model[index].id
            }
        }
        LanguageChoice {
            editor: selection.editor
            phrase: qsTrId("prose.into")
            id: language
            heading: selection.mobile ? qsTrId("mobile.target") : qsTrId("settings.target")
            enabled: !editor.offline || !editor.controller.offline.active
            objectName: "language"
            model: languages.targets
            selectedId: editor.offline ? languages.target : editor.language || languages.target
            onActivated: index => {
                if (editor.offline)
                    editor.offlineModel = languages.modelFor(false, model[index].id)
                else
                    editor.language = model[index].id
            }
        }
    }
    SettingsControls.Hint {
        visible: selection.editor.offline && !selection.editor.advanced
        mobile: selection.mobile
        text: qsTrId("offline.languages")
    }
    ColumnLayout {
        id: slot
        visible: selection.mobile
        Layout.fillWidth: true
        Layout.preferredHeight: implicitHeight
        spacing: 0
    }
    Phrase {
        SettingsControls.Choice {
            editor: selection.editor
            phrase: qsTrId("prose.ocr")
            id: ocr
            heading: selection.mobile ? qsTrId("mobile.imageText") : qsTrId("settings.ocr")
            objectName: "ocr"
            model: selection.editor.config.ocrOptions
            selectedId: selection.editor.config.ocr
        }
        SettingsControls.Choice {
            editor: selection.editor
            phrase: qsTrId("prose.interface")
            id: uiLanguage
            heading: selection.mobile ? qsTrId("mobile.interface") : qsTrId("settings.interface")
            objectName: "uiLanguage"
            model: selection.editor.config.uiLanguages
            selectedId: selection.editor.config.uiLanguage
        }
    }
    SettingsControls.Option {
        editor: selection.editor
        id: closeOnClickOutside
        visible: !selection.editor.mobile
        objectName: "closeOnClickOutside"
        Layout.topMargin: 6
        checked: selection.editor.config.closeOnClickOutside
        text: qsTrId("settings.closeOnClickOutside")
    }
}
