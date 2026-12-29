pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: selection
    required property SettingsDraft editor
    readonly property bool mobile: editor.mobile
    property alias credentialSlot: slot
    readonly property bool compact: !editor.mobile && choices.height < 490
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

    Layout.fillHeight: true
    radius: mobile ? 0 : 17; color: mobile ? "transparent" : "white"
    border.color: "#dfe4ee"; border.width: mobile ? 0 : 1
    Layout.preferredWidth: selection.editor.mobile ? 1 : Math.max(264, parent.width * 0.38)
    Layout.fillWidth: selection.editor.mobile
    implicitHeight: mobile ? form.implicitHeight : 0
    SettingsControls.Option {
        editor: selection.editor
        id: closeOnClickOutside
        visible: !selection.editor.mobile
        objectName: "closeOnClickOutside"
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 20 }
        checked: selection.editor.config.closeOnClickOutside
        text: qsTrId("settings.closeOnClickOutside")
    }
    Flickable {
        id: choices
        anchors {
            left: parent.left; right: parent.right; top: parent.top
            bottom: selection.mobile ? parent.bottom : closeOnClickOutside.top; margins: selection.mobile ? 0 : 20
        }
        interactive: !selection.editor.mobile
        contentHeight: form.implicitHeight
        clip: interactive
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { visible: choices.interactive }
        GridLayout {
            id: form
            columns: 1
            columnSpacing: 10
            width: choices.width
            readonly property int sectionMargin: selection.editor.mobile ? 0 : selection.compact ? 2 : 9
            rowSpacing: selection.mobile ? 0 : selection.compact ? 3 : 7
            SettingsControls.Caption {
                visible: !selection.mobile
                text: qsTrId("settings.translator")
            }
            SettingsControls.Choice {
                editor: selection.editor
                id: provider
                visible: !selection.editor.advanced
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
            SettingsControls.Caption {
                visible: !selection.mobile && !selection.editor.offline
                text: qsTrId("settings.dictionary")
                Layout.topMargin: form.sectionMargin
            }
            SettingsControls.Choice {
                editor: selection.editor
                id: dictionary
                heading: qsTrId("settings.definition")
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
            SettingsControls.Divider {
                visible: !selection.editor.advanced
                mobile: selection.mobile
                Layout.columnSpan: form.columns
                Layout.topMargin: mobile ? -1 : form.sectionMargin
                Layout.bottomMargin: form.sectionMargin
            }
            SettingsControls.Caption {
                visible: !selection.mobile
                text: qsTrId("settings.source")
            }
            LanguageChoice {
                id: source
                editor: selection.editor
                objectName: "sourceLanguage"
                heading: selection.mobile ? qsTrId("mobile.source") : qsTrId("settings.source")
                visible: !editor.advanced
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
            SettingsControls.Caption {
                visible: !selection.mobile
                text: qsTrId("settings.target")
                Layout.topMargin: form.sectionMargin
            }
            LanguageChoice {
                editor: selection.editor
                id: language
                heading: selection.mobile ? qsTrId("mobile.target") : qsTrId("settings.target")
                visible: !editor.advanced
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
            SettingsControls.Caption {
                visible: !selection.mobile
                text: qsTrId("settings.ocr")
                Layout.topMargin: form.sectionMargin
            }
            SettingsControls.Choice {
                editor: selection.editor
                id: ocr
                visible: !selection.editor.advanced
                heading: selection.mobile ? qsTrId("mobile.imageText") : qsTrId("settings.ocr")
                objectName: "ocr"
                model: selection.editor.config.ocrOptions
                selectedId: selection.editor.config.ocr
            }
            SettingsControls.Caption {
                visible: !selection.mobile
                text: qsTrId("settings.interface")
                Layout.topMargin: form.sectionMargin
            }
            SettingsControls.Choice {
                editor: selection.editor
                id: uiLanguage
                visible: !selection.editor.advanced
                heading: selection.mobile ? qsTrId("mobile.interface") : qsTrId("settings.interface")
                objectName: "uiLanguage"
                model: selection.editor.config.uiLanguages
                selectedId: selection.editor.config.uiLanguage
            }
        }
    }
}
