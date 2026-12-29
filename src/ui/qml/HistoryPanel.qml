pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: page
    required property Controller controller
    readonly property var config: controller.historySettings
    property var rows: []
    readonly property var filtered: {
        const term = search.text.trim().toLowerCase()
        return term ? rows.filter(row => row.source.toLowerCase().includes(term)
                                     || row.translation.toLowerCase().includes(term)) : rows
    }
    readonly property var entry: filtered[list.currentIndex] || null
    property bool failed: false
    function reload() {
        rows = visible ? controller.historyEntries() : []
    }
    function language(code: string): string {
        return controller.preferences.sources.find(option => option.id === code)?.label || code
    }
    onVisibleChanged: reload()
    onEntryChanged: detail.contentY = 0
    Connections {
        target: page.controller
        function onHistoryChanged() { page.reload() }
    }

    component LabelText: Text {
        color: "#68738a"; font.pixelSize: 13
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    component Action: Button {
        id: action
        property bool danger: false
        property bool primary: false
        implicitHeight: 36
        horizontalPadding: 14
        opacity: enabled ? 1 : 0.45
        background: Rectangle {
            radius: 9
            color: action.primary ? (action.hovered ? "#433acb" : "#5149dd")
                                  : action.hovered ? "#f1f0ff" : "white"
            border.color: action.primary || action.visualFocus ? "#5149dd" : "#dfe4ef"
        }
        contentItem: LabelText {
            text: action.text; font.weight: Font.DemiBold
            color: action.primary ? "white" : action.danger ? "#b53946" : "#5149dd"
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
    }
    component Panel: Rectangle {
        color: "white"; radius: 16; border.color: "#dfe4ee"
        Layout.fillHeight: true
    }
    component Passage: TextEdit {
        Layout.fillWidth: true; Layout.preferredWidth: 1
        readOnly: true; selectByMouse: true
        wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText
        font.pixelSize: 16; color: "#202a42"
    }
    RowLayout {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        spacing: 10
        LabelText {
            text: qsTrId("nav.history")
            font.pixelSize: 21; font.bold: true; color: "#202a42"
        }
        LabelText { text: page.rows.length + " / " + page.config.limit }
        Item { Layout.fillWidth: true }
        Action {
            objectName: "historyPreview"
            enabled: page.config.available
            text: qsTrId("history.preview")
            onClicked: preview.open()
        }
        Action {
            objectName: "clearHistory"
            enabled: page.rows.length > 0
            text: qsTrId("history.clear"); danger: true
            onClicked: confirm.ask(0)
        }
        Action {
            objectName: "historySettings"
            text: qsTrId("history.settings")
            enabled: !page.controller.keyringBusy
            onClicked: settings.open()
        }
    }
    LabelText {
        id: error
        anchors { left: parent.left; top: header.bottom; topMargin: 8 }
        visible: !page.config.available || page.failed
        text: qsTrId("history.error"); color: "#b53946"
    }
    RowLayout {
        anchors {
            left: parent.left; right: parent.right; bottom: parent.bottom
            top: error.visible ? error.bottom : header.bottom; topMargin: 14
        }
        spacing: 14
        Panel {
            Layout.preferredWidth: page.width * 0.38
            ColumnLayout {
                anchors { fill: parent; margins: 12 }
                spacing: 10
                TextField {
                    id: search
                    objectName: "historySearch"
                    Layout.fillWidth: true; implicitHeight: 38
                    leftPadding: 12; selectByMouse: true
                    placeholderText: qsTrId("history.search")
                    color: "#202a42"; placeholderTextColor: "#8590a6"
                    background: Rectangle {
                        radius: 9; color: "#f9fafe"; border.color: search.activeFocus ? "#5149dd" : "#dfe4ef"
                    }
                }
                ListView {
                    id: list
                    objectName: "historyList"
                    Layout.fillWidth: true; Layout.fillHeight: true
                    model: page.filtered
                    clip: true; spacing: 4
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    delegate: AbstractButton {
                        id: row
                        required property var modelData
                        required property int index
                        width: list.width; height: 76
                        padding: 11
                        background: Rectangle {
                            radius: 10
                            color: row.ListView.isCurrentItem ? "#efeeff" : row.hovered ? "#f5f7fb" : "white"
                        }
                        contentItem: ColumnLayout {
                            spacing: 4
                            LabelText {
                                Layout.fillWidth: true; Layout.preferredWidth: 1
                                text: row.modelData.source.replace(/\s+/g, " ")
                                color: row.ListView.isCurrentItem ? "#5149dd" : "#202a42"
                                font.pixelSize: 15; font.weight: Font.DemiBold
                            }
                            LabelText {
                                Layout.fillWidth: true; Layout.preferredWidth: 1
                                text: row.modelData.translation.replace(/\s+/g, " ")
                            }
                        }
                        onClicked: {
                            list.currentIndex = index
                            page.failed = !page.controller.readHistory(modelData.id)
                        }
                    }
                }
            }
        }
        Panel {
            Layout.fillWidth: true
            LabelText {
                visible: !page.entry
                anchors.centerIn: parent
                text: !page.config.limit ? qsTrId("history.off")
                      : page.rows.length ? qsTrId("history.noMatches") : qsTrId("history.empty")
            }
            ColumnLayout {
                visible: !!page.entry
                anchors { fill: parent; margins: 20 }
                spacing: 16
                LabelText {
                    Layout.fillWidth: true
                    text: page.entry ? Qt.formatDateTime(page.entry.time, "yyyy-MM-dd  hh:mm") : ""
                }
                Flickable {
                    id: detail
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true; contentHeight: passages.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    ColumnLayout {
                        id: passages
                        width: detail.width - 12; spacing: 10
                        LabelText { text: qsTrId("history.source").arg(page.language(page.entry?.from || "")) }
                        Passage { text: page.entry?.source || ""; color: "#475571" }
                        SettingsControls.Divider {}
                        LabelText { text: qsTrId("history.translation").arg(page.language(page.entry?.target || "")) }
                        Passage { objectName: "historyTranslation"; text: page.entry?.translation || "" }
                    }
                }
                RowLayout {
                    Action {
                        text: qsTrId("glossary.delete"); danger: true
                        onClicked: confirm.ask(page.entry.id)
                    }
                    Item { Layout.fillWidth: true }
                    Action {
                        text: qsTrId("history.copy")
                        primary: true
                        onClicked: {
                            page.controller.copy(page.entry.translation)
                            page.failed = !page.controller.readHistory(page.entry.id)
                        }
                    }
                }
            }
        }
    }

    component HistoryDialog: Dialog {
        id: sheet
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true; padding: 22
        // Keep the Basic controls and their popup on the same light palette as the sheet.
        palette.window: "white"; palette.base: "white"
        palette.text: "#202a42"; palette.windowText: "#202a42"; palette.buttonText: "#202a42"
        palette.disabled.windowText: "#68738a"
        palette.dark: "#475571"; palette.mid: "#aab5cd"
        palette.light: "#efeeff"; palette.midlight: "#dedbff"
        palette.highlight: "#5149dd"; palette.highlightedText: "white"
        background: Rectangle { radius: 16; color: "white"; border.color: "#dfe4ee" }
        header: LabelText {
            padding: 22; bottomPadding: 0
            color: "#202a42"; font.pixelSize: 17; font.bold: true
            text: sheet.title
        }
    }
    component Actions: DialogButtonBox {
        background: null
        horizontalPadding: 22; topPadding: 0; bottomPadding: 22; spacing: 10
    }
    HistoryDialog {
        id: preview
        title: qsTrId("history.preview")
        implicitWidth: 620
        height: Math.min(630, page.height + 32)
        onOpened: inspector.begin(search.text)
        onClosed: inspector.reset()
        contentItem: HistoryPreview {
            id: inspector
            controller: page.controller
        }
        footer: Actions {
            Action {
                objectName: "closeHistoryPreview"
                text: qsTrId("history.close")
                onClicked: preview.close()
            }
        }
    }
    HistoryDialog {
        id: confirm
        property double entryId
        function ask(value: double) { entryId = value; open() }
        title: entryId ? qsTrId("history.deleteOne") : qsTrId("history.deleteAll")
        footer: Actions {
            Action { text: qsTrId("glossary.cancel"); onClicked: confirm.close() }
            Action {
                text: qsTrId("glossary.delete"); danger: true
                onClicked: {
                    page.failed = !(confirm.entryId ? page.controller.removeHistory(confirm.entryId)
                                                     : page.controller.clearHistory())
                    confirm.close()
                }
            }
        }
    }
    HistoryDialog {
        id: settings
        implicitWidth: 456
        title: qsTrId("history.settings")
        onAboutToShow: {
            limit.value = page.config.limit
            eviction.currentIndex = eviction.model.indexOf(page.config.eviction)
            allow.checked = page.config.allowModel
        }
        contentItem: ColumnLayout {
            spacing: 12
            RowLayout {
                LabelText { Layout.fillWidth: true; text: qsTrId("history.limit") }
                SpinBox {
                    id: limit
                    objectName: "historyLimit"
                    from: 0; to: page.config.maximum; editable: true
                    implicitWidth: 144; implicitHeight: 38
                    Accessible.name: qsTrId("history.limit")
                    background: Rectangle { radius: 9; color: "#f9fafe"; border.color: "#dfe4ef" }
                    up.indicator: LabelText {
                        x: limit.width - width; width: 38; height: limit.height
                        text: "+"; color: "#5149dd"; font.pixelSize: 20
                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                    }
                    down.indicator: LabelText {
                        width: 38; height: limit.height
                        text: "−"; color: "#5149dd"; font.pixelSize: 20
                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                    }
                }
            }
            RowLayout {
                LabelText { Layout.fillWidth: true; text: qsTrId("history.eviction") }
                ComboBox {
                    id: eviction
                    objectName: "historyEviction"
                    model: ["FIFO", "LRU", "LFU"]
                    palette.highlightedText: "#433acb"
                    implicitWidth: 144; implicitHeight: 38
                    Accessible.name: qsTrId("history.eviction")
                    leftPadding: 12
                    background: Rectangle { radius: 9; color: "#f9fafe"; border.color: "#dfe4ef" }
                }
            }
            SettingsControls.Hint {
                text: qsTrId("history." + eviction.currentText) + " " + qsTrId("history.trim")
            }
            CheckBox {
                id: allow
                objectName: "historyAllowModel"
                enabled: limit.value > 0
                text: qsTrId("history.allow")
            }
            SettingsControls.Hint { text: qsTrId("history.privacy") }
        }
        footer: Actions {
            Action { text: qsTrId("glossary.cancel"); onClicked: settings.close() }
            Action {
                objectName: "historySave"
                primary: true
                text: qsTrId("glossary.save")
                enabled: !page.controller.keyringBusy
                onClicked: {
                    page.failed = !page.controller.setHistory(limit.value, eviction.currentText, allow.checked && limit.value > 0)
                    settings.close()
                }
            }
        }
    }
}
