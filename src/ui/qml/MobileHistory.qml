pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

HistoryView {
    id: page
    signal back()
    searchText: search.text
    property var entry: null
    property bool previewing: false
    readonly property MobileHistorySettings settings: settingsLoader.item as MobileHistorySettings
    readonly property bool dirty: editing || !!settings?.dirty
    onSaved: id => entry = rows.find(row => row.id === id) || null
    readonly property bool browsing: !entry && !previewing && !settingsLoader.active

    function goBack(): bool {
        if (editing)
            cancelEdit()
        else if (confirm.visible)
            confirm.close()
        else if (settings)
            settings.cancel()
        else if (previewing) {
            preview.reset()
            previewing = false
        } else if (entry)
            entry = null
        else
            return false
        return true
    }

    component Note: Text {
        Layout.fillWidth: true; Layout.preferredWidth: 1
        textFormat: Text.PlainText; wrapMode: Text.Wrap
        font.pixelSize: 14; color: MobileStyle.soft
    }
    ColumnLayout {
        anchors.fill: parent
        visible: !settingsLoader.active
        spacing: 0
        RowLayout {
            Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8
            Layout.preferredHeight: 56; spacing: 0
            MobileButton { glyph: "back"; text: qsTrId("mobile.back"); onClicked: page.back() }
            Text {
                Layout.fillWidth: true
                text: page.previewing ? qsTrId("history.preview") : qsTrId("nav.history")
                elide: Text.ElideRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                font.pixelSize: MobileStyle.title; font.weight: Font.DemiBold; color: MobileStyle.ink
            }
            MobileButton {
                objectName: "historyPreview"
                visible: page.browsing; enabled: page.config.available
                glyph: ""; labeled: true; text: qsTrId("history.preview")
                onClicked: {
                    InputMethod.hide()
                    page.previewing = true
                    preview.begin(search.text)
                }
            }
            MobileButton {
                objectName: "historySettings"
                visible: page.browsing
                glyph: "settings"; text: qsTrId("history.settings")
                onClicked: { InputMethod.hide(); settingsLoader.active = true }
            }
            MobileButton {
                objectName: "editHistory"
                visible: !!page.entry
                glyph: "edit"; text: qsTrId("history.edit")
                onClicked: page.edit(page.entry)
            }
            MobileButton {
                objectName: "deleteHistory"
                visible: !!page.entry
                glyph: "delete"; text: qsTrId("glossary.delete"); ink: MobileStyle.danger
                onClicked: confirm.show(qsTrId("history.deleteOne"), [
                    {id: "delete", label: qsTrId("glossary.delete"), danger: true, glyph: "delete"},
                    {id: "cancel", label: qsTrId("glossary.cancel")}
                ], "")
            }
        }
        Note {
            visible: !page.config.available || page.failed
            Layout.leftMargin: MobileStyle.gutter; Layout.rightMargin: MobileStyle.gutter; Layout.bottomMargin: 8
            text: qsTrId("history.error"); color: MobileStyle.danger
        }
        TextField {
            id: search
            objectName: "historySearch"
            visible: page.browsing
            Layout.fillWidth: true; Layout.leftMargin: 12; Layout.rightMargin: 12; Layout.bottomMargin: 10
            implicitHeight: 48; leftPadding: 14; rightPadding: 14
            placeholderText: qsTrId("history.search")
            color: MobileStyle.ink; placeholderTextColor: MobileStyle.hint; font.pixelSize: MobileStyle.body
            background: Rectangle { radius: 14; color: MobileStyle.paper }
            onAccepted: InputMethod.hide()
            onTextChanged: Qt.callLater(list.positionViewAtBeginning)
        }
        ListView {
            id: list
            objectName: "historyList"
            visible: page.browsing
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true; reuseItems: true; boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}
            model: page.filtered
            onDraggingChanged: if (dragging) InputMethod.hide()
            header: Note {
                width: list.width; leftPadding: MobileStyle.gutter; rightPadding: MobileStyle.gutter; bottomPadding: 10
                text: list.count ? list.count + " / " + page.config.limit : page.emptyText
            }
            delegate: AbstractButton {
                id: row
                required property var modelData
                objectName: "historyRow-" + modelData.id
                width: list.width; height: 106; horizontalPadding: MobileStyle.gutter
                background: SettingsControls.Surface { pressed: row.down || row.visualFocus }
                contentItem: RowLayout {
                    ColumnLayout {
                        spacing: 4
                        Note {
                            text: Qt.formatDateTime(row.modelData.time, "yyyy-MM-dd  hh:mm") + "   ·   "
                                  + page.language(row.modelData.target)
                                  + (row.modelData.rating ? "   ★ " + row.modelData.rating : "")
                            elide: Text.ElideRight; maximumLineCount: 1
                        }
                        Note {
                            text: row.modelData.source.replace(/\s+/g, " ")
                            font.pixelSize: MobileStyle.body; elide: Text.ElideRight; maximumLineCount: 1
                        }
                        Note {
                            text: row.modelData.translation.replace(/\s+/g, " ")
                            color: MobileStyle.ink; font.pixelSize: MobileStyle.body; font.weight: Font.DemiBold
                            elide: Text.ElideRight; maximumLineCount: 1
                        }
                    }
                    MobileIcon { name: "next"; size: 18; color: MobileStyle.hint }
                }
                onClicked: {
                    InputMethod.hide()
                    page.entry = modelData
                    page.failed = !page.controller.readHistory(modelData.id)
                    detail.contentY = 0
                    copied.stop()
                }
            }
        }
        MobilePaper {
            visible: !!page.entry
            Layout.fillWidth: true; Layout.fillHeight: true
            stage: true
            Flickable {
                id: detail
                anchors.fill: parent
                clip: true; contentHeight: passages.implicitHeight + 40
                boundsBehavior: Flickable.StopAtBounds
                ScrollIndicator.vertical: ScrollIndicator {}
                ColumnLayout {
                    id: passages
                    x: MobileStyle.gutter; y: 20; width: detail.width - 2 * x; spacing: 12
                    Note { text: page.entry ? Qt.formatDateTime(page.entry.time, "yyyy-MM-dd  hh:mm")
                                               + "   ·   " + page.feedback(page.entry) : "" }
                    Note { text: qsTrId("history.source").arg(page.language(page.entry?.from || "")) }
                    Note {
                        text: page.entry?.source || ""; font.pixelSize: MobileStyle.readingLong
                        lineHeight: 1.25
                    }
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: MobileStyle.line }
                    Note { text: qsTrId("history.translation").arg(page.language(page.entry?.target || "")) }
                    Note {
                        objectName: "historyTranslation"
                        text: page.entry?.translation || ""; color: MobileStyle.ink
                        font.pixelSize: MobileStyle.readingLong; lineHeight: 1.25
                    }
                }
            }
        }
        MobileButton {
            objectName: "copyHistory"
            visible: !!page.entry
            Layout.alignment: Qt.AlignRight; Layout.rightMargin: 12
            Layout.topMargin: 8; Layout.bottomMargin: 8
            glyph: copied.running ? "check" : "copy"; labeled: true; primary: true
            text: copied.running ? qsTrId("mobile.copied") : qsTrId("history.copy")
            onClicked: {
                page.controller.copy(page.entry.translation)
                page.failed = !page.controller.readHistory(page.entry.id)
                copied.restart()
            }
            Timer { id: copied; interval: 1600 }
        }
        HistoryPreview {
            id: preview
            visible: page.previewing
            Layout.fillWidth: true; Layout.fillHeight: true
            Layout.leftMargin: 12; Layout.rightMargin: 12; Layout.bottomMargin: 8
            mobile: true; controller: page.controller
        }
    }
    MobileSheet {
        id: confirm
        objectName: "historyDeleteConfirm"
        onChosen: id => {
            if (id === "delete" && page.entry) {
                page.failed = !page.controller.removeHistory(page.entry.id)
                if (!page.failed)
                    page.entry = null
            }
        }
    }
    Loader {
        id: settingsLoader
        active: false; anchors.fill: parent
        sourceComponent: MobileHistorySettings {
            view: page
            onDone: settingsLoader.active = false
        }
    }
}
