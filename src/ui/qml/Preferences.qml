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
    onAdvancedChanged: {
        if (mobileScroll) {
            mobileScroll.cancelFlick()
            mobileScroll.contentY = 0
        }
    }
    property var preset: null
    readonly property alias dirty: draft.dirty
    readonly property alias error: draft.error
    readonly property bool canSave: save.enabled

    SettingsDraft {
        id: draft
        controller: page.controller
        mobile: page.mobile
        advancedPage: page.advanced
        onSwitchPage: page.advanced = !page.advanced
        compact: selection.compact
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
        if (pair)
            draft.offlineModel = pair
        if (service || pair)
            draft.edit()
    }

    function saveChanges() {
        if (!canSave || draft.submitting)
            return
        draft.error = ""
        const options = Object.assign({}, selection.values(), policy.values(), {
            model: draft.inference ? draft.modelName.trim() : draft.config.model,
            baseUrls: {}, keys: {}, removeKeys: [],
            remember: mobile ? draft.usesKeys && draft.config.storeAvailable : remember.visible && remember.checked
        })
        if (chatEffort.applies)
            options.reasoningEffort = chatEffort.value
        for (let i = 0; i < credentials.count; ++i) {
            const entry = (credentials.itemAt(i) as CredentialSettings).changes()
            if (draft.error)
                return
            if (!entry)
                continue
            if (entry.remove)
                options.removeKeys.push(entry.id)
            else if (entry.key)
                options.keys[entry.id] = entry.key
            if (entry.url !== undefined)
                options.baseUrls[entry.serviceId] = entry.url
            if (entry.effort)
                options.reasoningEffort = entry.effort
        }
        draft.submitting = true
        controller.apply(options)
    }

    signal saved()
    signal importLink()
    enum Section { General, Shortcuts, System }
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
            draft.reset()
            page.saved()
        }
    }

    component Card: Rectangle {
        Layout.fillHeight: true
        radius: page.mobile ? 0 : 17; color: page.mobile ? "transparent" : "white"
        border.color: "#dfe4ee"; border.width: page.mobile ? 0 : 1
    }
    component SectionLink: AbstractButton {
        id: link
        required property int destination
        visible: page.general || page.section === destination
        Accessible.name: page.general ? text : qsTrId("settings.back")
        implicitHeight: 32; implicitWidth: contentItem.implicitWidth
        contentItem: Text {
            text: page.general ? link.text + "  →" : "←  " + qsTrId("settings.back")
            color: "#5149dd"; font.pixelSize: 14; font.bold: true
            verticalAlignment: Text.AlignVCenter
        }
        onClicked: page.section = page.general ? destination : Preferences.General
    }
    RowLayout {
        visible: !page.mobile && !page.preset
        spacing: 18
        Text {
            text: page.general ? qsTrId("settings.general")
                  : page.section === Preferences.Shortcuts ? qsTrId("settings.shortcuts") : qsTrId("settings.system")
            font.pixelSize: 21; font.bold: true; color: "#202a42"
        }
        Item { Layout.fillWidth: true }
        Button {
            visible: page.general
            flat: true
            text: qsTrId("setup.import")
            palette.buttonText: "#5149dd"
            onClicked: page.importLink()
        }
        SectionLink {
            objectName: "toggleSystem"
            destination: Preferences.System
            text: qsTrId("settings.system")
        }
        SectionLink {
            objectName: "toggleShortcuts"
            destination: Preferences.Shortcuts
            text: qsTrId("settings.shortcuts")
        }
    }
    SystemSettings {
        visible: page.section === Preferences.System
        Layout.fillWidth: true
        Layout.fillHeight: true
        controller: page.controller
    }
    Card {
        visible: page.section === Preferences.Shortcuts
        Layout.fillWidth: true
        Loader {
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 22 }
            sourceComponent: page.shortcutPanel
        }
    }
    GridLayout {
        id: generalForm
        columns: page.mobile ? 1 : 2
        visible: page.general
        enabled: !page.controller.keyringBusy
        columnSpacing: page.mobile ? 0 : 16
        rowSpacing: page.mobile ? 0 : 14
        Layout.fillHeight: true
        Layout.fillWidth: true
        ServiceSelection {
            id: selection
            editor: draft
        }
        Card {
            parent: page.mobile ? selection.credentialSlot : generalForm
            Layout.fillWidth: true
            // A zero implicit height lets the layout reuse the previous download row's height.
            Layout.preferredHeight: page.mobile ? services.implicitHeight : -1
            Flickable {
                id: scroll
                objectName: "serviceSettings"
                interactive: !page.mobile
                anchors { fill: parent; margins: page.mobile ? 0 : 20 }
                contentHeight: services.implicitHeight
                // On mobile the outer page already clips and scrolls the entire form.
                clip: interactive
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { visible: scroll.interactive }
                Connections {
                    target: draft
                    function onTranslatorChanged() { scroll.contentY = 0 }
                    function onLexiconChanged() { scroll.contentY = 0 }
                }
                ColumnLayout {
                    id: services
                    width: scroll.width
                    spacing: page.mobile ? 0 : 10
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
                        lineHeight: 1.2
                        text: page.mobile ? qsTrId("mobile.noStore") : qsTrId("settings.urlHint")
                    }
                    TranslationSettings {
                        id: policy
                        editor: draft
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
                        wrapMode: Text.Wrap; color: "#475571"; font.pixelSize: 13
                        text: qsTrId("settings.free").arg(draft.lexicon?.label || "")
                    }
                }
            }
        }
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
            visible: draft.usesKeys && draft.config.storeAvailable
            checked: true
            enabled: !page.controller.keyringBusy
            text: qsTrId("settings.remember")
        }
        Text {
            Layout.fillWidth: true; wrapMode: Text.Wrap
            text: (!page.mobile && page.error) || (page.controller.keyringBusy ? qsTrId("settings.busy")
                  : draft.offline ? qsTrId("offline.saveHint")
                  : !draft.usesKeys ? qsTrId("chatgpt.saveHint")
                  : !draft.config.storeAvailable ? qsTrId("settings.unavailable")
                  : remember.checked ? qsTrId("settings.privacy") : qsTrId("settings.session"))
            color: !page.mobile && page.error ? "#bd4f30" : "#68738a"; font.pixelSize: 13
        }
        Button {
            id: save
            objectName: "save"
            visible: !page.mobile
            text: qsTrId("settings.save"); implicitWidth: 120; implicitHeight: 42
            enabled: !page.controller.keyringBusy && selection.valid &&
                     (!draft.usesChatGpt || (page.controller.chatgpt.ready && !page.controller.chatgpt.busy)) &&
                     (!draft.inference || draft.modelName.trim().length > 0)
            background: Rectangle { radius: 10; color: !save.enabled ? "#979aae" : save.down ? "#3930af" : "#5149dd" }
            contentItem: Text {
                text: save.text; color: "white"; font.pixelSize: 14; font.bold: true
                horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            }
            onClicked: page.saveChanges()
        }
    }
    SettingsControls.Divider { visible: advancedLink.visible || (importLink.visible && services.implicitHeight > 0); mobile: true }
    SettingsControls.Action {
        id: advancedLink
        objectName: "advancedSettings"
        visible: page.mobile && !draft.advanced && (!page.preset || !draft.offline || offline.installed)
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
