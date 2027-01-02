pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: editor
    required property GlossaryView view
    required property var draft
    readonly property bool whole: !!draft?.whole
    readonly property var entry: draft?.item || {}
    readonly property bool importing: entry.termCount !== undefined
    readonly property int entryId: entry.id || 0
    readonly property string originalTranslation: entry.inheritedFrom ? entry.savedTranslation : entry.translation || ""
    readonly property var contexts: !whole && entryId ? view.controller.termContexts(entryId) : []
    property string modelName: entry.model || ""
    property string effort: entry.reasoningEffort || "default"
    property string problem: ""
    readonly property bool dirty: whole
        ? name.text !== (entry.name || "") || description.text !== (entry.description || "") ||
          rules.text !== (entry.rules || "") ||
          threshold.value !== (entry.threshold || 3) || modelName !== (entry.model || "") ||
          effort !== (entry.reasoningEffort || "default") || contextSource.currentIndex > 0
        : source.text !== (entry.source || "") || translation.text !== originalTranslation || senses.dirty
    signal cancelRequested()
    signal saved()
    spacing: 0

    function cancel() {
        if (options.visible)
            options.close()
        else if (dirty)
            options.confirm(false)
        else
            cancelRequested()
    }
    function submit() {
        InputMethod.hide()
        const ok = whole ? view.controller.saveGlossary(entryId, name.text, description.text, threshold.value,
                                                         modelName, effort, rules.text, importing, contextSource.currentValue || 0)
                         : view.controller.saveTerm(entryId, source.text, translation.text, senses.value())
        if (!ok) {
            problem = view.status.error || qsTrId("glossary.invalid")
            return
        }
        if (importing)
            view.feedbackMessage(qsTrId("glossary.imported").arg(name.text.trim()), false)
        saved()
    }
    function reveal() {
        const field = editor.Window.window?.activeFocusItem
        if (!field?.hasOwnProperty("cursorRectangle") || !field.visible)
            return
        const y = field.mapToItem(scroll.contentItem, 0, field.cursorRectangle.y).y
        const bottom = y + field.cursorRectangle.height + 12
        if (y < scroll.contentY + 12)
            scroll.contentY = Math.max(0, y - 12)
        else if (bottom > scroll.contentY + scroll.height)
            scroll.contentY = Math.max(0, bottom - scroll.height)
    }
    component Field: TextField {
        Layout.fillWidth: true; Layout.preferredWidth: 1
        implicitHeight: 52; leftPadding: 12; rightPadding: 12
        font.pixelSize: MobileStyle.body; color: MobileStyle.ink; placeholderTextColor: MobileStyle.hint
        background: Rectangle {
            radius: 12; color: MobileStyle.paper
            border.color: parent.activeFocus ? MobileStyle.accent : MobileStyle.line
        }
        onActiveFocusChanged: if (activeFocus) Qt.callLater(editor.reveal)
    }
    component LabelText: Text {
        Layout.fillWidth: true; Layout.topMargin: 8
        textFormat: Text.PlainText; wrapMode: Text.Wrap
        font.pixelSize: 14; color: MobileStyle.soft
    }
    component BookText: TextArea {
        id: area
        Layout.fillWidth: true
        Layout.minimumHeight: 96
        Layout.preferredWidth: 1
        textFormat: TextEdit.PlainText
        wrapMode: TextEdit.Wrap
        padding: 12
        font.pixelSize: MobileStyle.body
        color: MobileStyle.ink
        placeholderTextColor: MobileStyle.hint
        background: Rectangle {
            radius: 12
            color: MobileStyle.paper
            border.color: area.activeFocus ? MobileStyle.accent : MobileStyle.line
        }
        onCursorRectangleChanged: if (activeFocus)
            Qt.callLater(editor.reveal)
    }
    RowLayout {
        Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8; Layout.preferredHeight: 56
        MobileButton {
            glyph: "back"; text: qsTrId("mobile.back")
            onClicked: { InputMethod.hide(); editor.cancel() }
        }
        Text {
            Layout.fillWidth: true
            text: editor.whole && !editor.entryId && editor.width < 380 ? qsTrId("nav.glossary")
                  : editor.importing ? qsTrId("glossary.importTitle")
                  : editor.whole ? (editor.entryId ? qsTrId("glossary.edit") : qsTrId("glossary.create"))
                  : editor.entryId ? qsTrId("glossary.editTerm") : qsTrId("glossary.add")
            color: MobileStyle.ink; font.pixelSize: MobileStyle.title; font.weight: Font.DemiBold
            elide: Text.ElideRight; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
        }
        MobileButton {
            objectName: editor.whole ? "saveGlossary" : "saveTerm"
            glyph: ""; labeled: true
            text: editor.whole && !editor.entryId ? (editor.importing ? qsTrId("glossary.importEnable")
                                                   : qsTrId("glossary.enable")) : qsTrId("glossary.save")
            enabled: editor.whole ? !!name.text.trim() && description.length <= 2000 && rules.length <= 2000
                                  : !!source.text.trim()
            onClicked: editor.submit()
        }
    }
    LabelText {
        visible: !!text
        Layout.leftMargin: 20; Layout.rightMargin: 20
        color: MobileStyle.danger; text: editor.problem
    }
    Flickable {
        id: scroll
        Layout.fillHeight: true; Layout.fillWidth: true
        clip: true; boundsBehavior: Flickable.StopAtBounds
        contentHeight: body.implicitHeight + 24
        ScrollIndicator.vertical: ScrollIndicator {}
        onHeightChanged: if (visible) Qt.callLater(editor.reveal)
        ColumnLayout {
            id: body
            x: MobileStyle.gutter; width: scroll.width - 2 * x; spacing: 8
            ColumnLayout {
                visible: editor.whole
                Layout.fillWidth: true
                LabelText {
                    objectName: "glossaryImportSummary"
                    visible: editor.importing; color: MobileStyle.accent
                    text: editor.entry.languages || qsTrId("glossary.count").arg(0)
                }
                LabelText { text: qsTrId("glossary.name") }
                Field {
                    id: name
                    objectName: "glossaryName"; maximumLength: 80
                    text: editor.entry.name || ""
                    onAccepted: description.forceActiveFocus()
                }
                LabelText { text: qsTrId("glossary.description") }
                BookText {
                    id: description
                    objectName: "glossaryDescription"
                    Accessible.name: qsTrId("glossary.description")
                    text: editor.entry.description || ""
                    placeholderText: qsTrId("glossary.example")
                }
                LabelText {
                    visible: description.length > 2000
                    color: MobileStyle.danger
                    text: description.length + "/2000"
                }
                LabelText {
                    text: qsTrId("glossary.rules")
                }
                BookText {
                    id: rules
                    objectName: "glossaryRules"
                    Accessible.name: qsTrId("glossary.rules")
                    text: editor.entry.rules || ""
                    placeholderText: qsTrId("glossary.rulesExample")
                }
                LabelText {
                    visible: rules.length > 2000
                    color: MobileStyle.danger
                    text: rules.length + "/2000"
                }
                RowLayout {
                    Layout.topMargin: 8
                    LabelText { text: qsTrId("glossary.threshold") }
                    SpinBox {
                        id: threshold
                        objectName: "glossaryThreshold"
                        from: 1; to: 20; value: editor.entry.threshold || 3
                        implicitHeight: 48; implicitWidth: 136
                    }
                }
                LabelText { visible: editor.view.dataSet.resolution && !editor.view.chooseModel; text: qsTrId("glossary.model") }
                Field {
                    objectName: "glossaryModel"
                    visible: editor.view.dataSet.resolution && !editor.view.chooseModel
                    maximumLength: 160; text: editor.modelName
                    placeholderText: qsTrId("glossary.defaultModel")
                    onTextChanged: editor.modelName = text
                }
                SettingsControls.Action {
                    visible: editor.view.dataSet.resolution && editor.view.chooseModel
                    navigation: true
                    text: qsTrId("glossary.model") + "\n" + (editor.modelName || qsTrId("glossary.defaultModel"))
                    onClicked: options.models()
                }
                SettingsControls.Action {
                    objectName: "glossaryEffort"
                    visible: editor.view.dataSet.resolution && editor.view.dataSet.supportsEffort
                    navigation: true; text: qsTrId("glossary.effort")
                    value: editor.view.config.effortLevels.find(level => level.id === editor.effort)?.label.split(" · ")[0] || ""
                    onClicked: options.levels()
                }
                LabelText { visible: contextSource.visible; text: qsTrId("glossary.copyContexts") }
                ComboBox {
                    id: contextSource
                    objectName: "contextSource"
                    visible: editor.entryId > 0 && editor.view.contextSources.length > 1
                    Layout.fillWidth: true; Layout.preferredWidth: 1; implicitHeight: 48
                    model: editor.view.contextSources; textRole: "name"; valueRole: "id"
                }
                LabelText { visible: contextSource.currentIndex > 0; text: qsTrId("glossary.copyHint") }
                LabelText { text: qsTrId("glossary.notice") }
            }
            ColumnLayout {
                visible: !editor.whole
                Layout.fillWidth: true
                LabelText { text: (editor.view.book.name || "") + "  ·  " + editor.view.target; color: MobileStyle.accent }
                LabelText { text: qsTrId("glossary.source") }
                Field {
                    id: source
                    objectName: "termSource"; maximumLength: 160
                    text: editor.entry.source || ""
                    onAccepted: translation.forceActiveFocus()
                }
                LabelText { text: qsTrId("glossary.translation") }
                Field {
                    id: translation
                    objectName: "termTranslation"; maximumLength: 320
                    text: editor.originalTranslation
                    placeholderText: qsTrId("glossary.blank")
                }
                LabelText {
                    visible: !!editor.entry.inheritedFrom
                    text: qsTrId("glossary.inherited").arg(editor.entry.inheritedFrom || "")
                }
                GlossarySenses {
                    id: senses
                    mobile: true
                    Component.onCompleted: load(editor.entry.usage)
                    onReveal: Qt.callLater(editor.reveal)
                }
                LabelText {
                    visible: editor.contexts.length > 0
                    text: qsTrId("glossary.contexts") + "  ·  " + editor.contexts.length
                }
                Repeater {
                    objectName: "termContexts"
                    model: editor.contexts
                    delegate: LabelText {
                        required property string modelData
                        text: modelData; color: MobileStyle.ink; font.pixelSize: MobileStyle.body
                    }
                }
            }
            MobileButton {
                objectName: "deleteEntry"
                visible: editor.entryId > 0; Layout.alignment: Qt.AlignHCenter
                text: qsTrId("glossary.delete"); glyph: ""; labeled: true; ink: MobileStyle.danger
                onClicked: options.confirm(true)
            }
        }
    }
    MobileSheet {
        id: options
        objectName: "editorActions"
        property string mode
        onAboutToShow: InputMethod.hide()
        function confirm(remove: bool) {
            mode = remove ? "remove" : "discard"
            show(!remove ? qsTrId("mobile.unsaved") : editor.whole ? qsTrId("glossary.deleteBook")
                 : qsTrId("glossary.deleteTerm"), [
                {id: "keep", label: qsTrId("mobile.keep")},
                {id: mode, label: remove ? qsTrId("glossary.delete") : qsTrId("mobile.discard"), danger: true}
            ], "")
        }
        function levels() {
            mode = "effort"
            show(qsTrId("glossary.effort"), editor.view.config.effortLevels, editor.effort)
        }
        modelSearch: mode === "model"
        function models() {
            mode = "model"
            const rows = editor.view.models
            show(qsTrId("glossary.model"), [{id: "follow", label: qsTrId("glossary.defaultModel")}].concat(rows),
                 editor.modelName || "follow")
        }
        onChosen: id => {
            if (mode === "effort")
                editor.effort = id
            else if (mode === "model")
                editor.modelName = id === "follow" ? "" : id
            else if (id === "discard")
                editor.cancelRequested()
            else if (id === "remove") {
                const ok = editor.whole ? editor.view.controller.removeGlossary(editor.entryId)
                                        : editor.view.controller.removeTerm(editor.entryId)
                if (ok)
                    editor.saved()
                else
                    editor.problem = editor.view.status.error
            }
        }
    }
}
