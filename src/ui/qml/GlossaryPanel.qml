pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

GlossaryView {
    id: page
    searchText: search.text
    pendingOnly: pending.checked
    onPreviewReady: preview => editor.edit(preview)
    onFeedbackMessage: (message, error) => feedback.show(message, error)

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
        defaultSuffix: "json"
        onAccepted: page.exportTo(selectedFile)
    }

    component Caption: Text {
        color: DesktopStyle.soft; font.pixelSize: DesktopStyle.small
        textFormat: Text.PlainText; elide: Text.ElideRight
    }
    component Field: PanelControls.Field { Layout.preferredWidth: 1 }
    component BookText: ColumnLayout {
        id: section
        required property string label
        property alias fieldName: area.objectName
        property alias text: area.text
        property alias placeholderText: area.placeholderText
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        RowLayout {
            Caption {
                Layout.fillWidth: true
                text: section.label
            }
            Caption {
                visible: area.length >= 1800
                color: area.length > 2000 ? DesktopStyle.danger : DesktopStyle.soft
                text: area.length + "/2000"
            }
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 92
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical: PanelControls.Bar {}
            background: PanelControls.Baseline {
                focused: area.activeFocus
            }
            TextArea {
                id: area
                Accessible.name: section.label
                textFormat: TextEdit.PlainText
                padding: 0
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                font.pixelSize: DesktopStyle.field
                color: DesktopStyle.ink
                placeholderTextColor: DesktopStyle.hint
                selectionColor: DesktopStyle.mark
                selectedTextColor: DesktopStyle.ink
                background: null
            }
        }
    }
    component Choice: PanelControls.Choice {
        Layout.fillWidth: true; Layout.preferredWidth: 1
        valueRole: "id"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 14
        RowLayout {
            spacing: 22
            Choice {
                size: DesktopStyle.heading; weight: 3
                heading: qsTrId("glossary.active")
                id: picker
                objectName: "glossaryPicker"
                model: page.options
                textRole: "name"
                currentIndex: page.options.findIndex(item => item.id === page.dataSet.active)
                onActivated: {
                    page.controller.activateGlossary(currentValue)
                    search.clear()
                    pending.checked = false
                }
            }
            PanelControls.Action {
                objectName: "editGlossary"
                visible: page.active
                text: qsTrId("glossary.editAction")
                onClicked: editor.edit(page.book)
            }
            PanelControls.Action {
                objectName: "exportGlossary"
                visible: page.active
                text: qsTrId("glossary.export")
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTrId("glossary.shareDetails")
                onClicked: {
                    saveFile.selectedFile = page.controller.glossaryExportUrl()
                    saveFile.open()
                }
            }
            PanelControls.Action {
                objectName: "importGlossary"
                text: qsTrId("glossary.import")
                onClicked: openFile.open()
            }
            PanelControls.Action {
                objectName: "newGlossary"
                primary: !page.active
                text: page.active ? qsTrId("glossary.newAction") : qsTrId("glossary.create")
                onClicked: editor.edit({})
            }
        }
        Caption {
            visible: page.active
            Layout.fillWidth: true; wrapMode: Text.Wrap; maximumLineCount: 2
            font.pixelSize: DesktopStyle.body
            text: page.book.description || qsTrId("glossary.noDescription")
        }
        RowLayout {
            visible: page.active
            Caption {
                Layout.fillWidth: true
                font.pixelSize: 13
                text: page.summary
            }
            PanelControls.Action {
                visible: page.hasCandidates && !page.status.resolving
                text: qsTrId("glossary.resolve")
                onClicked: page.controller.retryGlossary()
            }
        }
        Caption {
            id: feedback
            objectName: "glossaryFeedback"
            Layout.fillWidth: true; wrapMode: Text.Wrap
            visible: !!text
            function show(message: string, error: bool) {
                text = message
                color = error ? DesktopStyle.danger : DesktopStyle.done
                timeout.restart()
            }
            Timer { id: timeout; interval: 6000; onTriggered: feedback.text = "" }
        }
        Caption {
            Layout.fillWidth: true; wrapMode: Text.Wrap
            visible: text.length > 0
            color: DesktopStyle.danger
            text: page.status.error
        }
        ColumnLayout {
            visible: !page.active
            Layout.topMargin: 36; Layout.fillWidth: true; Layout.maximumWidth: 560
            spacing: 16
            Caption {
                Layout.fillWidth: true; wrapMode: Text.Wrap
                text: qsTrId("glossary.intro")
                font.pixelSize: 24; font.weight: Font.DemiBold; color: DesktopStyle.ink
            }
            Caption {
                Layout.fillWidth: true; wrapMode: Text.Wrap; lineHeight: 1.35
                text: qsTrId("glossary.help"); font.pixelSize: DesktopStyle.body
            }
        }
        Item { visible: !page.active; Layout.fillHeight: true }
        ColumnLayout {
            visible: page.active
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.topMargin: 10
            spacing: 14
            RowLayout {
                spacing: 20
                Caption {
                    text: qsTrId("glossary.count").arg(page.filtered.length)
                    color: DesktopStyle.ink; font.pixelSize: DesktopStyle.body; font.weight: Font.DemiBold
                }
                Field {
                    id: search
                    objectName: "termSearch"
                    placeholderText: qsTrId("glossary.search")
                }
                PanelControls.Check {
                    id: pending
                    text: qsTrId("glossary.onlyPending")
                }
                PanelControls.Action {
                    objectName: "newTerm"
                    primary: true
                    text: qsTrId("glossary.add")
                    onClicked: termEditor.edit({})
                }
            }
            component Columns: RowLayout {
                id: cells
                property var entry: null
                property bool hot: false
                spacing: 16
                Caption {
                    Layout.fillWidth: true; Layout.preferredWidth: 1
                    color: cells.entry ? DesktopStyle.ink : DesktopStyle.soft
                    font.family: cells.entry ? DesktopStyle.original : search.font.family
                    font.pixelSize: cells.entry ? DesktopStyle.title : DesktopStyle.small
                    text: cells.entry?.source || qsTrId("glossary.source")
                    PanelControls.Mark {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.paintedWidth; height: 26
                        lined: cells.hot; filled: cells.hot
                    }
                }
                Caption {
                    Layout.fillWidth: true; Layout.preferredWidth: 1
                    color: cells.entry ? DesktopStyle.ink : DesktopStyle.soft
                    font.pixelSize: cells.entry ? DesktopStyle.field : DesktopStyle.small
                    text: cells.entry ? cells.entry.translations || cells.entry.translation : qsTrId("glossary.translation")
                    PanelControls.Trace {
                        visible: !parent.text
                        anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: 8
                        width: Math.min(120, parent.width); weight: 2
                        ratio: Math.min(1, (cells.entry?.contextCount || 0) / (page.book.threshold || 1))
                    }
                }
                Caption {
                    Layout.preferredWidth: 116
                    text: cells.entry ? page.termStatus(cells.entry) : qsTrId("glossary.status")
                    font.pixelSize: cells.entry ? 13 : DesktopStyle.small
                    color: cells.entry?.id === page.status.resolving ? DesktopStyle.line : DesktopStyle.soft
                }
                Caption {
                    Layout.preferredWidth: 84
                    font.pixelSize: cells.entry ? 13 : DesktopStyle.small
                    text: !cells.entry ? qsTrId("glossary.contexts") : cells.entry.contextCount +
                          (cells.entry.translation || cells.entry.inheritedFrom ? "" : " / " + page.book.threshold)
                }
            }
            Columns { Layout.fillWidth: true; Layout.topMargin: 12 }
            GlossaryView.TermList {
                id: list
                view: page
                ScrollBar.vertical: PanelControls.Bar {}
                delegate: AbstractButton {
                    id: row
                    required property var modelData
                    objectName: "term-" + modelData.id
                    width: list.width; height: 44
                    hoverEnabled: true
                    onClicked: termEditor.edit(modelData)
                    contentItem: Columns { entry: row.modelData; hot: row.hovered || row.visualFocus }
                }
                Caption {
                    anchors.centerIn: parent
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                    visible: list.count === 0
                    text: page.dataSet.entries.length ? qsTrId("glossary.noMatch") : qsTrId("glossary.empty")
                }
            }
            Caption {
                Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 12
                text: page.dataSet.discovery || page.dataSet.resolution ? qsTrId("glossary.notice") : qsTrId("glossary.local")
            }
        }

    }

    PanelControls.Sheet {
        id: editor
        width: Math.min(600, parent?.width || 600)
        property int bookId: 0
        property string problem: ""
        property string importSummary: ""
        readonly property bool importing: !!importSummary
        onClosed: if (importing) page.controller.discardGlossaryImport()
        readonly property var models: {
            const options = [{id: "", label: qsTrId("glossary.defaultModel")}].concat(page.models)
            if (apiModel.text && !options.some(m => m.id === apiModel.text))
                options.push({id: apiModel.text, label: apiModel.text})
            return options
        }
        function edit(item) {
            bookId = item.id || 0
            importSummary = item.termCount === undefined ? "" : item.languages || qsTrId("glossary.count").arg(0)
            titleField.text = item.name || ""
            description.text = item.description || ""
            rules.text = item.rules || ""
            threshold.value = item.threshold || 3
            apiModel.text = item.model || ""
            effort.currentIndex = Math.max(0, page.config.effortLevels.findIndex(m => m.id === item.reasoningEffort))
            contextSource.currentIndex = 0
            problem = ""
            open()
            titleField.forceActiveFocus()
        }
        contentItem: ColumnLayout {
            spacing: 7
            Caption {
                text: editor.importing ? qsTrId("glossary.importTitle")
                      : editor.bookId ? qsTrId("glossary.edit") : qsTrId("glossary.create")
                font.pixelSize: DesktopStyle.prose; font.weight: Font.DemiBold; color: DesktopStyle.ink
            }
            Caption {
                objectName: "glossaryImportSummary"
                visible: editor.importing
                Layout.fillWidth: true; color: DesktopStyle.line
                wrapMode: Text.Wrap; maximumLineCount: 2
                text: editor.importSummary
            }
            Caption { text: qsTrId("glossary.name") }
            Field { id: titleField; objectName: "glossaryName"; maximumLength: 80 }
            RowLayout {
                spacing: 20
                BookText {
                    id: description
                    fieldName: "glossaryDescription"
                    label: qsTrId("glossary.description")
                    placeholderText: qsTrId("glossary.example")
                }
                BookText {
                    id: rules
                    fieldName: "glossaryRules"
                    label: qsTrId("glossary.rules")
                    placeholderText: qsTrId("glossary.rulesExample")
                }
            }
            RowLayout {
                Caption { Layout.fillWidth: true; text: qsTrId("glossary.threshold") }
                PanelControls.NumberField { id: threshold; objectName: "glossaryThreshold"; from: 1; to: 20; editable: true }
            }
            RowLayout {
                visible: page.dataSet.resolution
                spacing: 12
                ColumnLayout {
                    Layout.fillWidth: true
                    Caption { text: qsTrId("glossary.model") }
                    Field {
                        id: apiModel
                        objectName: "glossaryModel"
                        visible: !page.chooseModel
                        maximumLength: 160
                        placeholderText: qsTrId("glossary.defaultModel") + "  ·  " + page.config.model
                    }
                    Choice {
                        id: bookModel
                        popup: LanguageMenu { field: bookModel; modelSearch: true }
                        visible: page.chooseModel
                        model: editor.models; textRole: "label"
                        currentIndex: Math.max(0, model.findIndex(m => m.id === apiModel.text))
                        onActivated: index => apiModel.text = model[index].id
                    }
                }
                ColumnLayout {
                    visible: page.dataSet.supportsEffort
                    Layout.fillWidth: false
                    Layout.preferredWidth: 162
                    Caption { text: qsTrId("glossary.effort") }
                    Choice {
                        id: effort
                        objectName: "glossaryEffort"
                        model: page.config.effortLevels
                        textRole: "label"
                    }
                }
            }
            RowLayout {
                visible: editor.bookId > 0 && page.contextSources.length > 1
                Caption { text: qsTrId("glossary.copyContexts") }
                Choice {
                    id: contextSource
                    objectName: "contextSource"
                    model: page.contextSources; textRole: "name"
                }
            }
            Caption {
                Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 12
                text: contextSource.currentIndex > 0 ? qsTrId("glossary.copyHint") : qsTrId("glossary.notice")
            }
            Caption { visible: !!text; color: DesktopStyle.danger; text: editor.problem; Layout.fillWidth: true }
            RowLayout {
                Layout.topMargin: 6; spacing: 18
                PanelControls.Action {
                    visible: editor.bookId > 0; danger: true; text: qsTrId("glossary.delete")
                    onClicked: removal.confirm(true, editor.bookId)
                }
                Item { Layout.fillWidth: true }
                PanelControls.Action { text: qsTrId("glossary.cancel"); onClicked: editor.close() }
                PanelControls.Action {
                    objectName: "saveGlossary"
                    primary: true
                    enabled: !!titleField.text.trim() && description.text.length <= 2000 && rules.text.length <= 2000
                    text: editor.importing ? qsTrId("glossary.importEnable")
                          : editor.bookId ? qsTrId("glossary.save") : qsTrId("glossary.enable")
                    onClicked: {
                        if (page.controller.saveGlossary(editor.bookId, titleField.text, description.text,
                                                         threshold.value, apiModel.text,
                                                         effort.currentValue || "default", rules.text, editor.importing,
                                                         contextSource.currentValue || 0)) {
                            if (editor.importing)
                                feedback.show(qsTrId("glossary.imported").arg(titleField.text.trim()), false)
                            editor.close()
                            if (!editor.bookId) {
                                search.clear()
                                pending.checked = false
                            }
                        } else {
                            editor.problem = page.status.error
                        }
                    }
                }
            }
        }
    }

    PanelControls.Sheet {
        id: termEditor
        property int termId: 0
        property string inheritedFrom: ""
        property var contexts: []
        property string problem: ""
        function edit(item) {
            termId = item.id || 0
            source.text = item.source || ""
            inheritedFrom = item.inheritedFrom || ""
            translation.text = inheritedFrom ? item.savedTranslation : item.translation || ""
            senses.load(item.usage)
            senseScroll.contentY = 0
            contexts = termId ? page.controller.termContexts(termId) : []
            problem = ""
            open()
            source.forceActiveFocus()
        }
        contentItem: ColumnLayout {
            spacing: 7
            Caption {
                text: (termEditor.termId ? qsTrId("glossary.editTerm") : qsTrId("glossary.add")) + "   ·   " + page.target
                font.pixelSize: DesktopStyle.prose; font.weight: Font.DemiBold; color: DesktopStyle.ink
            }
            Caption { text: qsTrId("glossary.source") }
            Field { id: source; font.family: DesktopStyle.original; objectName: "termSource"; maximumLength: 160 }
            Caption { text: qsTrId("glossary.translation") }
            Field {
                id: translation
                objectName: "termTranslation"; maximumLength: 320
                placeholderText: qsTrId("glossary.blank")
            }
            Caption {
                visible: !!termEditor.inheritedFrom
                Layout.fillWidth: true; wrapMode: Text.Wrap
                text: qsTrId("glossary.inherited").arg(termEditor.inheritedFrom)
            }
            Flickable {
                id: senseScroll
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, termEditor.contexts.length ? 160 : 230)
                clip: true; boundsBehavior: Flickable.StopAtBounds
                contentHeight: senses.implicitHeight
                ScrollBar.vertical: PanelControls.Bar {}
                function revealField() {
                    const field = Window.window?.activeFocusItem
                    if (!field)
                        return
                    const y = field.mapToItem(contentItem, 0, 0).y
                    contentY = Math.max(0, Math.min(y, Math.max(contentY, y + field.height - height)))
                }
                GlossarySenses {
                    id: senses
                    width: senseScroll.width - 10; mobile: false
                    onReveal: Qt.callLater(senseScroll.revealField)
                }
            }
            Caption {
                visible: termEditor.contexts.length > 0
                text: qsTrId("glossary.contexts") + "   ·   " + termEditor.contexts.length
            }
            ListView {
                objectName: "termContexts"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(70, contentHeight)
                visible: count > 0; clip: true; spacing: 8
                model: termEditor.contexts
                ScrollBar.vertical: PanelControls.Bar {}
                delegate: Caption {
                    required property string modelData
                    width: ListView.view.width - 14; wrapMode: Text.Wrap
                    text: modelData; font.family: DesktopStyle.original; font.pixelSize: DesktopStyle.body
                }
            }
            Caption { visible: !!text; color: DesktopStyle.danger; text: termEditor.problem; Layout.fillWidth: true }
            RowLayout {
                Layout.topMargin: 6; spacing: 18
                PanelControls.Action {
                    visible: termEditor.termId > 0; danger: true; text: qsTrId("glossary.delete")
                    onClicked: removal.confirm(false, termEditor.termId)
                }
                Item { Layout.fillWidth: true }
                PanelControls.Action { text: qsTrId("glossary.cancel"); onClicked: termEditor.close() }
                PanelControls.Action {
                    objectName: "saveTerm"
                    primary: true; enabled: !!source.text.trim()
                    text: qsTrId("glossary.save")
                    onClicked: {
                        if (page.controller.saveTerm(termEditor.termId, source.text, translation.text, senses.value()))
                            termEditor.close()
                        else
                            termEditor.problem = page.status.error
                    }
                }
            }
        }
    }
    PanelControls.Sheet {
        id: removal
        property bool wholeBook: false
        property int itemId: 0
        function confirm(whole, item) {
            wholeBook = whole
            itemId = item
            open()
        }
        contentItem: ColumnLayout {
            spacing: 18
            Caption {
                Layout.fillWidth: true; wrapMode: Text.Wrap; color: DesktopStyle.ink; font.pixelSize: 15
                text: removal.wholeBook ? qsTrId("glossary.deleteBook") : qsTrId("glossary.deleteTerm")
            }
            RowLayout {
                Item { Layout.fillWidth: true }
                PanelControls.Action { text: qsTrId("glossary.cancel"); onClicked: removal.close() }
                PanelControls.Action {
                    danger: true; text: qsTrId("glossary.delete")
                    onClicked: {
                        if (removal.wholeBook)
                            page.controller.removeGlossary(removal.itemId)
                        else
                            page.controller.removeTerm(removal.itemId)
                        removal.close()
                        editor.close()
                        termEditor.close()
                    }
                }
            }
        }
    }
}
