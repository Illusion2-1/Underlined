pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: page
    required property Controller controller
    property Component shortcutPanel
    property bool mobile: false
    signal saved()
    signal collect(var options)
    enum Section { General, Shortcuts, System }
    property int section: Preferences.General
    readonly property bool general: section === Preferences.General
    property string error: ""
    readonly property var config: controller.preferences
    readonly property var translator: config.translators[provider.currentIndex]
    readonly property bool offline: translator?.offline === true
    readonly property var lexicon: offline ? null : config.dictionaries[dictionary.currentIndex]
    readonly property bool inference: [translator, lexicon].some(service =>
                                       service?.key && service.inference)
    readonly property bool usesKeys: !!translator?.key || !!lexicon?.key
    readonly property bool usesChatGpt: !!translator?.chatgpt || !!lexicon?.chatgpt
    onUsesChatGptChanged: if (usesChatGpt) controller.prepareChatGpt()
    property string modelName: config.model
    onTranslatorChanged: error = ""
    onLexiconChanged: error = ""
    spacing: 14

    Connections {
        target: page.controller
        function onSaveFinished(message) {
            page.error = message
            if (!message) {
                provider.draft = ""
                dictionary.draft = ""
                page.modelName = page.config.model
                page.saved()
            }
        }
    }

    component Caption: Text {
        color: "#475571"; font.pixelSize: 13; font.weight: Font.Medium
    }
    component Field: TextField {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: 40; leftPadding: 12; rightPadding: 12
        color: "#1e2841"; placeholderTextColor: "#8490a7"; font.pixelSize: 14
        selectByMouse: true
        onTextEdited: page.error = ""
        background: Rectangle {
            radius: 9; color: "#f9fafe"; border.color: parent.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
    component Choice: ComboBox {
        required property string selectedId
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
            objectName: reasoning.visible ? "reasoningEffort" : ""
            property string draft: ""
            model: page.config.effortLevels
            selectedId: draft || page.translator?.reasoningEffort || "default"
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
        onToggled: page.error = ""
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
        visible: !page.mobile
        spacing: 24
        Text {
            text: page.general ? qsTrId("settings.general")
                  : page.section === Preferences.Shortcuts ? qsTrId("settings.shortcuts") : qsTrId("settings.system")
            font.pixelSize: 21; font.bold: true; color: "#202a42"
        }
        Item { Layout.fillWidth: true }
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
            implicitHeight: page.mobile ? form.implicitHeight + 40 : 0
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
                    bottom: page.mobile ? parent.bottom : closeOnClickOutside.top; margins: 20
                }
                interactive: !page.mobile
                contentHeight: form.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                ColumnLayout {
                    id: form
                    width: choices.width
                    readonly property bool compact: !page.mobile && choices.height < 410
                    readonly property int sectionMargin: compact ? 2 : 9
                    spacing: compact ? 3 : 7
                    Caption { text: qsTrId("settings.translator") }
                    Choice {
                        id: provider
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
                    Caption { visible: !page.offline; text: page.mobile ? qsTrId("result.dictionary") : qsTrId("settings.dictionary"); Layout.topMargin: form.sectionMargin }
                    Choice {
                        id: dictionary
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
                    Caption { visible: page.offline; text: qsTrId("offline.pair"); Layout.topMargin: form.sectionMargin }
                    Choice {
                        id: pairChoice
                        objectName: "offlinePair"
                        visible: page.offline
                        enabled: !page.controller.offline.active
                        model: page.config.offlineModels
                        selectedId: page.config.offlineModel
                    }
                    Divider { Layout.topMargin: form.sectionMargin; Layout.bottomMargin: form.sectionMargin }
                    Caption { visible: !page.offline; text: qsTrId("settings.target") }
                    Choice {
                        id: language
                        visible: !page.offline
                        objectName: "language"
                        model: page.config.targets
                        selectedId: page.config.language
                    }
                    Caption { text: qsTrId("settings.ocr"); Layout.topMargin: form.sectionMargin }
                    Choice {
                        id: ocr
                        objectName: "ocr"
                        model: page.config.ocrOptions
                        selectedId: page.config.ocr
                    }
                    Caption { text: qsTrId("settings.interface"); Layout.topMargin: form.sectionMargin }
                    Choice {
                        id: uiLanguage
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
                        Layout.fillWidth: true
                        visible: page.offline
                        controller: page.controller
                        pair: page.config.offlineModels[pairChoice.currentIndex]
                    }
                    ChatGptPanel {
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
                            property bool removeKey: false
                            visible: !!service
                            Layout.fillWidth: true
                            spacing: 6
                            Connections {
                                target: page
                                function onCollect(options) {
                                    if (!credential.service)
                                        return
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
                                    visible: credential.modelData.managed
                                    objectName: "remove-" + credential.modelData.id
                                    implicitWidth: contentItem.implicitWidth
                                    implicitHeight: 21
                                    contentItem: Text {
                                        text: credential.removeKey ? qsTrId("settings.undo") : qsTrId("settings.remove")
                                        color: credential.removeKey ? "#5149dd" : "#b25038"; font.pixelSize: 12
                                    }
                                    onClicked: {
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
                                    }
                                    Connections {
                                        target: page
                                        function onCollect(options) {
                                            if (credential.service?.id === endpoint.modelData.id)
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
            text: page.error || (page.controller.keyringBusy ? qsTrId("settings.busy")
                  : page.offline ? qsTrId("offline.saveHint")
                  : !page.usesKeys ? qsTrId("chatgpt.saveHint")
                  : !page.config.storeAvailable ? qsTrId("settings.unavailable")
                  : remember.checked ? (page.mobile ? qsTrId("mobile.keys") : qsTrId("settings.privacy")) : qsTrId("settings.session"))
            color: page.error ? "#bd4f30" : "#68738a"; font.pixelSize: 13
        }
        Button {
            id: save
            Layout.fillWidth: page.mobile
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
            onClicked: {
                const options = {
                    translationId: provider.currentValue, offlineModel: pairChoice.currentValue,
                    language: page.offline ? page.config.language : language.currentValue,
                    dictionaryId: page.offline ? page.config.dictionaryId : dictionary.currentValue, ocr: ocr.currentValue,
                    uiLanguage: uiLanguage.currentValue, baseUrls: {},
                    closeOnClickOutside: closeOnClickOutside.checked,
                    model: page.inference ? page.modelName.trim() : page.config.model,
                    keys: {}, removeKeys: [], remember: remember.visible && remember.checked
                }
                page.collect(options)
                page.controller.apply(options)
            }
        }
    }
}
