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
    property Flickable mobileScroll
    property var preset: null
    property bool dirty: false
    readonly property bool canSave: save.enabled
    function saveChanges() { if (canSave) save.commit() }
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
    function issue(message: string, field: Item) {
        if (error)
            return
        error = message
        Qt.callLater(reveal, field)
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
            provider.draft = service
            dirty = true
            if (usesKeys)
                controller.prepareOnline()
        }
        if (pair) {
            pairChoice.draft = pair
            dirty = true
        }
    }
    signal saved()
    signal importLink()
    signal collect(var options)
    enum Section { General, Shortcuts, System }
    property int section: Preferences.General
    readonly property bool general: section === Preferences.General
    property string error: ""
    readonly property var config: {
        const saved = controller.preferences
        if (!preset)
            return saved
        return Object.assign({}, saved, preset, {
            baseUrls: Object.assign({}, saved.baseUrls, preset.baseUrls || {})
        })
    }
    readonly property var translator: config.translators[provider.currentIndex]
    readonly property bool offline: translator?.offline === true
    readonly property var lexicon: offline ? null : config.dictionaries[dictionary.currentIndex]
    readonly property bool inference: [translator, lexicon].some(service =>
                                       service?.key && service.inference)
    readonly property bool usesKeys: !!translator?.key || !!lexicon?.key
    readonly property bool usesChatGpt: !!translator?.chatgpt || !!lexicon?.chatgpt
    onUsesChatGptChanged: if (usesChatGpt) controller.prepareChatGpt()
    Component.onCompleted: if (preset && usesKeys) controller.prepareOnline()
    property string modelName: config.model
    onTranslatorChanged: error = ""
    onLexiconChanged: error = ""
    spacing: 14

    Connections {
        target: page.controller
        function onSaveFinished(message) {
            page.error = message
            if (!message) {
                if (page.preset && page.usesChatGpt && chatPanel.selectedModel)
                    page.controller.chooseChatGptModel(chatPanel.selectedModel)
                provider.draft = ""
                dictionary.draft = ""
                page.modelName = page.config.model
                page.dirty = false
                page.saved()
            }
        }
    }

    component Caption: Text {
        color: "#475571"; font.pixelSize: 13; font.weight: Font.Medium
    }
    component Hint: Text {
        Layout.fillWidth: true; wrapMode: Text.Wrap
        color: "#68738a"; font.pixelSize: 12; lineHeight: 1.15
    }
    component Field: TextField {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: page.mobile ? 48 : 40; leftPadding: 12; rightPadding: 12
        color: "#1e2841"; placeholderTextColor: "#8490a7"; font.pixelSize: 14
        selectByMouse: true
        // Service fields contain case-sensitive identifiers, URLs or keys.
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        onTextEdited: { page.error = ""; page.dirty = true }
        onActiveFocusChanged: if (activeFocus && page.mobile) Qt.callLater(page.reveal, this)
        background: Rectangle {
            radius: 9; color: "#f9fafe"; border.color: parent.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    component Choice: ComboBox {
        id: choice
        required property string selectedId
        required property string heading
        Accessible.name: heading
        Connections {
            target: choice
            function onActivated() { page.error = ""; page.dirty = true }
        }
        contentItem: Text {
            text: choice.displayText
            verticalAlignment: Text.AlignVCenter
            wrapMode: page.mobile ? Text.WordWrap : Text.NoWrap
            maximumLineCount: page.mobile ? 2 : 1
            elide: Text.ElideRight
            color: "#202a42"
            font.pixelSize: 14
            leftPadding: page.mobile ? 0 : 12
            opacity: choice.enabled ? 1 : 0.55
        }
        Component.onCompleted: {
            if (page.choicePopup)
                popup = page.choicePopup.createObject(choice, { field: choice })
        }
        currentIndex: model ? model.findIndex(item => item.id === selectedId) : -1
        textRole: "label"; valueRole: "id"
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: page.mobile ? 48 : form.compact ? 32 : 40; leftPadding: 12; font.pixelSize: 14
        palette.text: "#1e2841"; palette.buttonText: "#1e2841"
        palette.base: "#ffffff"; palette.window: "#ffffff"; palette.windowText: "#1e2841"
        palette.highlight: "#5149dd"; palette.highlightedText: "white"
        background: Rectangle {
            radius: 9; color: "#f9fafe"; border.color: parent.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    component ReasoningChoice: ColumnLayout {
        id: reasoning
        Layout.fillWidth: true
        Layout.topMargin: 5
        spacing: 6
        Caption { text: qsTrId("settings.reasoningEffort") }
        Choice {
            id: effort
            heading: qsTrId("settings.reasoningEffort")
            objectName: reasoning.visible ? "reasoningEffort" : ""
            property string draft: ""
            model: page.config.effortLevels
            selectedId: draft || (page.preset?.translationId === page.translator?.id && page.preset?.reasoningEffort)
                        || page.translator?.reasoningEffort || "default"
            onActivated: draft = currentValue
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap; color: "#68738a"; font.pixelSize: 12
            text: qsTrId("settings.effortHint")
        }
        Connections {
            target: page
            function onCollect(options) {
                if (reasoning.visible)
                    options.reasoningEffort = effort.currentValue
            }
            function onSaved() { effort.draft = "" }
        }
    }
    component Option: CheckBox {
        id: option
        font.pixelSize: 13
        leftPadding: 0; spacing: 8
        indicator: Rectangle {
            implicitWidth: 19; implicitHeight: 19
            anchors.verticalCenter: parent.verticalCenter
            radius: 5
            border.color: option.checked || option.visualFocus ? "#5149dd" : "#bec7d7"
            color: option.checked ? "#5149dd" : "white"
            Text {
                anchors.centerIn: parent
                text: "✓"; color: "white"; font.pixelSize: 13; font.bold: true
            }
        }
        contentItem: Text {
            leftPadding: option.indicator.width + option.spacing
            verticalAlignment: Text.AlignVCenter
            text: option.text; color: "#475571"; font.pixelSize: 13
        }
        onToggled: { page.error = ""; page.dirty = true }
        Layout.minimumHeight: page.mobile ? 48 : 0
    }
    component Card: Rectangle {
        Layout.fillHeight: true
        radius: 17; color: "white"; border.color: "#dfe4ee"
    }
    component Divider: Rectangle {
        Layout.fillWidth: true
        Layout.topMargin: 9; Layout.bottomMargin: 9
        implicitHeight: 1; color: "#e7eaf2"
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
        columns: page.mobile ? 1 : 2
        visible: page.general
        enabled: !page.controller.keyringBusy
        columnSpacing: 16
        rowSpacing: 14
        Layout.fillHeight: true
        Layout.fillWidth: true
        Card {
            Layout.preferredWidth: page.mobile ? 1 : Math.max(264, page.width * 0.38)
            Layout.fillWidth: page.mobile
            implicitHeight: page.mobile ? form.implicitHeight + 24 : 0
            Option {
                id: closeOnClickOutside
                visible: !page.mobile
                objectName: "closeOnClickOutside"
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 20 }
                checked: page.config.closeOnClickOutside
                text: qsTrId("settings.closeOnClickOutside")
            }
            Flickable {
                id: choices
                anchors {
                    left: parent.left; right: parent.right; top: parent.top
                    bottom: page.mobile ? parent.bottom : closeOnClickOutside.top; margins: page.mobile ? 12 : 20
                }
                interactive: !page.mobile
                contentHeight: form.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                GridLayout {
                    id: form
                    columns: page.mobile ? 2 : 1
                    columnSpacing: 10
                    width: choices.width
                    readonly property bool compact: !page.mobile && choices.height < 410
                    readonly property int sectionMargin: page.mobile ? 0 : compact ? 2 : 9
                    rowSpacing: page.mobile ? 5 : compact ? 3 : 7
                    Caption { text: page.mobile ? qsTrId("mobile.service") : qsTrId("settings.translator") }
                    Choice {
                        id: provider
                        heading: qsTrId("settings.translator")
                        objectName: "provider"
                        property string draft: ""
                        model: page.config.translators
                        selectedId: draft || page.config.translationId
                        onActivated: {
                            draft = currentValue
                            if (page.usesKeys)
                                page.controller.prepareOnline()
                        }
                    }
                    Caption { visible: !page.offline; text: page.mobile ? qsTrId("settings.definition") : qsTrId("settings.dictionary"); Layout.topMargin: form.sectionMargin }
                    Choice {
                        id: dictionary
                        heading: qsTrId("settings.definition")
                        visible: !page.offline
                        objectName: "dictionary"
                        model: page.config.dictionaries
                        property string draft: ""
                        selectedId: draft || page.config.dictionaryId
                        onActivated: {
                            draft = currentValue
                            if (page.usesKeys)
                                page.controller.prepareOnline()
                        }
                    }
                    Caption { visible: page.offline; text: page.mobile ? qsTrId("mobile.pair") : qsTrId("offline.pair"); Layout.topMargin: form.sectionMargin }
                    Choice {
                        id: pairChoice
                        heading: qsTrId("offline.pair")
                        objectName: "offlinePair"
                        visible: page.offline
                        enabled: !page.controller.offline.active
                        model: page.config.offlineModels
                        property string draft: ""
                        selectedId: draft || page.config.offlineModel
                    }
                    Divider { Layout.columnSpan: form.columns; Layout.topMargin: form.sectionMargin; Layout.bottomMargin: form.sectionMargin }
                    Caption { visible: !page.offline; text: page.mobile ? qsTrId("mobile.target") : qsTrId("settings.target") }
                    Choice {
                        id: language
                        heading: qsTrId("settings.target")
                        visible: !page.offline
                        objectName: "language"
                        model: page.config.targets
                        selectedId: page.config.language
                    }
                    Caption { text: page.mobile ? "OCR" : qsTrId("settings.ocr"); Layout.topMargin: form.sectionMargin }
                    Choice {
                        id: ocr
                        heading: qsTrId("settings.ocr")
                        objectName: "ocr"
                        model: page.config.ocrOptions
                        selectedId: page.config.ocr
                    }
                    Caption { text: page.mobile ? qsTrId("mobile.interface") : qsTrId("settings.interface"); Layout.topMargin: form.sectionMargin }
                    Choice {
                        id: uiLanguage
                        heading: qsTrId("settings.interface")
                        objectName: "uiLanguage"
                        model: page.config.uiLanguages
                        selectedId: page.config.uiLanguage
                    }
                }
            }
        }
        Card {
            Layout.fillWidth: true
            implicitHeight: page.mobile ? services.implicitHeight + 40 : 0
            Flickable {
                id: scroll
                objectName: "serviceSettings"
                interactive: !page.mobile
                anchors { fill: parent; margins: 20 }
                contentHeight: services.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                Connections {
                    target: page
                    function onTranslatorChanged() { scroll.contentY = 0 }
                    function onLexiconChanged() { scroll.contentY = 0 }
                }
                ColumnLayout {
                    id: services
                    width: scroll.width
                    spacing: 10
                    OfflinePanel {
                        mobile: page.mobile
                        Layout.fillWidth: true
                        visible: page.offline
                        controller: page.controller
                        pair: page.config.offlineModels[pairChoice.currentIndex]
                    }
                    ChatGptPanel {
                        id: chatPanel
                        mobile: page.mobile
                        staging: !!page.preset
                        preferredModel: page.preset?.chatgptModel || ""
                        Layout.fillWidth: true
                        visible: page.usesChatGpt
                        controller: page.controller
                        translates: !!page.translator?.chatgpt
                        defines: !!page.lexicon?.chatgpt
                    }
                    ReasoningChoice {
                        visible: !!page.translator?.chatgpt && !!page.translator?.supportsEffort && !!page.controller.chatgpt.models?.length
                    }
                    Repeater {
                        // Keep drafts alive when changing choices. Only the active forms participate in save.
                        model: page.config.credentials.slice().reverse()
                        delegate: ColumnLayout {
                            id: credential
                            required property var modelData
                            readonly property bool translates: page.translator?.key === modelData.id
                            readonly property bool defines: page.lexicon?.key === modelData.id
                            readonly property var service: translates ? page.translator : defines ? page.lexicon : null
                            readonly property bool missing: !!page.preset && !modelData.ready && !secret.text.trim()
                            property bool removeKey: false
                            visible: !!service
                            Layout.fillWidth: true
                            spacing: 6
                            Connections {
                                target: page
                                function onCollect(options) {
                                    if (!credential.service)
                                        return
                                    if (credential.missing) {
                                        page.issue(qsTrId("setup.keyRequired").arg(credential.modelData.label), secret)
                                        return
                                    }
                                    if (credential.removeKey)
                                        options.removeKeys.push(credential.modelData.id)
                                    else
                                        options.keys[credential.modelData.id] = secret.text
                                }
                                function onSaved() {
                                    secret.clear()
                                    credential.removeKey = false
                                }
                            }
                            Divider { visible: !credential.translates }
                            RowLayout {
                                Layout.bottomMargin: 4
                                Text {
                                    Layout.fillWidth: true
                                    text: credential.service?.label || ""
                                    color: "#202a42"; font.pixelSize: 17; font.bold: true
                                    fontSizeMode: Text.HorizontalFit; minimumPixelSize: 13
                                }
                                Rectangle {
                                    implicitHeight: 23; implicitWidth: role.implicitWidth + 16
                                    radius: 7; color: "#eeedff"
                                    Text {
                                        id: role
                                        anchors.centerIn: parent
                                        text: credential.translates && credential.defines ? qsTrId("settings.shared")
                                              : credential.translates ? qsTrId("settings.translation") : qsTrId("settings.definition")
                                        color: "#5149dd"; font.pixelSize: 12
                                    }
                                }
                            }
                            RowLayout {
                                Caption { text: qsTrId("settings.key").arg(credential.modelData.label) }
                                Item { Layout.fillWidth: true }
                                AbstractButton {
                                    visible: !page.preset && credential.modelData.managed
                                    objectName: "remove-" + credential.modelData.id
                                    implicitWidth: contentItem.implicitWidth
                                    implicitHeight: page.mobile ? 48 : 21
                                    contentItem: Text {
                                        verticalAlignment: Text.AlignVCenter
                                        text: credential.removeKey ? qsTrId("settings.undo") : qsTrId("settings.remove")
                                        color: credential.removeKey ? "#5149dd" : "#b25038"; font.pixelSize: 12
                                    }
                                    onClicked: {
                                        page.dirty = true
                                        credential.removeKey = !credential.removeKey
                                        if (credential.removeKey)
                                            secret.clear()
                                        page.error = ""
                                    }
                                }
                            }
                            Field {
                                id: secret
                                objectName: credential.modelData.id
                                echoMode: TextInput.Password
                                enabled: !credential.removeKey
                                placeholderText: credential.removeKey ? qsTrId("settings.removing")
                                    : !credential.modelData.ready ? qsTrId("settings.enterKey")
                                    : !credential.modelData.managed ? qsTrId("settings.envKey")
                                    : credential.modelData.stored ? qsTrId("settings.keepKey") : qsTrId("settings.temporary")
                            }
                            ColumnLayout {
                                visible: !!credential.service?.inference
                                Layout.topMargin: 5; Layout.fillWidth: true
                                Caption { text: qsTrId("settings.model") }
                                Field {
                                    objectName: "modelName-" + credential.modelData.id
                                    text: page.modelName
                                    placeholderText: qsTrId("settings.modelId")
                                    onTextChanged: if (visible) page.modelName = text
                                }
                            }
                            ReasoningChoice {
                                visible: credential.translates && !!credential.service?.supportsEffort
                            }
                            Repeater {
                                model: page.config.endpoints.filter(item => item.key === credential.modelData.id)
                                delegate: ColumnLayout {
                                    id: endpoint
                                    required property var modelData
                                    visible: credential.service?.id === modelData.id
                                    Layout.topMargin: 5; Layout.fillWidth: true
                                    Caption { text: qsTrId("settings.baseUrl").arg(endpoint.modelData.label) }
                                    Field {
                                        id: address
                                        objectName: "baseUrl-" + endpoint.modelData.id
                                        text: page.config.baseUrls[endpoint.modelData.id] || ""
                                        placeholderText: endpoint.modelData.defaultBaseUrl
                                        onTextChanged: trust.checked = false
                                    }
                                    readonly property string destination: address.text.trim() || modelData.defaultBaseUrl
                                    readonly property bool changed: !!page.preset && destination !==
                                        (page.controller.preferences.baseUrls[modelData.id] || modelData.defaultBaseUrl)
                                    Hint {
                                        visible: endpoint.changed
                                        color: "#a13d28"
                                        textFormat: Text.PlainText
                                        text: qsTrId("setup.destination").arg(endpoint.destination)
                                    }
                                    Option {
                                        id: trust
                                        objectName: "trust-" + endpoint.modelData.id
                                        visible: endpoint.changed
                                        text: qsTrId("setup.trust")
                                    }
                                    Connections {
                                        target: page
                                        function onCollect(options) {
                                            if (credential.service?.id !== endpoint.modelData.id)
                                                return
                                            if (endpoint.changed && !trust.checked && !credential.missing)
                                                page.issue(qsTrId("setup.confirmAddress"), trust)
                                            options.baseUrls[endpoint.modelData.id] = address.text.trim()
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Text {
                        visible: page.usesKeys
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap; color: "#68738a"; font.pixelSize: 12; lineHeight: 1.2
                        text: page.mobile ? qsTrId("mobile.urlHint") : qsTrId("settings.urlHint")
                    }
                    ColumnLayout {
                        visible: !!page.translator?.inference
                        Layout.fillWidth: true
                        spacing: 7
                        Divider {}
                        Caption { text: qsTrId("settings.glossaryStrategy") }
                        Choice {
                            id: strategy
                            objectName: "glossaryStrategy"
                            heading: qsTrId("settings.glossaryStrategy")
                            selectedId: page.config.glossaryStrategy
                            model: [{id: "reader", label: qsTrId("strategy.reader")},
                                    {id: "translator", label: qsTrId("strategy.translator")},
                                    {id: "innovator", label: qsTrId("strategy.innovator")}]
                        }
                        Hint {
                            text: strategy.currentValue === "reader" ? qsTrId("strategy.readerHint")
                                  : strategy.currentValue === "innovator" ? qsTrId("strategy.innovatorHint")
                                  : qsTrId("strategy.translatorHint")
                        }
                        Caption { text: qsTrId("settings.sourceTolerance"); Layout.topMargin: 6 }
                        Choice {
                            id: tolerance
                            objectName: "sourceTolerance"
                            heading: qsTrId("settings.sourceTolerance")
                            selectedId: page.config.sourceTolerance
                            model: [{id: "strict", label: qsTrId("tolerance.strict")},
                                    {id: "names", label: qsTrId("tolerance.names")},
                                    {id: "unchecked", label: qsTrId("tolerance.unchecked")}]
                        }
                        Hint {
                            text: tolerance.currentValue === "strict" ? qsTrId("tolerance.strictHint")
                                  : tolerance.currentValue === "unchecked" ? qsTrId("tolerance.uncheckedHint")
                                  : qsTrId("tolerance.namesHint")
                        }
                        Option {
                            id: thinking
                            objectName: "sequentialThinking"
                            text: qsTrId("settings.sequentialThinking")
                            checked: page.config.sequentialThinking
                        }
                        Option {
                            id: review
                            objectName: "loopConfirm"
                            text: qsTrId("settings.loopConfirm")
                            checked: page.config.loopConfirm
                        }
                        Hint { text: qsTrId("settings.reviewHint") }
                    }
                    Divider { visible: page.lexicon?.id === "free-dictionary" }
                    Text {
                        visible: page.lexicon?.id === "free-dictionary"
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap; color: "#475571"; font.pixelSize: 13
                        text: qsTrId("settings.free").arg(page.lexicon?.label || "")
                    }
                }
            }
        }
    }
    GridLayout {
        columns: page.mobile ? 1 : 3
        visible: page.general
        Layout.fillWidth: true
        columnSpacing: 12
        rowSpacing: 10
        Option {
            id: remember
            objectName: "remember"
            visible: page.usesKeys && page.config.storeAvailable
            checked: true
            enabled: !page.controller.keyringBusy
            text: qsTrId("settings.remember")
        }
        Text {
            Layout.fillWidth: true; wrapMode: Text.Wrap
            text: (!page.mobile && page.error) || (page.controller.keyringBusy ? qsTrId("settings.busy")
                  : page.offline ? qsTrId("offline.saveHint")
                  : !page.usesKeys ? qsTrId("chatgpt.saveHint")
                  : !page.config.storeAvailable ? qsTrId("settings.unavailable")
                  : remember.checked ? (page.mobile ? qsTrId("mobile.keys") : qsTrId("settings.privacy")) : qsTrId("settings.session"))
            color: !page.mobile && page.error ? "#bd4f30" : "#68738a"; font.pixelSize: 13
        }
        Button {
            id: save
            visible: !page.mobile
            text: qsTrId("settings.save"); implicitWidth: 120; implicitHeight: 42
            objectName: "save"
            enabled: !page.controller.keyringBusy && provider.currentIndex >= 0 &&
                     (page.offline ? pairChoice.currentIndex >= 0 : dictionary.currentIndex >= 0) &&
                     (!page.usesChatGpt || (page.controller.chatgpt.ready && !page.controller.chatgpt.busy)) &&
                     (!page.inference || page.modelName.trim().length > 0)
            background: Rectangle { radius: 10; color: !save.enabled ? "#979aae" : save.down ? "#3930af" : "#5149dd" }
            contentItem: Text {
                text: save.text; color: "white"; font.pixelSize: 14; font.bold: true
                horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            }
            onClicked: commit()
            function commit() {
                page.error = ""
                const options = {
                    translationId: provider.currentValue, offlineModel: pairChoice.currentValue,
                    language: page.offline ? page.config.language : language.currentValue,
                    dictionaryId: page.offline ? page.config.dictionaryId : dictionary.currentValue, ocr: ocr.currentValue,
                    uiLanguage: uiLanguage.currentValue, baseUrls: {},
                    closeOnClickOutside: closeOnClickOutside.checked,
                    glossaryStrategy: strategy.currentValue, sourceTolerance: tolerance.currentValue,
                    sequentialThinking: thinking.checked, loopConfirm: review.checked,
                    model: page.inference ? page.modelName.trim() : page.config.model,
                    keys: {}, removeKeys: [], remember: remember.visible && remember.checked
                }
                page.collect(options)
                if (!page.error)
                    page.controller.apply(options)
            }
        }
    }
    Button {
        visible: page.mobile && !page.preset
        Layout.fillWidth: true
        implicitHeight: 48
        flat: true
        text: qsTrId("setup.import")
        palette.buttonText: "#5149dd"
        onClicked: page.importLink()
    }
}
