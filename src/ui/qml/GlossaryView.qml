pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Dialogs

Item {
    id: page
    required property Controller controller
    property string searchText
    property bool pendingOnly: false
    readonly property var dataSet: controller.glossary
    readonly property var status: controller.glossaryStatus
    readonly property bool hasCandidates: dataSet.resolution && dataSet.entries.some(row =>
        !row.translation && !row.inheritedFrom && row.contextCount >= book.threshold)
    readonly property var book: dataSet.book
    readonly property var config: controller.preferences
    readonly property bool active: dataSet.active > 0
    readonly property bool chat: config.translationChatGpt
    readonly property string target: config.targets.find(item => item.id === dataSet.language)?.label || dataSet.language
    readonly property string modelName: book.model || (chat ? controller.chatgpt.model || "ChatGPT" : config.model)
    readonly property string summary: target + "    ·    " + (dataSet.resolution
        ? qsTrId("glossary.auto").arg(book.threshold || 3).arg(modelName)
        : dataSet.discovery ? qsTrId("glossary.collectOnly") : qsTrId("glossary.readOnly"))
    readonly property var options: [{id: 0, name: qsTrId("glossary.off")}].concat(dataSet.books)
    readonly property var filtered: {
        const key = searchText.trim().toLowerCase()
        return dataSet.entries.filter(row => (!pendingOnly || (!row.translation && !row.inheritedFrom)) &&
            (!key || row.source.toLowerCase().includes(key) || row.translation.toLowerCase().includes(key)))
    }
    signal previewReady(var preview)
    signal feedbackMessage(string message, bool error)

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
    function chooseImport() { openFile.open() }
    function chooseExport() {
        saveFile.selectedFile = controller.glossaryExportUrl()
        saveFile.open()
    }
    FileDialog {
        id: openFile
        objectName: "openGlossaryFile"
        title: qsTrId("glossary.importTitle")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTrId("glossary.fileFilter")]
        onAccepted: page.previewImport(selectedFile)
    }
    FileDialog {
        id: saveFile
        objectName: "saveGlossaryFile"
        title: qsTrId("glossary.exportTitle")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTrId("glossary.fileFilter")]
        // Android returns an opaque document URI, not a filename to append an extension to.
        defaultSuffix: Qt.platform.os === "android" ? "" : "json"
        onAccepted: {
            const error = page.controller.exportGlossary(selectedFile)
            page.feedbackMessage(error || qsTrId("glossary.exported"), !!error)
        }
    }
}
