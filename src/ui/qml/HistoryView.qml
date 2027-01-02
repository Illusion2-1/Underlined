pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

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
    readonly property bool editing: editor.visible
    signal saved(double entryId)
    function edit(row: var) {
        editor.row = row
        original.text = row.source
        translation.text = row.translation
        editor.rating = row.rating
        failed = false
        editor.open()
    }
    function cancelEdit() { editor.close() }
    function feedback(row: var): string {
        if (!row)
            return ""
        return (row.edited ? qsTrId("history.edited") + "   ·   " : "")
                + (row.rating ? "★ " + row.rating + "/5" : qsTrId("history.unrated"))
    }
    PanelControls.Sheet {
        id: editor
        property var row: null
        property int rating: 0
        height: Math.min(560, (parent?.height || 580) - 24)
        padding: width < 430 ? 16 : 26
        onClosed: {
            row = null
            original.clear()
            translation.clear()
        }
        component Caption: Text {
            Layout.fillWidth: true
            color: DesktopStyle.soft
            font.pixelSize: DesktopStyle.body
            wrapMode: Text.Wrap
        }
        component Passage: TextArea {
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            selectByMouse: true
            font.pixelSize: DesktopStyle.field
            color: DesktopStyle.ink
            selectionColor: DesktopStyle.mark
            selectedTextColor: DesktopStyle.ink
            background: Rectangle {
                color: DesktopStyle.paper
                border.color: parent.activeFocus ? DesktopStyle.line : DesktopStyle.edge
            }
        }
        contentItem: ColumnLayout {
            spacing: 8
            Caption { text: qsTrId("history.source").arg(page.language(editor.row?.from || "")) }
            ScrollView {
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredHeight: 100
                Layout.minimumHeight: 38; clip: true
                Passage { id: original; objectName: "historyEditSource" }
            }
            Caption { text: qsTrId("history.translation").arg(page.language(editor.row?.target || "")) }
            ScrollView {
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredHeight: 120
                Layout.minimumHeight: 38; clip: true
                Passage { id: translation; objectName: "historyEditTranslation" }
            }
            RowLayout {
                spacing: 0
                Repeater {
                    model: 5
                    delegate: AbstractButton {
                        id: star
                        required property int index
                        objectName: "historyRating-" + (index + 1)
                        implicitWidth: 38; implicitHeight: 42
                        Accessible.name: qsTrId("history.rate").arg(index + 1)
                        contentItem: Text {
                            text: star.index < editor.rating ? "★" : "☆"
                            font.pixelSize: 24; color: DesktopStyle.ink
                            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle { color: star.visualFocus ? DesktopStyle.mark : "transparent" }
                        onClicked: editor.rating = editor.rating === index + 1 ? 0 : index + 1
                    }
                }
                Item { Layout.fillWidth: true }
                PanelControls.Action {
                    enabled: !!editor.rating
                    text: editor.rating ? qsTrId("history.resetRating") : qsTrId("history.unrated")
                    onClicked: editor.rating = 0
                }
            }
            Caption {
                text: page.failed ? qsTrId("history.error") : qsTrId("history.feedback")
                color: page.failed ? DesktopStyle.danger : DesktopStyle.soft
                font.pixelSize: DesktopStyle.small
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight; spacing: 20
                PanelControls.Action { text: qsTrId("glossary.cancel"); onClicked: editor.close() }
                PanelControls.Action {
                    objectName: "historyEditSave"
                    primary: true; text: qsTrId("glossary.save")
                    enabled: !!original.text.trim() && !!translation.text.trim()
                    onClicked: {
                        const id = editor.row.id
                        page.failed = !page.controller.updateHistory(id, original.text, translation.text, editor.rating)
                        if (!page.failed) {
                            page.saved(id)
                            editor.close()
                        }
                    }
                }
            }
        }
    }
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
