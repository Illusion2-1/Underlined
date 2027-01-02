import QtQuick
import QtQuick.Layouts

Item {
    id: page
    required property Controller controller
    property string searchText
    property bool pendingOnly: false
    readonly property var dataSet: controller.glossary
    readonly property var status: controller.glossaryStatus
    readonly property bool hasCandidates: dataSet.hasCandidates
    readonly property var book: dataSet.book
    readonly property var config: controller.preferences
    readonly property bool active: dataSet.active > 0
    readonly property bool chat: config.translationChatGpt
    readonly property var models: chat ? controller.chatgpt.models || []
        : controller.modelCatalogs[config.translationId]?.models || []
    readonly property bool chooseModel: chat || models.length > 0
    readonly property string target: config.targets.find(item => item.id === dataSet.language)?.label || dataSet.language
    readonly property string modelName: book.model || (chat ? controller.chatgpt.model || "ChatGPT" : config.model)
    readonly property string summary: target + "    ·    " + (dataSet.resolution
        ? qsTrId("glossary.auto").arg(book.threshold || 3).arg(modelName)
        : dataSet.discovery ? qsTrId("glossary.collectOnly") : qsTrId("glossary.readOnly"))
    readonly property var options: [{id: 0, name: qsTrId("glossary.off")}].concat(dataSet.books)
    readonly property var contextSources: [{id: 0, name: qsTrId("glossary.noCopy")}].concat(
        dataSet.books.filter(item => item.id !== dataSet.active))
    readonly property var filtered: {
        const key = searchText.trim().toLowerCase()
        return dataSet.entries.filter(row => (!pendingOnly || (!row.translation && !row.inheritedFrom)) &&
            (!key || row.source.toLowerCase().includes(key) ||
             (row.translations || row.translation).toLowerCase().includes(key)))
    }
    signal previewReady(var preview)
    signal feedbackMessage(string message, bool error)

    component TermList: ListView {
        required property GlossaryView view
        readonly property var rows: view.filtered
        property string previousFilter
        objectName: "termList"
        Layout.fillWidth: true; Layout.fillHeight: true
        clip: true; boundsBehavior: Flickable.StopAtBounds

        onRowsChanged: {
            // Replacing an array model resets ListView even for a single edited term.
            const filter = JSON.stringify([view.dataSet.active, view.dataSet.language,
                                           view.searchText, view.pendingOnly])
            const y = contentY
            model = rows
            if (filter !== previousFilter) {
                positionViewAtBeginning()
            } else if (y > contentY) {
                forceLayout()
                contentY = Math.min(y, contentY + Math.max(0, contentHeight - height))
            }
            previousFilter = filter
        }
    }

    function termStatus(entry: var): string {
        return entry.id === status.resolving ? qsTrId("glossary.working")
             : entry.inheritedFrom ? qsTrId("glossary.uses").arg(entry.inheritedFrom)
             : !entry.translation ? qsTrId("glossary.pending")
             : entry.automatic ? qsTrId("glossary.automatic") : qsTrId("glossary.manual")
    }
    function previewImport(file: url) {
        const preview = controller.previewGlossary(file)
        feedbackMessage(preview.error || "", !!preview.error)
        if (!preview.error)
            previewReady(preview)
    }
    function exportTo(file: url) {
        const error = controller.exportGlossary(file)
        feedbackMessage(error || qsTrId("glossary.exported"), !!error)
    }
}
