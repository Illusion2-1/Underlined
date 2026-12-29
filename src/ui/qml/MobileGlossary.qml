pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

GlossaryView {
    id: page
    required property var mobile
    property int documentBook: -1
    signal back()
    property var candidate: null
    property var draft: null
    readonly property bool editing: !!draft
    readonly property MobileGlossaryEditor editor: editLoader.item as MobileGlossaryEditor
    searchText: search.text
    pendingOnly: pending.checked
    onPreviewReady: preview => edit(true, preview)
    onFeedbackMessage: (message, error) => {
        feedback.text = message
        feedback.color = error ? MobileStyle.danger : MobileStyle.done
        timeout.restart()
        Qt.callLater(list.positionViewAtBeginning)
    }

    function chooseDocument(saving: bool) {
        documentBook = dataSet.active
        mobile.pickGlossary(saving ? controller.glossaryExportUrl() : "")
    }
    Connections {
        target: page.mobile
        function onGlossaryDocument(saving: bool, file: url) {
            // A share intent can close this page while the system picker is open.
            const book = page.documentBook
            page.documentBook = -1
            if (book !== page.dataSet.active)
                return
            if (saving)
                page.exportTo(file)
            else
                page.previewImport(file)
        }
    }
    function edit(whole: bool, item: var) {
        InputMethod.hide()
        draft = {whole, item}
    }
    function collect(source: string, translation: string) {
        const valid = source.length <= 160 && !/[\r\n]/.test(source)
        candidate = {source: valid ? source : "",
                     translation: valid && translation.length <= 320 && !/[\r\n]/.test(translation) ? translation : ""}
        if (active)
            addTerm()
    }
    function addTerm() {
        const existing = candidate && dataSet.entries.find(row => row.source === candidate.source)
        edit(false, existing || candidate || {})
        candidate = null
    }
    function switched() {
        search.clear()
        pending.checked = false
        Qt.callLater(list.positionViewAtBeginning)
        if (candidate && active)
            addTerm()
    }
    function finish() {
        InputMethod.hide()
        if (draft.item.termCount !== undefined)
            controller.discardGlossaryImport()
        draft = null
    }
    function goBack(): bool {
        if (actions.visible)
            actions.close()
        else if (editor)
            editor.cancel()
        else
            return false
        return true
    }
    component Note: Text {
        Layout.fillWidth: true
        textFormat: Text.PlainText; wrapMode: Text.Wrap
        font.pixelSize: 14; lineHeight: 1.18; color: MobileStyle.soft
    }
    ColumnLayout {
        anchors.fill: parent
        visible: !page.editing
        spacing: 0
        RowLayout {
            Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8
            Layout.preferredHeight: 56; spacing: 0
            MobileButton { glyph: "back"; text: qsTrId("mobile.back"); onClicked: page.back() }
            Text {
                Layout.fillWidth: true
                text: qsTrId("nav.glossary"); elide: Text.ElideRight
                font.pixelSize: MobileStyle.title; font.weight: Font.DemiBold; color: MobileStyle.ink
            }
            MobileButton {
                objectName: "newTerm"
                visible: page.active
                glyph: "add"; text: qsTrId("glossary.add"); ink: MobileStyle.accent
                onClicked: page.addTerm()
            }
            MobileButton {
                objectName: "glossaryActions"
                visible: page.active
                glyph: "more"; text: qsTrId("mobile.glossaryActions")
                onClicked: actions.manage()
            }
        }
        RowLayout {
            visible: page.dataSet.books.length > 0 && !(search.activeFocus && page.height < 300)
            Layout.fillWidth: true; Layout.leftMargin: 12; Layout.rightMargin: 12
            Layout.bottomMargin: 8
            AbstractButton {
                id: picker
                objectName: "glossaryPicker"
                Layout.fillWidth: true; Layout.preferredWidth: 1
                implicitHeight: 48; leftPadding: 12; rightPadding: 12
                text: page.book.name || qsTrId("glossary.off")
                Accessible.name: qsTrId("glossary.active") + " " + text
                background: Rectangle { radius: 14; color: picker.down ? MobileStyle.line : MobileStyle.paper }
                contentItem: RowLayout {
                    MobileIcon { name: "book"; color: MobileStyle.accent; size: 20 }
                    Text {
                        Layout.fillWidth: true
                        text: picker.text; textFormat: Text.PlainText; elide: Text.ElideRight
                        color: MobileStyle.ink; font.pixelSize: MobileStyle.body
                    }
                    MobileIcon { name: "down"; color: MobileStyle.soft; size: 18 }
                }
                onClicked: actions.books()
            }
            MobileButton {
                visible: page.active; objectName: "editGlossary"
                glyph: "edit"; text: qsTrId("glossary.edit")
                onClicked: page.edit(true, page.book)
            }
        }
        RowLayout {
            visible: page.active
            Layout.fillWidth: true; Layout.leftMargin: 12; Layout.rightMargin: 12; Layout.bottomMargin: 6
            TextField {
                id: search
                objectName: "termSearch"
                Layout.fillWidth: true; Layout.preferredWidth: 1
                implicitHeight: 48; leftPadding: 12; rightPadding: 12
                placeholderText: qsTrId("mobile.termSearch")
                font.pixelSize: MobileStyle.body; color: MobileStyle.ink; placeholderTextColor: MobileStyle.hint
                background: Rectangle { radius: 14; color: MobileStyle.paper }
                onAccepted: InputMethod.hide()
                onTextChanged: Qt.callLater(list.positionViewAtBeginning)
            }
            CheckBox {
                id: pending
                objectName: "onlyPending"
                implicitHeight: 48
                text: qsTrId("glossary.onlyPending")
                font.pixelSize: 14; palette.text: MobileStyle.ink
                indicator: Rectangle {
                    x: pending.leftPadding; anchors.verticalCenter: parent.verticalCenter
                    implicitWidth: 20; implicitHeight: 20; radius: 6
                    border.color: pending.checked ? MobileStyle.accent : MobileStyle.faint
                    color: pending.checked ? MobileStyle.accent : MobileStyle.paper
                    MobileIcon {
                        visible: pending.checked; anchors.centerIn: parent
                        name: "check"; size: 18; color: MobileStyle.paper
                    }
                }
                onToggled: Qt.callLater(list.positionViewAtBeginning)
            }
        }
        Note {
            id: feedback
            objectName: "glossaryFeedback"
            Layout.leftMargin: 20; Layout.rightMargin: 20
            visible: !!text
            Timer { id: timeout; interval: 6000; onTriggered: feedback.text = "" }
        }
        ListView {
            id: list
            objectName: "termList"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true; boundsBehavior: Flickable.StopAtBounds
            model: page.filtered
            ScrollIndicator.vertical: ScrollIndicator {}
            header: ColumnLayout {
                width: list.width - 40; x: 20; spacing: 8
                // A newly activated book can wrap onto extra lines after the list resets.
                onHeightChanged: if (list.contentY < y + height) Qt.callLater(list.positionViewAtBeginning)
                Note { visible: !!text; text: page.status.error; color: MobileStyle.danger }
                Note {
                    visible: !page.active; Layout.topMargin: 16
                    text: qsTrId("glossary.intro")
                    font.pixelSize: MobileStyle.title; font.weight: Font.DemiBold; color: MobileStyle.ink
                }
                Note { visible: !page.active; text: qsTrId("glossary.help") }
                MobileButton {
                    objectName: "newGlossary"
                    visible: !page.active; Layout.topMargin: 12
                    glyph: "add"; text: qsTrId("glossary.create"); labeled: true; primary: true
                    onClicked: page.edit(true, {})
                }
                MobileButton {
                    objectName: "importGlossary"
                    visible: !page.active
                    glyph: ""; text: qsTrId("glossary.importTitle"); labeled: true
                    onClicked: page.chooseDocument(false)
                }
                Note {
                    visible: page.active
                    text: qsTrId("glossary.count").arg(list.count) + "  ·  " + page.summary
                    color: MobileStyle.accent; topPadding: 4; bottomPadding: 8
                }
                MobileButton {
                    objectName: "resolveTerms"
                    visible: page.hasCandidates && !page.status.resolving
                    glyph: "retry"; text: qsTrId("glossary.resolve"); labeled: true
                    onClicked: page.controller.retryGlossary()
                }
                Note {
                    visible: page.active && !list.count
                    text: page.dataSet.entries.length ? qsTrId("glossary.noMatch") : qsTrId("glossary.empty")
                }
            }
            delegate: AbstractButton {
                id: row
                required property var modelData
                objectName: "term-" + modelData.id
                width: list.width; height: 80; horizontalPadding: MobileStyle.gutter
                background: SettingsControls.Surface { pressed: row.down }
                contentItem: RowLayout {
                    ColumnLayout {
                        spacing: 5
                        RowLayout {
                            Note {
                                text: row.modelData.source; elide: Text.ElideRight; maximumLineCount: 1
                                color: MobileStyle.ink; font.pixelSize: MobileStyle.body; font.weight: Font.DemiBold
                            }
                            Note {
                                text: row.modelData.translation; elide: Text.ElideRight; maximumLineCount: 1
                                horizontalAlignment: Text.AlignRight; font.pixelSize: MobileStyle.body
                            }
                        }
                        Note {
                            text: page.termStatus(row.modelData) + "  ·  " + qsTrId("glossary.contexts") +
                                  " " + row.modelData.contextCount + (row.modelData.translation ? "" : " / " + page.book.threshold)
                            maximumLineCount: 1; elide: Text.ElideRight
                            color: row.modelData.translation ? MobileStyle.done : MobileStyle.soft
                        }
                    }
                    MobileIcon { name: "next"; size: 18; color: MobileStyle.hint }
                }
                onClicked: page.edit(false, modelData)
            }
            footer: Note {
                width: list.width - 40; x: 20; topPadding: 16; bottomPadding: 16
                text: !page.active ? "" : page.dataSet.discovery || page.dataSet.resolution
                      ? qsTrId("glossary.notice") : qsTrId("glossary.local")
            }
        }
    }
    MobileSheet {
        id: actions
        objectName: "bookActions"
        onAboutToShow: InputMethod.hide()
        function books() {
            show(qsTrId("glossary.active"), page.options.map(book => ({id: String(book.id), label: book.name})),
                 String(page.dataSet.active))
        }
        function manage() {
            show(qsTrId("mobile.glossaryActions"), [
                {id: "new", label: qsTrId("glossary.create"), glyph: "add"},
                {id: "import", label: qsTrId("glossary.importTitle")},
                {id: "export", label: qsTrId("glossary.exportTitle")},
                {label: qsTrId("glossary.shareDetails")}
            ], "")
        }
        onChosen: id => {
            if (id === "new")
                page.edit(true, {})
            else if (id === "import" || id === "export")
                page.chooseDocument(id === "export")
            else if (id !== current && page.controller.activateGlossary(Number(id)))
                page.switched()
        }
    }
    Loader {
        id: editLoader
        anchors.fill: parent
        active: page.editing
        sourceComponent: MobileGlossaryEditor {
            view: page
            draft: page.draft
            onCancelRequested: page.finish()
            onSaved: {
                const whole = page.draft.whole
                page.finish()
                if (whole)
                    page.switched()
            }
        }
    }
}
