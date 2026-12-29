pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: page
    required property Controller controller
    required property string searchText
    readonly property var config: controller.historySettings
    property var rows: []
    readonly property var filtered: {
        const term = searchText.trim().toLowerCase()
        return term ? rows.filter(row => row.source.toLowerCase().includes(term)
                                     || row.translation.toLowerCase().includes(term)) : rows
    }
    readonly property string emptyText: !config.limit ? qsTrId("history.off")
        : rows.length ? qsTrId("history.noMatches") : qsTrId("history.empty")
    property bool failed: false
    function reload() {
        rows = visible ? controller.historyEntries() : []
    }
    function language(code: string): string {
        return controller.preferences.sources.find(option => option.id === code)?.label || code
    }
    Component.onCompleted: reload()
    onVisibleChanged: reload()
    Connections {
        target: page.controller
        function onHistoryChanged() { page.reload() }
    }
}
