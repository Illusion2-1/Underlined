pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: page
    required property Controller controller
    property Component shortcutPanel
    property Component choicePopup
    property bool mobile: false
    property bool advanced: false
    property Flickable mobileScroll
    onAdvancedChanged: resetScroll()
    onSectionChanged: resetScroll()
    function resetScroll() {
        if (mobileScroll) {
            mobileScroll.cancelFlick()
            mobileScroll.contentY = 0
        }
    }
    property var preset: null
    readonly property bool preprocessing: section === Preferences.Preprocessing
    readonly property bool dirty: mobile && preprocessing ? processor.dirty : draft.dirty
    readonly property string error: preprocessing ? processor.error : draft.error
    readonly property bool canSave: preprocessing ? processor.canSave : save.enabled
    readonly property bool usesKeys: draft.usesKeys || vectors.hasKeyInput

    SettingsDraft {
        id: draft
        controller: page.controller
        mobile: page.mobile
        advancedPage: page.advanced
        onSwitchPage: page.advanced = !page.advanced
        choicePopup: page.choicePopup
        preset: page.preset
        translator: selection.translator
        lexicon: selection.lexicon
        onReveal: field => page.reveal(field)
        onUsesChatGptChanged: if (usesChatGpt) controller.prepareChatGpt()
        onTranslatorChanged: error = ""
        onLexiconChanged: error = ""
    }

    function reveal(field: Item) {
        const viewport = mobile ? mobileScroll : scroll
        if (!field?.visible || !viewport?.visible)
            return
        const y = field.mapToItem(viewport.contentItem, 0, 0).y
        // Leave room for the validation message as the layout resizes.
        const margin = error ? Math.min(80, viewport.height / 4) : 8
        if (y < viewport.contentY + 8)
            viewport.contentY = Math.max(0, y - 8)
        else if (y + field.height + margin > viewport.contentY + viewport.height)
            viewport.contentY = Math.max(0, Math.min(viewport.contentHeight, y + field.height + margin) - viewport.height)
    }
    Connections {
        target: page.mobileScroll
        function onHeightChanged() {
            const field = page.Window.window?.activeFocusItem
            if (field?.hasOwnProperty("cursorPosition"))
                Qt.callLater(page.reveal, field)
        }
    }
    function preselect(service: string, pair: string) {
        if (service) {
            draft.translationId = service
            if (draft.usesKeys)
                controller.prepareOnline()
        }
        if (pair) {
            draft.offlineModel = pair
            if (!mobile)
                scroll.contentY = 0
        }
        if (service || pair)
            draft.edit()
    }

    function saveChanges() {
        if (!canSave || draft.submitting)
            return
        if (preprocessing) {
            if (processor.save() && mobile)
                section = Preferences.General
            return
        }
        draft.error = ""
        const options = Object.assign({}, selection.values(), policy.values(), {
            models: {}, baseUrls: {}, keys: {}, removeKeys: [],
            remember: mobile ? draft.config.storeAvailable : remember.visible && remember.checked
        })
        if (chatEffort.applies)
            options.reasoningEffort = chatEffort.value
        for (let i = 0; i < credentials.count; ++i) {
            (credentials.itemAt(i) as CredentialSettings).submit(options)
            if (draft.error)
                return
        }
        vectors.submit(options)
        draft.submitting = true
        controller.apply(options)
    }

    signal saved()
    signal importLink()
    function closePreprocessing() {
        processor.reset()
        section = Preferences.General
    }
    enum Section { General, Preprocessing, Shortcuts, System }
    property int section: Preferences.General
    readonly property bool general: section === Preferences.General
    Component.onCompleted: if (preset && draft.usesKeys) controller.prepareOnline()
    spacing: mobile ? 0 : 14

    Connections {
        target: page.controller
        function onSaveFinished(message) {
            if (!draft.submitting)
                return
            draft.submitting = false
            draft.error = message
            if (message)
                return
            if (page.preset && draft.usesChatGpt && chatPanel.selectedModel)
                page.controller.chooseChatGptModel(chatPanel.selectedModel)
            for (let i = 0; i < credentials.count; ++i)
                (credentials.itemAt(i) as CredentialSettings).clearInput()
            vectors.clearInput()
            draft.reset()
            page.saved()
        }
    }

    RowLayout {
        visible: !page.mobile && !page.preset
        spacing: page.width < 720 ? 14 : 24
        Repeater {
            model: ["general", "preprocessing", "shortcuts", "system"]
            delegate: PanelControls.Action {
                required property int index
                required property string modelData
                objectName: "section-" + modelData
                text: qsTrId("settings." + modelData)
                font.pixelSize: page.width < 760 ? DesktopStyle.field : DesktopStyle.title
                tab: true; selected: page.section === index
                onClicked: page.section = index
            }
        }
        Item { Layout.fillWidth: true }
        PanelControls.Action { text: qsTrId("setup.import"); font.pixelSize: 13; onClicked: page.importLink() }
    }
    PreprocessingSettings {
        id: processor
        visible: page.preprocessing
        Layout.fillWidth: true; Layout.fillHeight: true
        controller: page.controller
        mobile: page.mobile
        onReveal: field => page.reveal(field)
    }
    SystemSettings {
        visible: page.section === Preferences.System
        Layout.fillWidth: true
        Layout.fillHeight: true
        controller: page.controller
    }
    Item {
        visible: page.section === Preferences.Shortcuts
        Layout.fillWidth: true; Layout.fillHeight: true
        Loader {
            width: parent.width
            sourceComponent: page.shortcutPanel
        }
    }
    GridLayout {
        id: generalForm
        columns: 1
        visible: page.general
        enabled: !page.controller.keyringBusy
        Layout.fillHeight: true; Layout.fillWidth: true
        Item {
            Layout.fillHeight: true
            parent: page.mobile ? selection.credentialSlot : generalForm
            Layout.fillWidth: true
            // A zero implicit height lets the layout reuse the previous download row's height.
            Layout.preferredHeight: page.mobile ? services.implicitHeight : -1
            Flickable {
                id: scroll
                objectName: "serviceSettings"
                interactive: !page.mobile
                anchors.fill: parent
                contentHeight: services.implicitHeight
                // On mobile the outer page already clips and scrolls the entire form.
                clip: interactive
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: PanelControls.Bar { visible: scroll.interactive && size < 1 }
                Connections {
                    target: draft
                    function onTranslatorChanged() { scroll.contentY = 0 }
                    function onLexiconChanged() { scroll.contentY = 0 }
                }
                Connections {
                    target: page.mobile ? null : page.Window.window
                    enabled: scroll.visible
                    function onActiveFocusItemChanged() {
                        Qt.callLater(scroll.revealKeyboardFocus, page.Window.window?.activeFocusItem)
                    }
                }
                function revealKeyboardFocus(field: var) {
                    if (!field?.activeFocus || (field.focusReason !== Qt.TabFocusReason
                                                && field.focusReason !== Qt.BacktabFocusReason))
                        return
                    for (let item = field.parent; item; item = item.parent) {
                        if (item === scroll.contentItem) {
                            page.reveal(field)
                            return
                        }
                    }
                }
                ColumnLayout {
                    id: services
                    width: scroll.width - (page.mobile ? 0 : 14)
                    spacing: page.mobile ? 0 : 7
                    ServiceSelection {
                        id: selection
                        parent: page.mobile ? generalForm : services
                        editor: draft
                        Layout.bottomMargin: page.mobile ? 0 : 20
                    }
                    SettingsControls.Divider {
                        visible: page.mobile && !page.advanced && !draft.multipleGroups &&
                                 (!draft.offline || !offline.installed || offline.downloading)
                        mobile: true
                    }
                    OfflinePanel {
                        id: offline
                        mobile: page.mobile
                        advanced: draft.advanced
                        Layout.fillWidth: true
                        visible: draft.offline
                        controller: page.controller
                        pair: selection.pair
                    }
                    ChatGptPanel {
                        id: chatPanel
                        mobile: page.mobile
                        multipleGroups: draft.multipleGroups
                        choicePopup: page.choicePopup
                        staging: !!page.preset
                        preferredModel: page.preset?.chatgptModel || ""
                        Layout.fillWidth: true
                        visible: draft.usesChatGpt && !draft.advanced
                        controller: page.controller
                        translates: !!draft.translator?.chatgpt
                        defines: !!draft.lexicon?.chatgpt
                    }
                    SettingsControls.ReasoningChoice {
                        id: chatEffort
                        editor: draft
                        applies: !!draft.translator?.chatgpt && !!draft.translator?.supportsEffort
                                 && !!page.controller.chatgpt.models?.length
                    }
                    Repeater {
                        id: credentials
                        model: draft.config.credentials.slice().reverse()
                        delegate: CredentialSettings { editor: draft; actions: removals }
                    }
                    SettingsControls.Hint {
                        visible: draft.usesKeys && (!page.mobile || (!draft.config.storeAvailable && !draft.advanced))
                        mobile: page.mobile
                        indented: true; lineHeight: 1.2
                        text: page.mobile ? qsTrId("mobile.noStore") : qsTrId("settings.urlHint")
                    }
                    TranslationSettings {
                        id: policy
                        editor: draft
                    }
                    VectorSettings {
                        id: vectors
                        editor: draft
                        actions: removals
                    }
                    SettingsControls.Action {
                        visible: draft.advanced && draft.usesChatGpt && !!chatPanel.connection.enabled && !chatPanel.needsReload
                        enabled: !chatPanel.connection.busy
                        text: qsTrId("mobile.reloadModels")
                        onClicked: page.controller.reloadChatGptModels()
                    }
                    ColumnLayout {
                        id: removals
                        visible: draft.advanced
                        Layout.fillWidth: true; spacing: 0
                    }
                    SettingsControls.Divider { visible: !page.mobile && draft.lexicon?.id === "free-dictionary" }
                    Text {
                        visible: !page.mobile && draft.lexicon?.id === "free-dictionary"
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap; color: DesktopStyle.soft; font.pixelSize: 13
                        text: qsTrId("settings.free").arg(draft.lexicon?.label || "")
                    }
                }
            }
        }
    }
    Rectangle {
        visible: page.general && !page.mobile
        Layout.fillWidth: true; implicitHeight: 1; color: DesktopStyle.rule
    }
    GridLayout {
        columns: 3
        visible: page.general && !page.mobile
        Layout.fillWidth: true
        columnSpacing: 12
        rowSpacing: 10
        SettingsControls.Option {
            editor: draft
            id: remember
            objectName: "remember"
            visible: page.usesKeys && draft.config.storeAvailable
            checked: true
            enabled: !page.controller.keyringBusy
            text: qsTrId("settings.remember")
        }
        Text {
            Layout.fillWidth: true; wrapMode: Text.Wrap
            text: (!page.mobile && page.error) || (page.controller.keyringBusy ? qsTrId("settings.busy")
                  : draft.offline && !page.usesKeys ? qsTrId("offline.saveHint")
                  : !page.usesKeys ? qsTrId("chatgpt.saveHint")
                  : !draft.config.storeAvailable ? qsTrId("settings.unavailable")
                  : remember.checked ? qsTrId("settings.privacy") : qsTrId("settings.session"))
            color: page.error ? DesktopStyle.danger : DesktopStyle.soft; font.pixelSize: 13
        }
        PanelControls.Action {
            id: save
            objectName: "save"
            visible: !page.mobile
            text: qsTrId("settings.save"); primary: true
            enabled: !page.controller.keyringBusy && selection.valid &&
                     (!draft.usesChatGpt || (page.controller.chatgpt.ready && !page.controller.chatgpt.busy)) &&
                     draft.validModels
            onClicked: page.saveChanges()
        }
    }
    SettingsControls.Divider { visible: advancedLink.visible || (importLink.visible && services.implicitHeight > 0); mobile: true }
    SettingsControls.Action {
        objectName: "openPreprocessing"
        visible: page.mobile && page.general && !page.advanced && !page.preset
        text: qsTrId("settings.preprocessing"); navigation: true
        onClicked: page.section = Preferences.Preprocessing
    }
    SettingsControls.Action {
        id: advancedLink
        objectName: "advancedSettings"
        visible: page.mobile && page.general && !draft.advanced && (!page.preset || !draft.offline || offline.installed)
        text: qsTrId("mobile.advanced"); navigation: true
        onClicked: page.advanced = true
    }
    SettingsControls.Action {
        id: importLink
        visible: draft.advanced && !page.preset
        text: qsTrId("setup.import")
        onClicked: page.importLink()
    }
    SettingsControls.Divider { visible: page.mobile; mobile: true }
}
