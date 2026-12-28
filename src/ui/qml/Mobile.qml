pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property Controller controller
    required property var mobile
    visible: true
    color: "#f4f6fb"
    title: "Underlined"
    font.pixelSize: 15

    readonly property var config: controller.preferences
    readonly property string uiLanguage: config.uiLanguage
    onUiLanguageChanged: Qt.uiLanguage = uiLanguage
    readonly property var service: config.translators.find(item => item.id === config.translationId)
    readonly property string serviceName: config.offline ? qsTrId("mobile.offline") : service?.label || ""
    readonly property string target: config.offline
        ? config.offlineModels.find(item => item.id === config.offlineModel)?.label || ""
        : config.targets.find(item => item.id === config.language)?.label || ""
    readonly property bool ready: config.offline ? !!controller.offline.installed?.includes(config.offlineModel)
        : service?.chatgpt ? !!controller.chatgpt.ready : !!service?.ready
    readonly property bool busy: controller.keyringBusy || (config.translationChatGpt && !!controller.chatgpt.busy)
    property bool settings: false
    property bool external: false
    property bool pending: false
    property bool processing: false
    property int token: 0
    property string problem: ""
    property string recognized: ""
    property var answer: null
    readonly property bool showing: processing || answer !== null
    readonly property bool typing: !settings && !showing && !token && InputMethod.visible
    readonly property bool wide: width > 560 && height < 580
    readonly property Preferences preferences: settingsLoader.item as Preferences

    function submit() {
        if (busy || !pending || settings)
            return
        pending = false
        if (ready)
            mobile.translate(source.text)
    }
    onBusyChanged: if (!busy) Qt.callLater(submit)
    function dismiss() {
        pending = false
        controller.dismiss()
        problem = ""
    }
    function clearInput() {
        dismiss()
        if (!token || external)
            source.clear()
        picture.source = ""
        token = 0
        mobile.clearImage()
        if (external) {
            external = false
            mobile.returnToSource()
        }
    }
    function openSettings(serviceId: string, pair: string) {
        InputMethod.hide()
        pending = false
        settings = true
        preferencesScroll.contentY = 0
        preferences.preselect(serviceId, pair)
    }
    function back() {
        InputMethod.hide()
        if (sheet.visible) {
            sheet.close()
        } else if (settings) {
            if (controller.keyringBusy)
                return
            if (preferences.dirty)
                sheet.askDiscard()
            else
                settings = false
        } else if (showing && (token || !external)) {
            dismiss()
        } else {
            clearInput()
        }
    }
    onClosing: event => {
        if (sheet.visible || settings || showing || token || external || pending) {
            event.accepted = false
            root.back()
        }
    }
    function process(direct: bool) {
        problem = ""
        mobile.crop(token, picture.area, direct)
        processing = !answer
    }
    Connections {
        target: root.mobile
        function onReceived(text, token, url, external) {
            InputMethod.hide()
            sheet.close()
            root.dismiss()
            root.settings = false
            root.external = external
            root.token = token
            picture.reset()
            picture.source = url
            if (!token || external)
                source.text = text
            root.pending = token === 0
            root.submit()
        }
        function onRecognized(text) { root.recognized = text }
        function onProblem(message) {
            root.dismiss()
            root.token = 0
            picture.source = ""
            root.problem = message
        }
    }
    Connections {
        target: root.controller
        function onHidden() {
            root.answer = null
            root.processing = false
            root.recognized = ""
        }
        function onResult(content, dictionary, error, switchable, entries, retryable, preview, progress, streamed) {
            root.answer = { content, dictionary, error, switchable, entries, retryable, preview, progress, streamed }
            root.processing = false
        }
        function onSaveFinished(message) {
            if (!root.settings)
                root.problem = message
        }
        function onChatGptWelcome() {
            sheet.mode = "info"
            sheet.show(qsTrId("chatgpt.using"), [{ label: qsTrId("chatgpt.welcome") },
                       {id: "ok", label: qsTrId("chatgpt.gotIt"), glyph: "check"}], "")
        }
    }

    component Note: Text {
        Layout.fillWidth: true
        textFormat: Text.PlainText; wrapMode: Text.Wrap
        lineHeight: 1.18; color: "#566583"; font.pixelSize: 14
    }
    component Panel: Rectangle {
        Layout.fillWidth: true
        radius: 20; color: "white"; border.color: "#e0e5f0"
    }

    ColumnLayout {
        id: page
        anchors { top: parent.top; bottom: parent.bottom; horizontalCenter: parent.horizontalCenter
                  topMargin: 4; bottomMargin: 12 }
        width: Math.min(root.wide ? 880 : 620, parent.width - (parent.width < 360 ? 24 : 32))
        spacing: root.wide ? 6 : 12
        RowLayout {
            spacing: 6
            Rectangle {
                visible: !backButton.visible
                implicitWidth: 34; implicitHeight: 34; radius: 10; color: "#5149dd"
                Layout.rightMargin: 4
                Text {
                    anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 1 }
                    text: "U"; color: "white"; font.bold: true; font.pixelSize: 21
                }
                Rectangle {
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 5 }
                    width: 16; height: 3; radius: 1.5; color: "#7df3d1"
                }
            }
            MobileButton {
                id: backButton
                Layout.leftMargin: -10
                visible: root.settings || root.showing || root.token > 0 || root.external
                glyph: "back"; text: qsTrId("mobile.back")
                onClicked: root.back()
            }
            ColumnLayout {
                Layout.fillWidth: true
                visible: !root.wide || root.settings || root.showing || page.width > 710
                spacing: 0
                Text {
                    Layout.fillWidth: true
                    text: root.settings ? qsTrId("nav.settings") : root.showing ? qsTrId("mobile.result")
                        : root.token ? qsTrId("mobile.image") : "Underlined"
                    font.pixelSize: backButton.visible ? 20 : 22; font.bold: true
                    font.letterSpacing: -0.5; color: "#1a2035"; elide: Text.ElideRight
                }
                Text {
                    visible: !root.settings && root.showing
                    Layout.fillWidth: true
                    text: root.serviceName + "  ·  " + root.target
                    textFormat: Text.PlainText; elide: Text.ElideRight
                    font.pixelSize: 13; color: "#65738e"
                }
            }
            Switcher {
                visible: root.wide && !root.settings && !root.showing
                Layout.preferredWidth: 400; Layout.maximumWidth: 470
            }
            MobileButton {
                visible: !root.settings && !root.showing && !root.token
                glyph: "help"; text: qsTrId("mobile.help")
                onClicked: sheet.help()
            }
            MobileButton {
                visible: !root.settings && root.token > 0 && !root.showing
                enabled: picture.cropped
                glyph: "retry"; text: qsTrId("mobile.full")
                onClicked: picture.reset()
            }
            MobileButton {
                visible: !root.settings
                Layout.rightMargin: -8
                glyph: "settings"; text: qsTrId("nav.settings")
                onClicked: root.openSettings("", "")
            }
            MobileButton {
                visible: root.settings
                enabled: !!root.preferences?.canSave
                glyph: "check"; primary: true; text: qsTrId("settings.save")
                onClicked: {
                    InputMethod.hide()
                    if (root.preferences.dirty)
                        root.preferences.saveChanges()
                    else
                        root.settings = false
                }
            }
        }
        Note {
            visible: !!text
            text: root.settings ? root.preferences?.error || "" : root.problem
            color: "#a13d28"
        }
        Flickable {
            id: preferencesScroll
            visible: root.settings
            Layout.fillWidth: true; Layout.fillHeight: true
            contentHeight: settingsLoader.height + 12
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            function revealField() {
                const field = root.activeFocusItem
                if (!visible || !field || !field.activeFocus || !field.hasOwnProperty("cursorPosition"))
                    return
                const y = field.mapToItem(contentItem, 0, 0).y
                if (y < contentY + 8)
                    contentY = Math.max(0, y - 8)
                else if (y + field.height + 8 > contentY + height)
                    contentY = Math.min(contentHeight - height, y + field.height + 8 - height)
            }
            onHeightChanged: Qt.callLater(revealField)
            Connections {
                target: root
                function onActiveFocusItemChanged() { Qt.callLater(preferencesScroll.revealField) }
            }
            // A cancelled edit destroys all drafts, including unsaved keys. Keep the session underneath.
            Loader {
                id: settingsLoader
                width: preferencesScroll.width
                active: root.settings
                sourceComponent: Preferences {
                    mobile: true
                    controller: root.controller
                    onSaved: root.settings = false
                    choicePopup: MobileSheet {
                        required property var field
                        parent: root.contentItem
                        title: field.heading
                        options: field.model
                        current: field.currentValue || ""
                        onAboutToShow: InputMethod.hide()
                        onChosen: id => {
                            if (id !== current) {
                                field.currentIndex = field.indexOfValue(id)
                                field.activated(field.currentIndex)
                            }
                        }
                    }
                }
            }
        }
        component Switcher: Panel {
            id: chooser
            readonly property bool compact: width < 350
            implicitHeight: 52; radius: 16
            RowLayout {
                anchors { fill: parent; margins: 2 }
                spacing: 0
                MobileButton {
                    Layout.fillWidth: true; Layout.preferredWidth: root.config.offline ? 140 : 200
                    glyph: chooser.compact ? "" : "service"; iconSize: 19; labeled: true; trailing: "down"
                    leftPadding: chooser.compact ? 8 : 10; text: root.serviceName
                    enabled: !root.busy
                    onClicked: sheet.services()
                }
                Rectangle { implicitWidth: 1; implicitHeight: 22; color: "#dee2ed" }
                MobileButton {
                    Layout.fillWidth: true; Layout.preferredWidth: root.config.offline ? 200 : 140
                    glyph: chooser.compact ? "" : "translate"; iconSize: 19; labeled: true; trailing: "down"
                    leftPadding: chooser.compact ? 8 : 10; text: root.target; ink: "#5149dd"
                    enabled: !root.busy && !(root.config.offline && root.controller.offline.active)
                    onClicked: sheet.targets()
                }
            }
        }
        Switcher { visible: !root.settings && !root.showing && !root.wide && !(root.typing && page.height < 420) }
        Flickable {
            id: home
            visible: !root.settings && !root.showing && !root.token
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            contentHeight: input.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            GridLayout {
                id: input
                width: home.width
                columns: root.wide ? 2 : 1
                rowSpacing: 12; columnSpacing: 12
                Panel {
                    Layout.preferredWidth: 380
                    implicitHeight: root.typing && home.height < 215 ? Math.max(132, home.height - 4)
                                      : root.wide ? Math.max(162, home.height - 6)
                                      : Math.max(190, Math.min(360, home.height * 0.44))
                    border.color: source.activeFocus ? "#8f89e9" : "#dfe4ee"
                    ScrollView {
                        anchors { fill: parent; margins: 14; bottomMargin: 66 }
                        TextArea {
                            id: source
                            objectName: "mobileSource"
                            placeholderText: qsTrId("mobile.placeholder")
                            font.pixelSize: 20; wrapMode: TextEdit.Wrap
                            textFormat: TextEdit.PlainText
                            color: "#19233f"; placeholderTextColor: "#7c879e"
                            background: Item {}
                        }
                    }
                    RowLayout {
                        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 12 }
                        spacing: 4
                        MobileButton {
                            visible: !source.length
                            glyph: "paste"; text: qsTrId("mobile.paste")
                            labeled: true; ink: "#5149dd"; fill: "#efefff"
                            onClicked: {
                                source.paste()
                                if (!source.length)
                                    ToolTip.show(qsTrId("mobile.emptyClipboard"), 1600)
                            }
                        }
                        MobileButton {
                            visible: source.length > 0
                            glyph: "close"; text: qsTrId("mobile.clear")
                            onClicked: source.clear()
                        }
                        Text {
                            visible: source.length > 0
                            Layout.fillWidth: true
                            text: source.length + " / 8000"; elide: Text.ElideRight
                            color: source.length > 8000 ? "#b25038" : "#68758f"; font.pixelSize: 13
                        }
                        Item { Layout.fillWidth: true; visible: !source.length }
                        MobileButton {
                            glyph: "forward"; text: qsTrId("mobile.translate")
                            primary: true; labeled: true
                            enabled: !!source.text.trim() && source.length <= 8000 && !root.busy
                            onClicked: {
                                InputMethod.hide()
                                if (!root.ready)
                                    return root.openSettings("", "")
                                root.problem = ""
                                root.pending = true
                                root.submit()
                            }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: !root.wide
                    Layout.preferredWidth: root.wide ? Math.min(308, input.width * 0.45) : 360
                    Layout.alignment: Qt.AlignTop
                    spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        MobileButton {
                            Layout.fillWidth: true; Layout.preferredWidth: 1
                            implicitHeight: 62
                            labeled: true; raised: true; glyph: "photo"; text: qsTrId("mobile.pick")
                            onClicked: { InputMethod.hide(); root.mobile.pick(false) }
                        }
                        MobileButton {
                            Layout.fillWidth: true; Layout.preferredWidth: 1
                            implicitHeight: 62
                            labeled: true; raised: true; glyph: "camera"; text: qsTrId("mobile.camera")
                            ink: "#117665"
                            onClicked: { InputMethod.hide(); root.mobile.pick(true) }
                        }
                    }
                    AbstractButton {
                        id: setup
                        visible: !root.ready && !root.busy
                        Layout.fillWidth: true
                        implicitHeight: contentItem.implicitHeight + 28
                        padding: 14
                        text: root.config.offline
                            ? (root.controller.offline.active ? qsTrId("mobile.downloading").arg(root.controller.offline.progress)
                                                              : qsTrId("offline.missing"))
                            : root.config.translationChatGpt ? qsTrId("chatgpt.setup") : qsTrId("mobile.setup")
                        background: Rectangle { radius: 16; color: setup.down ? "#dcdafa" : "#eaeafd" }
                        contentItem: RowLayout {
                            spacing: 12
                            MobileIcon { name: root.config.offline ? "service" : "key"; color: "#5149dd"; size: 20 }
                            Note { text: setup.text; color: "#464293" }
                            MobileIcon { name: "next"; size: 18; color: "#5149dd" }
                        }
                        onClicked: root.openSettings("", "")
                    }
                }
            }
        }
        GridLayout {
            visible: !root.settings && !root.showing && root.token > 0
            Layout.fillWidth: true; Layout.fillHeight: true
            columns: root.wide ? 2 : 1
            columnSpacing: 16; rowSpacing: 12
            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: true
                Layout.preferredWidth: 1; Layout.preferredHeight: 1
                color: "#1e263a"; radius: 16
                ImageSelection { id: picture; anchors { fill: parent; margins: 8 } }
            }
            ColumnLayout {
                Layout.preferredWidth: root.wide ? 290 : 360
                Layout.fillWidth: !root.wide
                spacing: 12
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    RowLayout {
                        MobileIcon { name: "crop"; size: 18; color: "#5149dd" }
                        Note {
                            text: picture.cropped ? qsTrId("mobile.adjust") : qsTrId("mobile.drag")
                            color: "#242d47"; font.weight: Font.Medium
                        }
                    }
                    Note {
                        text: root.service?.imageInput
                            ? (picture.cropped ? qsTrId("mobile.directHint") : qsTrId("mobile.fullHint")).arg(root.serviceName)
                            : qsTrId("mobile.ocrHint")
                        font.pixelSize: 13
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    enabled: picture.status === Image.Ready && !root.busy
                    MobileButton {
                        visible: !root.ready
                        Layout.fillWidth: true
                        glyph: "settings"; labeled: true; primary: true
                        text: qsTrId("mobile.configure")
                        onClicked: root.openSettings("", "")
                    }
                    MobileButton {
                        visible: root.ready
                        Layout.fillWidth: true; Layout.preferredWidth: 1
                        glyph: "scan"; labeled: true; text: qsTrId("mobile.ocr")
                        primary: !root.service?.imageInput; raised: !primary
                        onClicked: root.process(false)
                    }
                    MobileButton {
                        visible: root.ready && !!root.service?.imageInput
                        Layout.fillWidth: true; Layout.preferredWidth: 1
                        glyph: "photo"; labeled: true; text: qsTrId("mobile.direct")
                        primary: true
                        onClicked: root.process(true)
                    }
                }
            }
        }
        MobileResult {
            visible: !root.settings && root.showing
            Layout.fillHeight: true; Layout.fillWidth: true
            controller: root.controller
            answer: root.answer
            original: root.token ? root.recognized : source.text
            imageInput: root.token > 0
            external: root.external
            onEdit: root.dismiss()
            onDone: root.clearInput()
        }
    }

    MobileSheet {
        id: sheet
        property string mode: ""
        function services() {
            InputMethod.hide()
            mode = "service"
            root.controller.prepareOnline()
            show(qsTrId("settings.translator"), root.config.translators, root.config.translationId)
        }
        function targets() {
            InputMethod.hide()
            mode = root.config.offline ? "pair" : "language"
            if (root.config.offline)
                show(qsTrId("offline.pair"), root.config.offlineModels, root.config.offlineModel)
            else
                show(qsTrId("settings.target"), root.config.targets, root.config.language)
        }
        function help() {
            InputMethod.hide()
            mode = "info"
            show(qsTrId("mobile.help"), [
                { label: qsTrId("capture.text"), detail: qsTrId("mobile.selectHint"), glyph: "translate" },
                { label: qsTrId("capture.ocr"), detail: qsTrId("mobile.shareHint"), glyph: "scan" },
                { label: qsTrId("mobile.camera"), detail: qsTrId("mobile.cameraHint"), glyph: "camera" }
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
                if (id === "discard")
                    root.settings = false
                return
            }
            if (mode === "language") {
                root.controller.apply({language: id})
            } else if (mode === "pair") {
                if (root.controller.offline.installed.includes(id))
                    root.controller.apply({offlineModel: id})
                else
                    root.openSettings("", id)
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
