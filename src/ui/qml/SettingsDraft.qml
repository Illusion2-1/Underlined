pragma ComponentBehavior: Bound
import QtQuick

// Each form owns its selections. Secrets stay in the password fields until submission.
QtObject {
    id: draft
    required property Controller controller
    required property var preset
    required property bool mobile
    required property bool compact
    required property Component choicePopup
    required property var translator
    required property var lexicon
    property bool dirty: false
    property bool submitting: false
    property string error: ""
    property string translationId: ""
    property string dictionaryId: ""
    property string offlineModel: ""
    property string modelName: config.model
    property var efforts: ({})
    signal reveal(Item field)

    readonly property var config: {
        const saved = controller.preferences
        if (!preset)
            return saved
        return Object.assign({}, saved, preset, {
            baseUrls: Object.assign({}, saved.baseUrls, preset.baseUrls || {})
        })
    }
    readonly property bool offline: translator?.offline === true
    readonly property bool inference: [translator, lexicon].some(service =>
                                       service?.key && service.inference)
    readonly property bool usesKeys: !!translator?.key || !!lexicon?.key
    readonly property bool usesChatGpt: !!translator?.chatgpt || !!lexicon?.chatgpt

    function edit() {
        error = ""
        dirty = true
    }
    function issue(message: string, field: Item) {
        if (!error) {
            error = message
            Qt.callLater(reveal, field)
        }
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
        offlineModel = ""
        efforts = ({})
        modelName = Qt.binding(() => draft.config.model)
        dirty = false
    }
}
