pragma ComponentBehavior: Bound
import QtQuick

// Each form owns its selections. Secrets stay in the password fields until submission.
QtObject {
    id: draft
    required property Controller controller
    required property var preset
    required property bool mobile
    required property bool advancedPage
    readonly property bool advanced: mobile && advancedPage
    required property bool compact
    required property Component choicePopup
    required property var translator
    required property var lexicon
    property bool dirty: false
    property bool submitting: false
    property string error: ""
    property string translationId: ""
    property string dictionaryId: ""
    property string sourceLanguage: ""
    property string language: ""
    property string offlineModel: ""
    property var models: ({})
    property var efforts: ({})
    signal reveal(Item field)
    signal switchPage()

    readonly property var config: {
        const saved = controller.preferences
        const options = !preset ? saved : Object.assign({}, saved, preset, {
            baseUrls: Object.assign({}, saved.baseUrls, preset.baseUrls || {})
        })
        if (!mobile)
            return options
        const named = service => Object.assign({}, service, {label: MobileStyle.serviceName(service)})
        return Object.assign({}, options, {
            translators: options.translators.map(named),
            dictionaries: options.dictionaries.map(named)
        })
    }
    readonly property bool offline: translator?.offline === true
    readonly property bool validModels: [translator, lexicon].every(service =>
        !service?.key || !service.inference || modelFor(service).trim().length > 0)
    readonly property bool usesKeys: !!translator?.key || !!lexicon?.key
    readonly property bool usesChatGpt: !!translator?.chatgpt || !!lexicon?.chatgpt
    readonly property bool multipleGroups: usesKeys && (usesChatGpt ||
        (!!translator?.key && !!lexicon?.key && translator.key !== lexicon.key))

    function edit() {
        error = ""
        dirty = true
    }
    function issue(message: string, field: Item) {
        if (!error) {
            error = message
            if (mobile && !field.visible)
                switchPage()
            Qt.callLater(reveal, field)
        }
    }
    function modelFor(service: var): string {
        return service ? models[service.id] ?? preset?.models?.[service.id] ?? service.model ?? "" : ""
    }
    function setModel(service: var, value: string) {
        models = Object.assign({}, models, { [service.id]: value })
    }
    function effortFor(service: var): string {
        return efforts[service?.id] || (preset?.translationId === service?.id && preset?.reasoningEffort)
                || service?.reasoningEffort || "default"
    }
    function setEffort(value: string) {
        efforts = Object.assign({}, efforts, { [translator.id]: value })
    }
    function reset() {
        translationId = ""
        dictionaryId = ""
        sourceLanguage = ""
        language = ""
        offlineModel = ""
        efforts = ({})
        models = ({})
        dirty = false
    }
}
