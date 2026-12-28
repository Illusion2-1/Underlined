pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property Controller controller
    required property var mobile
    visible: true
    color: "#f3f5f9"
    title: "Underlined"
    font.pixelSize: 15

    readonly property var config: controller.preferences
    readonly property string uiLanguage: config.uiLanguage
    onUiLanguageChanged: Qt.uiLanguage = uiLanguage
    readonly property var service: config.translators.find(item => item.id === config.translationId)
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
    property var answer: null
    readonly property bool showing: processing || answer !== null
    readonly property bool wide: width > 580 && height < 560

    function submit() {
        if (busy || !pending)
            return
        pending = false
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
        source.clear()
        picture.source = ""
        token = 0
        mobile.clearImage()
        if (external) {
            external = false
            mobile.returnToSource()
        }
    }
    function back() {
        InputMethod.hide()
        if (settings)
            settings = false
        else if (showing && (token || !external))
            dismiss()
        else
            clearInput()
    }
    onClosing: event => {
        if (settings || showing || token || external || pending) {
            event.accepted = false
            root.back()
        }
    }
    Connections {
        target: root.mobile
        function onReceived(text, token, url, external) {
            InputMethod.hide()
            root.dismiss()
            root.settings = false
            root.external = external
            root.token = token
            picture.source = url
            source.text = text
            root.pending = token === 0
            root.submit()
        }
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
        }
        function onResult(content, dictionary, error, switchable, entries, retryable, preview) {
            root.answer = { content, dictionary, error, switchable, entries, retryable, preview }
            root.processing = false
            if (!preview) resultScroll.contentY = 0
        }
        function onChatGptWelcome() { welcome.open() }
    }

    component Action: Button {
        id: action
        property bool primary: false
        implicitHeight: 48
        leftPadding: 16
        rightPadding: 16
        opacity: enabled ? 1 : 0.5
        background: Rectangle {
            radius: 13
            color: action.primary ? (action.down ? "#3930af" : "#5149dd") : (action.down ? "#eeedff" : "white")
            border.color: action.primary ? "transparent" : "#dee3f0"
        }
        contentItem: Text {
            text: action.text
            font.pixelSize: 15; font.weight: Font.DemiBold
            color: action.primary ? "white" : "#5149dd"
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }
    }
    component Note: Text {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        lineHeight: 1.23
        color: "#637089"; font.pixelSize: 14
    }

    ColumnLayout {
        anchors { fill: parent; margins: 16; topMargin: 8 }
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            spacing: 11
            Rectangle {
                visible: !backButton.visible
                implicitWidth: 38; implicitHeight: 38; radius: 11; color: "#5149dd"
                Text {
                    anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 2 }
                    text: "U"; color: "white"; font.bold: true; font.pixelSize: 22
                }
                Rectangle {
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 6 }
                    width: 17; height: 3; radius: 1.5; color: "#7df3d1"
                }
            }
            Action {
                id: backButton
                visible: root.settings || root.showing || root.token > 0 || root.external
                text: "←"
                Accessible.name: qsTrId("mobile.back")
                onClicked: root.back()
            }
            Text {
                Layout.fillWidth: true
                text: root.settings ? qsTrId("nav.settings") : "Underlined"
                font.pixelSize: 22; font.bold: true; font.letterSpacing: -0.6; color: "#1a2035"
            }
            Action {
                visible: !root.settings
                text: qsTrId("nav.settings")
                onClicked: {
                    InputMethod.hide()
                    root.dismiss()
                    root.settings = true
                    preferencesScroll.contentY = 0
                }
            }
        }
        Flickable {
            id: preferencesScroll
            visible: root.settings
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: preferences.implicitHeight + 12
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Preferences {
                id: preferences
                width: preferencesScroll.width
                mobile: true
                controller: root.controller
                onSaved: {
                    root.settings = false
                    InputMethod.hide()
                }
            }
        }
        Note {
            visible: !root.settings
            text: (root.service?.label || "") + "   ·   " + root.target
            font.weight: Font.DemiBold
            color: "#5149dd"
        }
        Note {
            visible: !root.settings && !!root.problem
            text: root.problem
            color: "#b25038"
        }
        Flickable {
            id: home
            visible: !root.settings && !root.showing && !root.token
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: input.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ColumnLayout {
                id: input
                width: home.width
                spacing: 16
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: Math.max(220, Math.min(340, home.height * 0.41))
                    radius: 18; color: "white"; border.color: source.activeFocus ? "#8f89e9" : "#dfe4ee"
                    ScrollView {
                        anchors { fill: parent; margins: 14; bottomMargin: 74 }
                        TextArea {
                            id: source
                            placeholderText: qsTrId("mobile.placeholder")
                            font.pixelSize: 19; wrapMode: TextEdit.Wrap
                            textFormat: TextEdit.PlainText
                            color: "#19233f"; placeholderTextColor: "#8994aa"
                            background: Item {}
                        }
                    }
                    RowLayout {
                        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 14 }
                        Action {
                            visible: !!source.text
                            text: qsTrId("mobile.clear")
                            onClicked: source.clear()
                        }
                        Item { Layout.fillWidth: true }
                        Action {
                            text: qsTrId("settings.translation")
                            primary: true
                            enabled: !!source.text.trim() && !root.busy
                            onClicked: {
                                InputMethod.hide()
                                root.problem = ""
                                root.pending = true
                                root.submit()
                            }
                        }
                    }
                }
                RowLayout {
                    spacing: 12
                    Action {
                        Layout.fillWidth: true; Layout.preferredWidth: 1
                        text: qsTrId("mobile.pick")
                        onClicked: { InputMethod.hide(); root.mobile.pick(false) }
                    }
                    Action {
                        Layout.fillWidth: true; Layout.preferredWidth: 1
                        text: qsTrId("mobile.camera")
                        onClicked: { InputMethod.hide(); root.mobile.pick(true) }
                    }
                }
                Note {
                    visible: !root.ready && !root.busy
                    text: root.config.offline ? qsTrId("offline.missing")
                        : root.config.translationChatGpt ? qsTrId("chatgpt.setup") : qsTrId("dashboard.setup")
                    color: "#b25038"
                }
                Note {
                    Layout.topMargin: 8
                    text: qsTrId("capture.text")
                    font.pixelSize: 16; font.bold: true; color: "#202a42"
                }
                Note { text: qsTrId("mobile.selectHint") }
                Note {
                    Layout.topMargin: 8
                    text: qsTrId("capture.ocr")
                    font.pixelSize: 16; font.bold: true; color: "#202a42"
                }
                Note { text: qsTrId("mobile.shareHint") }
            }
        }
        GridLayout {
            visible: !root.settings && !root.showing && root.token > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            columns: root.wide ? 2 : 1
            columnSpacing: 16; rowSpacing: 12
            ImageSelection {
                id: picture
                Layout.column: 0
                Layout.row: root.wide ? 0 : 1
                Layout.rowSpan: root.wide ? 3 : 1
                Layout.fillWidth: true; Layout.fillHeight: true
                Layout.preferredWidth: 1; Layout.preferredHeight: 1
            }
            RowLayout {
                Layout.column: root.wide ? 1 : 0
                Layout.row: 0
                Layout.preferredWidth: root.wide ? 296 : 1
                Layout.fillWidth: !root.wide
                Note { text: qsTrId("mobile.drag") }
                Action {
                    text: qsTrId("mobile.full")
                    enabled: picture.cropped
                    onClicked: picture.reset()
                }
            }
            Note {
                Layout.column: root.wide ? 1 : 0
                Layout.row: root.wide ? 1 : 2
                Layout.preferredWidth: root.wide ? 296 : 1
                Layout.fillWidth: !root.wide
                text: root.service?.imageInput ? qsTrId("mobile.directHint").arg(root.service.label)
                                              : qsTrId("mobile.ocrHint")
            }
            RowLayout {
                Layout.column: root.wide ? 1 : 0
                Layout.row: root.wide ? 2 : 3
                Layout.preferredWidth: root.wide ? 296 : 1
                Layout.fillWidth: !root.wide
                enabled: picture.status === Image.Ready && !root.busy
                Action {
                    Layout.fillWidth: true
                    text: qsTrId("mobile.ocr")
                    primary: !root.service?.imageInput
                    onClicked: root.process(false)
                }
                Action {
                    visible: !!root.service?.imageInput
                    Layout.fillWidth: true
                    text: qsTrId("mobile.direct")
                    primary: true
                    onClicked: root.process(true)
                }
            }
        }
        Rectangle {
            visible: !root.settings && root.showing
            Layout.fillHeight: true; Layout.fillWidth: true
            color: "white"; radius: 18; border.color: "#dfe4ee"
            ColumnLayout {
                anchors { fill: parent; margins: 16 }
                spacing: 14
                RowLayout {
                    Note {
                        text: root.answer?.error ? qsTrId("result.error")
                            : root.answer?.preview ? qsTrId("result.preview")
                            : root.answer?.dictionary ? qsTrId("result.dictionary") : qsTrId("result.translation")
                        color: root.answer?.error ? "#b25038" : "#5149dd"
                        font.weight: Font.DemiBold
                    }
                    Action {
                        visible: !!root.answer?.retryable
                        text: qsTrId("result.retry")
                        onClicked: root.controller.retry()
                    }
                    Action {
                        visible: !!root.answer && !root.answer.error && !root.answer.preview
                                 && root.controller.status === qsTrId("status.done")
                        text: qsTrId("result.copy")
                        onClicked: root.controller.copy(words.visible ? words.plainText() : body.text)
                    }
                }
                Flickable {
                    id: resultScroll
                    Layout.fillWidth: true; Layout.fillHeight: true
                    contentHeight: words.visible ? words.height : body.height
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    Text {
                        id: body
                        visible: !words.visible
                        width: resultScroll.width
                        text: root.answer?.content || root.controller.status
                        textFormat: Text.PlainText; wrapMode: Text.Wrap
                        font.pixelSize: 19; lineHeight: 1.3
                        color: root.answer?.error ? "#b25038" : "#19233f"
                    }
                    DictionaryView {
                        id: words
                        width: resultScroll.width
                        entries: root.answer?.entries || []
                        visible: entries.length > 0
                    }
                }
                GridLayout {
                    columns: root.wide ? 3 : 1
                    Layout.fillWidth: true
                    rowSpacing: 10; columnSpacing: 10
                    Action {
                        Layout.fillWidth: true
                        visible: !!root.answer?.switchable
                        text: root.answer?.dictionary ? qsTrId("result.translation") : qsTrId("result.dictionary")
                        onClicked: root.controller.toggle()
                    }
                    Action {
                        Layout.fillWidth: true
                        visible: root.token > 0
                        text: qsTrId("mobile.reselect")
                        onClicked: root.dismiss()
                    }
                    Action {
                        Layout.fillWidth: true
                        text: root.external ? qsTrId("mobile.return") : qsTrId("mobile.close")
                        primary: true
                        onClicked: root.clearInput()
                    }
                }
            }
        }
    }
    function process(direct: bool) {
        problem = ""
        mobile.crop(token, picture.area, direct)
        processing = !answer
    }
    Popup {
        id: welcome
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: parent.width - 40
        padding: 20
        background: Rectangle { radius: 16; color: "white" }
        contentItem: ColumnLayout {
            spacing: 14
            Note { text: qsTrId("chatgpt.using"); font.bold: true; font.pixelSize: 17 }
            Note { text: qsTrId("chatgpt.welcome") }
            Action { text: qsTrId("chatgpt.gotIt"); primary: true; onClicked: welcome.close() }
        }
    }
}
