pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

HistoryView {
    id: page
    searchText: search.text
    readonly property var entry: filtered[list.currentIndex] || null
    onSaved: id => {
        list.currentIndex = Math.max(0, filtered.findIndex(row => row.id === id))
    }
    onEntryChanged: detail.contentY = 0

    function showLatest() {
        search.clear()
        list.cancelFlick()
        list.forceLayout()
        list.currentIndex = list.count ? 0 : -1
        list.positionViewAtBeginning()
        detail.cancelFlick()
        detail.contentY = 0
    }

    component LabelText: Text {
        color: DesktopStyle.soft; font.pixelSize: 13
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    component Passage: TextEdit {
        Layout.fillWidth: true; Layout.preferredWidth: 1
        readOnly: true; selectByMouse: true
        wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText
        font.pixelSize: 22; color: DesktopStyle.ink
        selectionColor: DesktopStyle.mark; selectedTextColor: DesktopStyle.ink
    }
    RowLayout {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        spacing: 20
        LabelText {
            text: qsTrId("nav.history")
            font.pixelSize: DesktopStyle.heading; font.weight: Font.DemiBold; color: DesktopStyle.ink
        }
        LabelText { text: page.rows.length + " / " + page.config.limit }
        Item { Layout.fillWidth: true }
        PanelControls.Action {
            objectName: "historyPreview"
            enabled: page.config.available
            text: qsTrId("history.preview")
            onClicked: preview.open()
        }
        PanelControls.Action {
            objectName: "clearHistory"
            enabled: page.rows.length > 0
            text: qsTrId("history.clear"); danger: true
            onClicked: confirm.ask(0)
        }
        PanelControls.Action {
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
        text: qsTrId("history.error"); color: DesktopStyle.danger
    }
    RowLayout {
        anchors {
            left: parent.left; right: parent.right; bottom: parent.bottom
            top: error.visible ? error.bottom : header.bottom; topMargin: 14
        }
        spacing: 40
        Item {
            Layout.fillHeight: true
            Layout.preferredWidth: page.width * 0.36
            ColumnLayout {
                anchors.fill: parent
                spacing: 10
                PanelControls.Field {
                    id: search
                    objectName: "historySearch"
                    placeholderText: qsTrId("history.search")
                }
                ListView {
                    id: list
                    objectName: "historyList"
                    Layout.fillWidth: true; Layout.fillHeight: true
                    model: page.filtered
                    clip: true; spacing: 0
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: PanelControls.Bar {}
                    delegate: AbstractButton {
                        id: row
                        required property var modelData
                        required property int index
                        width: list.width; height: 64
                        hoverEnabled: true
                        verticalPadding: 7; rightPadding: 6
                        contentItem: ColumnLayout {
                            spacing: 4
                            LabelText {
                                Layout.fillWidth: true; Layout.preferredWidth: 1
                                text: row.modelData.source.replace(/\s+/g, " ")
                                color: DesktopStyle.ink; font.family: DesktopStyle.original; font.pixelSize: 16
                                PanelControls.Mark {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.paintedWidth; height: 25
                                    filled: row.ListView.isCurrentItem
                                    lined: filled || row.hovered || row.visualFocus
                                }
                            }
                            LabelText {
                                Layout.fillWidth: true; Layout.preferredWidth: 1
                                text: (row.modelData.rating ? "★ " + row.modelData.rating + "   " : "")
                                      + row.modelData.translation.replace(/\s+/g, " ")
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
        Item {
            Layout.fillHeight: true
            Layout.fillWidth: true
            LabelText {
                visible: !page.entry
                anchors.centerIn: parent
                text: page.emptyText
            }
            ColumnLayout {
                visible: !!page.entry
                anchors.fill: parent
                spacing: 16
                Flickable {
                    id: detail
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true; contentHeight: passages.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: PanelControls.Bar {}
                    ColumnLayout {
                        id: passages
                        width: detail.width - 12; spacing: 10
                        LabelText { text: qsTrId("history.source").arg(page.language(page.entry?.from || "")) }
                        Passage {
                            text: page.entry?.source || ""; color: DesktopStyle.soft
                            font.family: DesktopStyle.original; font.pixelSize: DesktopStyle.prose
                        }
                        SettingsControls.Divider {}
                        LabelText { text: qsTrId("history.translation").arg(page.language(page.entry?.target || "")) }
                        Passage { objectName: "historyTranslation"; text: page.entry?.translation || "" }
                        LabelText {
                            font.pixelSize: DesktopStyle.small
                            text: page.entry ? Qt.formatDateTime(page.entry.time, "yyyy-MM-dd  hh:mm")
                                  + "   ·   " + page.feedback(page.entry) : ""
                        }
                    }
                }
                RowLayout {
                    spacing: 16
                    PanelControls.Action {
                        objectName: "editHistory"
                        text: qsTrId("history.edit")
                        onClicked: page.edit(page.entry)
                    }
                    PanelControls.Action {
                        text: qsTrId("history.copy")
                        primary: true
                        onClicked: {
                            page.controller.copy(page.entry.translation)
                            page.failed = !page.controller.readHistory(page.entry.id)
                        }
                    }
                    Item { Layout.fillWidth: true }
                    PanelControls.Action {
                        text: qsTrId("glossary.delete"); danger: true
                        onClicked: confirm.ask(page.entry.id)
                    }
                }
            }
        }
    }

    component Heading: LabelText {
        Layout.fillWidth: true; wrapMode: Text.Wrap
        color: DesktopStyle.ink; font.pixelSize: DesktopStyle.prose; font.weight: Font.DemiBold
    }
    component Actions: RowLayout {
        Layout.alignment: Qt.AlignRight
        spacing: 20
    }
    PanelControls.Sheet {
        id: preview
        height: Math.min(630, parent.height - 24)
        onAboutToShow: inspector.begin(search.text)
        onClosed: inspector.reset()
        contentItem: ColumnLayout {
            spacing: 10
            Heading { text: qsTrId("history.preview") }
            HistoryPreview {
                id: inspector
                Layout.fillWidth: true; Layout.fillHeight: true
                controller: page.controller
            }
            PanelControls.Action {
                Layout.alignment: Qt.AlignRight
                objectName: "closeHistoryPreview"
                text: qsTrId("history.close")
                onClicked: preview.close()
            }
        }
    }
    PanelControls.Sheet {
        id: confirm
        property double entryId
        function ask(value: double) { entryId = value; open() }
        contentItem: ColumnLayout {
            spacing: 20
            Heading { text: confirm.entryId ? qsTrId("history.deleteOne") : qsTrId("history.deleteAll") }
            Actions {
                PanelControls.Action { text: qsTrId("glossary.cancel"); onClicked: confirm.close() }
                PanelControls.Action {
                    text: qsTrId("glossary.delete"); danger: true
                    onClicked: {
                        page.failed = !(confirm.entryId ? page.controller.removeHistory(confirm.entryId)
                                                         : page.controller.clearHistory())
                        confirm.close()
                    }
                }
            }
        }
    }
    PanelControls.Sheet {
        id: settings
        onAboutToShow: {
            limit.value = page.config.limit
            eviction.currentIndex = eviction.model.indexOf(page.config.eviction)
            allow.checked = page.config.allowModel
        }
        contentItem: ColumnLayout {
            spacing: 12
            Heading { text: qsTrId("history.settings") }
            RowLayout {
                LabelText { Layout.fillWidth: true; text: qsTrId("history.limit") }
                PanelControls.NumberField {
                    id: limit
                    objectName: "historyLimit"
                    from: 0; to: page.config.maximum; editable: true
                    Accessible.name: qsTrId("history.limit")
                }
            }
            RowLayout {
                LabelText { Layout.fillWidth: true; text: qsTrId("history.eviction") }
                PanelControls.Choice {
                    id: eviction
                    objectName: "historyEviction"
                    model: ["FIFO", "LRU", "LFU"]
                    implicitWidth: 144
                    heading: qsTrId("history.eviction")
                }
            }
            SettingsControls.Hint {
                text: qsTrId("history." + eviction.currentText) + " " + qsTrId("history.trim")
            }
            PanelControls.Check {
                id: allow
                objectName: "historyAllowModel"
                enabled: limit.value > 0
                text: qsTrId("history.allow")
            }
            SettingsControls.Hint { text: qsTrId("history.privacy") }
            Actions {
                PanelControls.Action { text: qsTrId("glossary.cancel"); onClicked: settings.close() }
                PanelControls.Action {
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
}
