import QtQuick

// The settings draft and the quick switches resolve the same language choices.
QtObject {
    required property var config
    property bool offline: config.offline
    property string modelId: config.offlineModel
    readonly property var pair: config.offlineModels.find(item => item.id === modelId)
    readonly property var sources: offline ? supported("source") : config.sources
    readonly property var targets: offline ? supported("target") : config.targets
    readonly property string source: offline ? pair?.source || "" : config.sourceLanguage
    readonly property string target: offline ? pair?.target || "" : config.language
    readonly property string sourceName: sources.find(item => item.id === source)?.label || source
    readonly property string targetName: targets.find(item => item.id === target)?.label || target

    function supported(side: string): var {
        const ids = new Set(config.offlineModels.map(model => model[side]))
        return config.targets.filter(item => ids.has(item.id))
    }

    function modelFor(isSource: bool, id: string): string {
        const side = isSource ? "source" : "target"
        const other = isSource ? "target" : "source"
        const models = config.offlineModels.filter(model => model[side] === id)
        // Keep the other language if possible, then prefer reversing the current direction.
        return models.find(model => model[other] === pair?.[other])?.id
            || models.find(model => model[other] === pair?.[side])?.id || models[0]?.id || ""
    }
}
