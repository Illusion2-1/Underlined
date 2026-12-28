pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

Item {
    id: page
    required property Controller controller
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
    readonly property var options: [{id: 0, name: qsTrId("glossary.off")}].concat(dataSet.books)
    readonly property var filtered: {
        const key = search.text.trim().toLowerCase()
        return dataSet.entries.filter(row => (!pending.checked || (!row.translation && !row.inheritedFrom)) &&
            (!key || row.source.toLowerCase().includes(key) || row.translation.toLowerCase().includes(key)))
    }

    function previewImport(file: url) {
        feedback.text = ""
        const preview = controller.previewGlossary(file)
        if (preview.error)
            feedback.show(preview.error, true)
        else
            editor.edit(preview)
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
        defaultSuffix: "json"
        onAccepted: {
            const error = page.controller.exportGlossary(selectedFile)
            feedback.show(error || qsTrId("glossary.exported"), !!error)
        }
    }

    component Caption: Text {
        color: "#5e6b85"; font.pixelSize: 13
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    component Field: TextField {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: 38
        leftPadding: 12; rightPadding: 12
        selectByMouse: true
        color: "#202a42"; placeholderTextColor: "#8590a6"; font.pixelSize: 14
        background: Rectangle {
            radius: 9; color: "#f9fafe"; border.color: parent.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    component Choice: ComboBox {
        Layout.fillWidth: true; Layout.preferredWidth: 1
        implicitHeight: 38; leftPadding: 12
        font.pixelSize: 14; valueRole: "id"
        palette.buttonText: "#202a42"; palette.highlight: "#5149dd"
        background: Rectangle {
            radius: 9; color: "#f9fafe"; border.color: parent.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    component Action: Button {
        id: action
        property bool primary: false
        property bool danger: false
        implicitHeight: 36
        leftPadding: 14; rightPadding: 14
        opacity: enabled ? 1 : 0.45
        background: Rectangle {
            radius: 9
            color: action.primary ? (action.hovered ? "#433acb" : "#5149dd")
                   : action.hovered ? "#f1f0ff" : "white"
            border.color: action.primary || action.visualFocus ? "#5149dd" : "#dfe4ef"
        }
        contentItem: Caption {
            text: action.text; font.weight: Font.DemiBold
            color: action.primary ? "white" : action.danger ? "#b53946" : "#5149dd"
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
    }
    component Card: Rectangle {
        Layout.fillWidth: true
        color: "white"; radius: 16; border.color: "#dfe4ee"
    }
    component Sheet: Popup {
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true; focus: true
        closePolicy: Popup.CloseOnEscape
        width: 496; padding: 22
        background: Rectangle { color: "white"; radius: 16; border.color: "#dfe4ee" }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 14
        Card {
            implicitHeight: header.implicitHeight + 36
            ColumnLayout {
                id: header
                anchors { fill: parent; margins: 18 }
                spacing: 12
                RowLayout {
                    spacing: 10
                    Caption {
                        text: qsTrId("glossary.active")
                        font.pixelSize: 16; font.bold: true; color: "#202a42"
                    }
                    Choice {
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
                    Action {
                        objectName: "editGlossary"
                        visible: page.active
                        text: qsTrId("glossary.editAction")
                        onClicked: editor.edit(page.book)
                    }
                    Action {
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
                    Action {
                        objectName: "importGlossary"
                        text: qsTrId("glossary.import")
                        onClicked: openFile.open()
                    }
                    Action {
                        objectName: "newGlossary"
                        primary: !page.active
                        text: page.active ? qsTrId("glossary.newAction") : qsTrId("glossary.create")
                        onClicked: editor.edit({})
                    }
                }
                Caption {
                    visible: page.active
                    Layout.fillWidth: true; wrapMode: Text.Wrap; maximumLineCount: 2
                    text: page.book.description || qsTrId("glossary.noDescription")
                }
                RowLayout {
                    visible: page.active
                    Caption {
                        Layout.fillWidth: true
                        color: "#5149dd"; font.weight: Font.Medium
                        text: page.target + "    ·    " + (page.dataSet.resolution
                            ? qsTrId("glossary.auto").arg(page.book.threshold || 3).arg(page.modelName)
                            : page.dataSet.discovery ? qsTrId("glossary.collectOnly") : qsTrId("glossary.readOnly"))
                    }
                    Action {
                        visible: page.hasCandidates && !page.status.resolving
                        text: qsTrId("glossary.resolve")
                        onClicked: page.controller.retryGlossary()
                    }
                }
            }
        }
        Caption {
            id: feedback
            objectName: "glossaryFeedback"
            Layout.fillWidth: true; wrapMode: Text.Wrap
            visible: !!text
            function show(message: string, error: bool) {
                text = message
                color = error ? "#b53946" : "#107865"
                timeout.restart()
            }
            Timer { id: timeout; interval: 6000; onTriggered: feedback.text = "" }
        }
        Caption {
            Layout.fillWidth: true; wrapMode: Text.Wrap
            visible: text.length > 0
            color: "#b53946"
            text: page.status.error
        }
        Card {
            Layout.fillHeight: true
            visible: !page.active
            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(470, parent.width - 64)
                spacing: 16
                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: 66; implicitHeight: 56; color: "#eeedff"; radius: 14
                    Text {
                        anchors.centerIn: parent
                        text: "Aa"; color: "#5149dd"; font.pixelSize: 27; font.bold: true
                    }
                    Rectangle {
                        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 9 }
                        width: 32; height: 3; radius: 2; color: "#28bb9a"
                    }
                }
                Caption {
                    Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter
                    text: qsTrId("glossary.intro")
                    font.pixelSize: 20; font.bold: true; color: "#202a42"
                }
                Caption {
                    Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap; lineHeight: 1.35
                    text: qsTrId("glossary.help")
                }
            }
        }
        Card {
            visible: page.active
            Layout.fillHeight: true
            ColumnLayout {
                anchors { fill: parent; margins: 18 }
                spacing: 12
                RowLayout {
                    spacing: 10
                    Caption {
                        text: qsTrId("glossary.count").arg(page.filtered.length)
                        color: "#202a42"; font.pixelSize: 16; font.bold: true
                    }
                    Field {
                        id: search
                        objectName: "termSearch"
                        placeholderText: qsTrId("glossary.search")
                    }
                    CheckBox {
                        id: pending
                        text: qsTrId("glossary.onlyPending")
                        font.pixelSize: 13; palette.text: "#475571"; palette.highlight: "#5149dd"
                    }
                    Action {
                        objectName: "newTerm"
                        primary: true
                        text: qsTrId("glossary.add")
                        onClicked: termEditor.edit({})
                    }
                }
                component Columns: RowLayout {
                    property var entry: null
                    readonly property bool running: entry?.id === page.status.resolving
                    spacing: 16
                    Caption {
                        Layout.fillWidth: true; Layout.preferredWidth: 1
                        font.weight: Font.DemiBold; color: parent.entry ? "#202a42" : "#5e6b85"
                        text: parent.entry?.source || qsTrId("glossary.source")
                    }
                    Caption {
                        Layout.fillWidth: true; Layout.preferredWidth: 1
                        color: parent.entry?.translation ? "#202a42" : "#5e6b85"
                        text: parent.entry ? parent.entry.translation || "—" : qsTrId("glossary.translation")
                    }
                    Caption {
                        Layout.preferredWidth: 116
                        text: !parent.entry ? qsTrId("glossary.status")
                              : parent.running ? qsTrId("glossary.working")
                              : parent.entry.inheritedFrom ? qsTrId("glossary.uses").arg(parent.entry.inheritedFrom)
                              : !parent.entry.translation ? qsTrId("glossary.pending")
                              : parent.entry.automatic ? qsTrId("glossary.automatic") : qsTrId("glossary.manual")
                        color: !parent.entry ? "#5e6b85" : parent.running ? "#5149dd"
                               : parent.entry.translation ? "#107865" : "#995811"
                    }
                    Caption {
                        Layout.preferredWidth: 84
                        text: !parent.entry ? qsTrId("glossary.contexts") : parent.entry.contextCount +
                              (parent.entry.translation || parent.entry.inheritedFrom ? "" : " / " + page.book.threshold)
                    }
                    Caption {
                        Layout.preferredWidth: 16; font.pixelSize: 18
                        text: parent.entry ? "›" : ""
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 36; radius: 8; color: "#f3f5fa"
                    Columns { anchors { fill: parent; leftMargin: 12; rightMargin: 12 } }
                }
                ListView {
                    id: list
                    objectName: "termList"
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    model: page.filtered
                    ScrollBar.vertical: ScrollBar {}
                    delegate: AbstractButton {
                        id: row
                        required property var modelData
                        objectName: "term-" + modelData.id
                        width: list.width; height: 46
                        leftPadding: 12; rightPadding: 12
                        hoverEnabled: true
                        onClicked: termEditor.edit(modelData)
                        background: Rectangle {
                            color: row.hovered || row.visualFocus ? "#f3f2ff" : "white"; radius: 8
                        }
                        contentItem: Columns { entry: row.modelData }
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

    }

    Sheet {
        id: editor
        property int bookId: 0
        property string problem: ""
        property string importSummary: ""
        readonly property bool importing: !!importSummary
        onClosed: if (importing) page.controller.discardGlossaryImport()
        readonly property var models: [{id: "", label: qsTrId("glossary.defaultModel")}].concat(page.controller.chatgpt.models || [])
        function edit(item) {
            bookId = item.id || 0
            importSummary = item.termCount === undefined ? "" : item.languages || qsTrId("glossary.count").arg(0)
            titleField.text = item.name || ""
            description.text = item.description || ""
            threshold.value = item.threshold || 3
            apiModel.text = item.model || ""
            effort.currentIndex = Math.max(0, page.config.effortLevels.findIndex(m => m.id === item.reasoningEffort))
            chatModel.currentIndex = Math.max(0, models.findIndex(m => m.id === item.model))
            problem = ""
            open()
            titleField.forceActiveFocus()
        }
        contentItem: ColumnLayout {
            spacing: 10
            Caption {
                text: editor.importing ? qsTrId("glossary.importTitle")
                      : editor.bookId ? qsTrId("glossary.edit") : qsTrId("glossary.create")
                font.pixelSize: 18; font.bold: true; color: "#202a42"
            }
            Caption {
                objectName: "glossaryImportSummary"
                visible: editor.importing
                Layout.fillWidth: true; color: "#5149dd"
                wrapMode: Text.Wrap; maximumLineCount: 2
                text: editor.importSummary
            }
            Caption { text: qsTrId("glossary.name") }
            Field { id: titleField; objectName: "glossaryName"; maximumLength: 80 }
            Caption { text: qsTrId("glossary.description") }
            ScrollView {
                Layout.fillWidth: true; Layout.preferredHeight: 78
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                background: Rectangle { radius: 9; color: "#f9fafe"; border.color: description.activeFocus ? "#5149dd" : "#dfe4ef" }
                TextArea {
                    id: description
                    objectName: "glossaryDescription"
                    textFormat: TextEdit.PlainText
                    padding: 10; wrapMode: TextEdit.Wrap; selectByMouse: true
                    placeholderText: qsTrId("glossary.example")
                    font.pixelSize: 14; color: "#202a42"; placeholderTextColor: "#8590a6"
                    background: null
                }
            }
            RowLayout {
                Caption { Layout.fillWidth: true; text: qsTrId("glossary.threshold") }
                SpinBox { id: threshold; objectName: "glossaryThreshold"; from: 1; to: 20; editable: true }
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
                        visible: !page.chat
                        maximumLength: 160
                        placeholderText: qsTrId("glossary.defaultModel") + "  ·  " + page.config.model
                    }
                    Choice {
                        id: chatModel
                        visible: page.chat
                        model: editor.models; textRole: "label"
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
            Caption {
                Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: 12
                text: qsTrId("glossary.notice")
            }
            Caption { visible: !!text; color: "#b53946"; text: editor.problem; Layout.fillWidth: true }
            RowLayout {
                Layout.topMargin: 6
                Action {
                    visible: editor.bookId > 0; danger: true; text: qsTrId("glossary.delete")
                    onClicked: removal.confirm(true, editor.bookId)
                }
                Item { Layout.fillWidth: true }
                Action { text: qsTrId("glossary.cancel"); onClicked: editor.close() }
                Action {
                    objectName: "saveGlossary"
                    primary: true; enabled: !!titleField.text.trim() && description.length <= 2000
                    text: editor.importing ? qsTrId("glossary.importEnable")
                          : editor.bookId ? qsTrId("glossary.save") : qsTrId("glossary.enable")
                    onClicked: {
                        if (page.controller.saveGlossary(editor.bookId, titleField.text, description.text,
                                                         threshold.value, page.chat ? chatModel.currentValue || "" : apiModel.text,
                                                         effort.currentValue || "default", editor.importing)) {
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

    Sheet {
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
            contexts = termId ? page.controller.termContexts(termId) : []
            problem = ""
            open()
            source.forceActiveFocus()
        }
        contentItem: ColumnLayout {
            spacing: 10
            Caption {
                text: (termEditor.termId ? qsTrId("glossary.editTerm") : qsTrId("glossary.add")) + "   ·   " + page.target
                font.pixelSize: 18; font.bold: true; color: "#202a42"
            }
            Caption { text: qsTrId("glossary.source") }
            Field { id: source; objectName: "termSource"; maximumLength: 160 }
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
            Caption {
                visible: termEditor.contexts.length > 0
                text: qsTrId("glossary.contexts") + "   ·   " + termEditor.contexts.length
            }
            ListView {
                objectName: "termContexts"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(154, contentHeight)
                visible: count > 0; clip: true; spacing: 8
                model: termEditor.contexts
                ScrollBar.vertical: ScrollBar {}
                delegate: Caption {
                    required property string modelData
                    width: ListView.view.width - 14; wrapMode: Text.Wrap
                    text: "•  " + modelData
                }
            }
            Caption { visible: !!text; color: "#b53946"; text: termEditor.problem; Layout.fillWidth: true }
            RowLayout {
                Layout.topMargin: 6
                Action {
                    visible: termEditor.termId > 0; danger: true; text: qsTrId("glossary.delete")
                    onClicked: removal.confirm(false, termEditor.termId)
                }
                Item { Layout.fillWidth: true }
                Action { text: qsTrId("glossary.cancel"); onClicked: termEditor.close() }
                Action {
                    objectName: "saveTerm"
                    primary: true; enabled: !!source.text.trim()
                    text: qsTrId("glossary.save")
                    onClicked: {
                        if (page.controller.saveTerm(termEditor.termId, source.text, translation.text))
                            termEditor.close()
                        else
                            termEditor.problem = page.status.error
                    }
                }
            }
        }
    }
    Sheet {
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
                Layout.fillWidth: true; wrapMode: Text.Wrap; color: "#202a42"; font.pixelSize: 15
                text: removal.wholeBook ? qsTrId("glossary.deleteBook") : qsTrId("glossary.deleteTerm")
            }
            RowLayout {
                Item { Layout.fillWidth: true }
                Action { text: qsTrId("glossary.cancel"); onClicked: removal.close() }
                Action {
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
