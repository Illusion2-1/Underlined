pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property Controller controller
    required property var mobile
    visible: true
    color: setupFlow.visible && !setupFlow.options ? MobileStyle.paper : MobileStyle.ground
    palette.toolTipBase: MobileStyle.ink
    palette.toolTipText: MobileStyle.paper
    title: "Underlined"
    font.pixelSize: MobileStyle.body

    readonly property var config: controller.preferences
    readonly property string uiLanguage: config.uiLanguage
    onUiLanguageChanged: Qt.uiLanguage = uiLanguage
    readonly property var service: config.translators.find(item => item.id === config.translationId)
    readonly property bool supportsImages: !!service?.imageInput
    readonly property string serviceName: MobileStyle.serviceName(service)
    TranslationLanguages { id: languages; config: root.config }
    readonly property bool ready: config.offline ? !!controller.offline.installed?.includes(config.offlineModel)
        : service?.chatgpt ? !!controller.chatgpt.ready : !!service?.ready
    readonly property bool busy: controller.keyringBusy || (config.translationChatGpt && !!controller.chatgpt.busy)
    property alias settings: flow.settingsOpen
    property string tool: ""
    readonly property MobileGlossary glossary: glossaryLoader.item as MobileGlossary
    readonly property MobileHistory history: historyLoader.item as MobileHistory
    readonly property bool showing: flow.showing
    readonly property bool typing: !tool && !settings && !showing && !flow.imageToken && InputMethod.visible
    readonly property bool wide: width > 560 && height < 580
    readonly property bool cramped: typing && contentItem.height < 300
    readonly property bool cropping: !showing && flow.imageToken > 0
    readonly property int gutter: Math.max(MobileStyle.gutter, (width - 760) / 2)
    readonly property Preferences preferences: settingsLoader.item as Preferences

    MobileFlow {
        id: flow
        controller: root.controller
        mobile: root.mobile
        editor: home.editor
        selection: crop.selection
        busy: root.busy
        ready: root.ready
        onReceiving: {
            InputMethod.hide()
            sheet.close()
            if (root.glossary?.editing)
                root.glossary.finish()
            root.tool = ""
        }
    }
    function openTool(name: string) {
        InputMethod.hide()
        flow.pending = false
        tool = name
    }
    function openSettings(serviceId: string, pair: string) {
        InputMethod.hide()
        flow.openSettings()
        preferencesScroll.contentY = 0
        preferences.preselect(serviceId, pair)
    }
    function back() {
        InputMethod.hide()
        if (setupFlow.visible) {
            setupFlow.back()
        } else if (sheet.visible) {
            sheet.close()
        } else if (tool) {
            if (!glossary?.goBack() && !history?.goBack())
                tool = ""
        } else if (settings) {
            if (controller.keyringBusy)
                return
            if (preferences.advanced)
                preferences.advanced = false
            else if (preferences.dirty)
                sheet.askDiscard()
            else if (preferences.preprocessing)
                preferences.closePreprocessing()
            else
                settings = false
        } else {
            flow.back()
        }
    }
    onClosing: event => {
        if (setupFlow.visible || sheet.visible || tool || flow.canGoBack) {
            event.accepted = false
            root.back()
        }
    }
    Connections {
        target: root.controller
        function onChatGptWelcome() {
            sheet.mode = "info"
            sheet.show(qsTrId("chatgpt.using"), [{ label: qsTrId("mobile.welcome") },
                       {id: "ok", label: qsTrId("chatgpt.gotIt"), glyph: "check"}], "")
        }
    }

    Rectangle {
        visible: !root.tool && !root.settings && !root.cropping && !setupFlow.visible
        x: -root.contentItem.x; y: -root.contentItem.y
        width: root.width; height: root.contentItem.y + (header.visible ? header.height : 0)
        color: MobileStyle.paper
    }
    ColumnLayout {
        anchors.fill: parent
        visible: !root.tool
        spacing: 0
        ColumnLayout {
            id: header
            visible: !root.cramped && (root.settings || !root.showing || !!flow.problem)
            Layout.fillWidth: true; Layout.fillHeight: false
            Layout.leftMargin: root.gutter - 12; Layout.rightMargin: root.gutter - 12
            spacing: 0
            RowLayout {
                visible: root.settings || !root.showing
                Layout.fillWidth: true; Layout.preferredHeight: root.wide ? 48 : 56
                spacing: 0
                AbstractButton {
                    id: serviceTitle
                    objectName: "serviceTitle"
                    visible: !root.settings
                    enabled: !root.busy
                    implicitHeight: 48
                    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
                    Layout.maximumWidth: header.width - (root.cropping ? 96 : 192)
                    horizontalPadding: 12
                    text: root.serviceName
                    contentItem: RowLayout {
                        spacing: 4
                        Text {
                            Layout.fillWidth: true
                            text: serviceTitle.text; textFormat: Text.PlainText; elide: Text.ElideRight
                            font.pixelSize: MobileStyle.title; font.weight: Font.DemiBold
                            color: root.busy ? MobileStyle.faint : MobileStyle.ink
                        }
                        MobileIcon { name: "down"; size: 18; color: MobileStyle.soft }
                    }
                    background: Rectangle {
                        radius: 24
                        color: serviceTitle.down || serviceTitle.visualFocus ? MobileStyle.pressed : "transparent"
                    }
                    onClicked: sheet.services()
                }
                Text {
                    visible: root.settings
                    Layout.leftMargin: 12
                    text: root.preferences?.preprocessing ? qsTrId("settings.preprocessing")
                          : root.preferences?.advanced ? qsTrId("mobile.advanced") : qsTrId("nav.settings")
                    font.pixelSize: MobileStyle.title; font.weight: Font.DemiBold; color: MobileStyle.ink
                }
                Item { Layout.fillWidth: true }
                MobileButton {
                    objectName: "openDashboard"
                    visible: !root.settings && !root.cropping
                    glyph: "chart"; text: qsTrId("nav.dashboard")
                    onClicked: root.openTool("dashboard")
                }
                MobileButton {
                    objectName: "openGlossary"
                    visible: !root.settings && !root.cropping
                    glyph: "book"; text: qsTrId("nav.glossary")
                    onClicked: root.openTool("glossary")
                }
                MobileButton {
                    visible: !root.settings && !root.cropping
                    glyph: "help"; text: qsTrId("mobile.help")
                    onClicked: sheet.help()
                }
                MobileButton {
                    visible: !root.settings && root.cropping && crop.selection.cropped
                    glyph: "expand"; text: qsTrId("mobile.full")
                    onClicked: crop.selection.reset()
                }
                MobileButton {
                    visible: !root.settings
                    glyph: "settings"; text: qsTrId("nav.settings")
                    onClicked: root.openSettings("", "")
                }
                MobileButton {
                    objectName: "saveSettings"
                    visible: root.settings
                    enabled: root.preferences?.dirty ? root.preferences.canSave : !root.controller.keyringBusy
                    glyph: ""; labeled: true
                    text: root.preferences?.dirty ? qsTrId("mobile.save") : qsTrId("mobile.close")
                    onClicked: {
                        InputMethod.hide()
                        if (root.preferences.dirty)
                            root.preferences.saveChanges()
                        else
                            root.back()
                    }
                }
            }
            RowLayout {
                visible: !root.settings && !root.showing
                enabled: !root.busy && !(root.config.offline && root.controller.offline.active)
                Layout.fillWidth: true; Layout.maximumWidth: 480; Layout.alignment: Qt.AlignHCenter
                Layout.bottomMargin: root.wide ? 0 : 6
                spacing: 0
                MobileTarget {
                    objectName: "sourceLink"
                    Accessible.name: qsTrId("settings.source") + " " + text
                    text: languages.sourceName
                    onClicked: sheet.sources()
                }
                MobileIcon { name: "forward"; size: 18; color: MobileStyle.soft }
                MobileTarget {
                    objectName: "targetLink"
                    Accessible.name: qsTrId("settings.target") + " " + text
                    text: languages.targetName
                    onClicked: sheet.targets()
                }
            }
            Text {
                visible: !!text
                Layout.fillWidth: true; Layout.leftMargin: 12; Layout.rightMargin: 12; Layout.bottomMargin: 8
                text: root.settings ? root.preferences?.error || "" : flow.problem
                textFormat: Text.PlainText; wrapMode: Text.Wrap
                color: MobileStyle.danger; font.pixelSize: MobileStyle.body
            }
        }
        Flickable {
            id: preferencesScroll
            visible: root.settings
            Layout.fillWidth: true; Layout.fillHeight: true
            Layout.maximumWidth: 800; Layout.alignment: Qt.AlignHCenter
            contentHeight: settingsLoader.height + 12
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}
            // A cancelled edit destroys all drafts, including unsaved keys. Keep the session underneath.
            Loader {
                id: settingsLoader
                width: preferencesScroll.width
                active: root.settings
                sourceComponent: Preferences {
                    mobile: true
                    mobileScroll: preferencesScroll
                    controller: root.controller
                    onSaved: root.settings = false
                    choicePopup: selectOption
                    onImportLink: setupFlow.pasteLink()
                }
            }
        }
        MobileHome {
            id: home
            visible: !root.settings && !root.showing && !root.cropping
            Layout.fillWidth: true; Layout.fillHeight: true
            gutter: root.gutter
            compact: root.wide || root.cramped
            typing: root.typing
            busy: root.busy
            ready: root.ready
            setupText: root.config.offline
                ? (root.controller.offline.active ? qsTrId("mobile.downloading").arg(root.controller.offline.progress)
                                                  : qsTrId("mobile.setupOffline"))
                : root.config.translationChatGpt ? qsTrId("mobile.setupChatGpt") : qsTrId("mobile.setup")
            onConfigure: root.openSettings("", "")
            onHistory: root.openTool("history")
            onPick: camera => { InputMethod.hide(); root.mobile.pick(camera) }
            onTranslate: {
                InputMethod.hide()
                if (root.ready)
                    flow.translate()
                else
                    root.openSettings("", "")
            }
        }
        MobileCrop {
            id: crop
            visible: !root.settings && root.cropping
            Layout.fillWidth: true; Layout.fillHeight: true
            gutter: root.gutter
            wide: root.wide
            ready: root.ready
            busy: root.busy
            supportsImages: root.supportsImages
            onConfigure: root.openSettings("", "")
            onProcess: direct => flow.process(direct)
        }
        MobileResult {
            visible: !root.settings && root.showing
            Layout.fillHeight: true; Layout.fillWidth: true
            gutter: root.gutter
            compact: root.wide || root.cramped
            image: !!flow.imageToken
            controller: root.controller
            answer: root.controller.result
            original: flow.imageToken ? flow.recognized : home.editor.text
            processingLabel: !flow.processing ? "" : flow.direct ? qsTrId("mobile.preparing") : qsTrId("mobile.recognizing")
            // Shared text returns to the source app on system Back.
            onAdjust: flow.dismiss()
            onCollect: (source, translation) => {
                root.openTool("glossary")
                root.glossary.collect(source, translation)
            }
        }
    }

    Loader {
        anchors.centerIn: parent
        width: Math.min(parent.width, 800); height: parent.height
        active: root.tool === "dashboard"
        sourceComponent: MobileDashboard {
            controller: root.controller
            service: root.serviceName
            pair: languages.sourceName + "  →  " + languages.targetName
            onBack: root.back()
        }
    }
    Loader {
        id: historyLoader
        anchors.centerIn: parent
        width: Math.min(parent.width, 800); height: parent.height
        active: root.tool === "history"
        sourceComponent: MobileHistory {
            controller: root.controller
            onBack: root.back()
        }
    }
    Loader {
        id: glossaryLoader
        anchors.centerIn: parent
        width: Math.min(parent.width, 800); height: parent.height
        active: root.tool === "glossary"
        sourceComponent: MobileGlossary {
            controller: root.controller
            mobile: root.mobile
            onBack: root.back()
        }
    }

    Setup {
        id: setupFlow
        parent: root.contentItem
        onHideKeyboard: InputMethod.hide()
        controller: root.controller
        mobile: true
        choicePopup: selectOption
        unsaved: !!root.preferences?.dirty || !!root.glossary?.editing || !!root.history?.dirty
        onSaved: root.settings = false
    }
    Component {
        id: selectOption
        MobileSheet {
            required property var field
            title: field.heading
            options: field.model
            searchable: field.searchable
            modelSearch: !!field.modelSearch
            current: field.currentValue || ""
            onAboutToShow: InputMethod.hide()
            onChosen: id => {
                if (id !== current || field.reselect) {
                    const index = field.indexOfValue(id)
                    if (!field.searchable)
                        field.currentIndex = index
                    field.activated(index)
                }
            }
        }
    }

    MobileSheet {
        id: sheet
        objectName: "quickChoices"
        property string mode: ""
        searchable: mode === "source" || mode === "language"
        function services() {
            InputMethod.hide()
            mode = "service"
            root.controller.prepareOnline()
            show(qsTrId("settings.translator"), root.config.translators.map(item =>
                 ({id: item.id, label: MobileStyle.serviceName(item)})), root.config.translationId)
        }
        function sources() {
            InputMethod.hide()
            mode = "source"
            show(qsTrId("settings.source"), languages.sources, languages.source)
        }
        function targets() {
            InputMethod.hide()
            mode = "language"
            show(qsTrId("settings.target"), languages.targets, languages.target)
        }
        function help() {
            InputMethod.hide()
            mode = "info"
            show(qsTrId("mobile.help"), [
                { label: qsTrId("mobile.selectHint"), glyph: "translate" },
                { label: qsTrId("mobile.shareHint"), glyph: "scan" }
            ], "")
        }
        function askDiscard() {
            mode = "discard"
            show(qsTrId("mobile.unsaved"), [
                { id: "keep", label: qsTrId("mobile.keep"), glyph: "edit" },
                { id: "discard", label: qsTrId("mobile.discard"), danger: true, glyph: "close" }
            ], "")
        }
        onChosen: id => {
            if (id === current || mode === "info")
                return
            if (mode === "discard") {
                if (id === "discard") {
                    if (root.preferences.preprocessing)
                        root.preferences.closePreprocessing()
                    else
                        root.settings = false
                }
                return
            }
            if (searchable) {
                if (!root.config.offline) {
                    root.controller.apply(mode === "source" ? {sourceLanguage: id} : {language: id})
                    return
                }
                const model = languages.modelFor(mode === "source", id)
                if (root.controller.offline.installed.includes(model))
                    root.controller.apply({offlineModel: model})
                else
                    root.openSettings("", model)
            } else {
                const next = root.config.translators.find(item => item.id === id)
                if (next.offline ? root.controller.offline.installed.includes(root.config.offlineModel)
                                 : next.chatgpt ? root.controller.chatgpt.ready : next.ready)
                    root.controller.apply({translationId: id})
                else
                    root.openSettings(id, "")
            }
        }
    }
}
