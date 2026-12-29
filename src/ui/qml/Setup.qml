pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: wizard
    required property Controller controller
    property bool mobile: false
    property Component choicePopup
    signal hideKeyboard()
    signal saved()
    property bool unsaved: false
    property var modes: []
    property var options: null
    property string modeName: ""
    property string problem: ""
    property bool importing: false
    readonly property bool choosing: !options && !importing
    readonly property Preferences form: editor.item as Preferences
    readonly property var host: parent.Window.window
    readonly property color surface: options ? MobileStyle.ground : MobileStyle.paper
    readonly property real inset: mobile ? Math.max(0, (width - 800) / 2) : 0
    objectName: "setup"
    parent: Overlay.overlay
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    anchors.centerIn: parent
    padding: mobile ? 0 : 24
    leftPadding: mobile ? inset : padding
    rightPadding: leftPadding
    width: mobile || options ? parent.width : Math.min(520, parent.width - 48)
    height: mobile || options ? parent.height : Math.min(parent.height - 48, body.implicitHeight + padding * 2)
    background: Rectangle { radius: wizard.mobile || wizard.options ? 0 : 20; color: wizard.mobile ? wizard.surface : "#f3f5f9" }
    Overlay.modal: Rectangle { color: wizard.mobile ? wizard.surface : "#8019233f" }
    onOptionsChanged: scroll.contentY = 0

    function pasteLink() {
        importing = true
        problem = ""
        open()
        link.forceActiveFocus()
    }
    function back() {
        if (controller.keyringBusy)
            return
        wizard.hideKeyboard()
        if (mobile && form?.advanced) {
            form.advanced = false
            return
        }
        if (choosing) {
            if (!controller.skipSetup()) {
                problem = qsTrId("settings.writeError")
                return
            }
            modes = []
        }
        options = null
        importing = false
        problem = ""
        link.clear()
        if (!modes.length)
            close()
    }
    function titleFor(mode: var): string {
        const service = controller.preferences.translators.find(item => item.id === mode.options.translationId)
        return mode.name || (mobile ? MobileStyle.serviceName(service) : service?.label) || mode.options.translationId
    }
    Connections {
        target: wizard.controller
        function onSetupRequested(modes) {
            wizard.modes = modes
            wizard.open()
        }
        function onImportRequested(options) {
            if (wizard.options || wizard.unsaved) {
                wizard.problem = qsTrId("setup.unsaved")
                if (!wizard.visible) {
                    wizard.importing = true
                    wizard.open()
                }
                return
            }
            wizard.hideKeyboard()
            wizard.importing = true
            link.clear()
            const valid = !!options.translationId
            wizard.problem = valid ? "" : qsTrId("setup.invalid")
            wizard.options = valid ? options : null
            wizard.open()
            wizard.host.requestActivate()
        }
    }

    component Action: Button {
        id: button
        property bool primary: false
        implicitHeight: wizard.mobile ? 48 : 38
        implicitWidth: contentItem.implicitWidth + (wizard.mobile ? (primary ? 40 : 24) : 26)
        background: Rectangle {
            radius: wizard.mobile ? 24 : 10
            color: wizard.mobile ? (button.primary
                    ? (!button.enabled ? MobileStyle.disabled : button.down ? MobileStyle.accentDown : MobileStyle.accent)
                    : button.down || button.visualFocus ? MobileStyle.pressed : "transparent")
                 : button.primary ? (button.enabled ? "#5149dd" : "#979aae")
                 : button.down || button.hovered ? "#e7e7fb" : "transparent"
            border.color: !wizard.mobile && button.visualFocus ? "#8f89e9" : "transparent"
        }
        contentItem: Text {
            text: button.text
            color: wizard.mobile ? (!button.enabled ? MobileStyle.faint : button.primary ? MobileStyle.paper : MobileStyle.accent)
                 : button.primary ? "white" : "#5149dd"
            font.pixelSize: wizard.mobile ? MobileStyle.body : 14; font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
    }

    contentItem: ColumnLayout {
        id: body
        spacing: wizard.mobile ? 0 : 14
        focus: true
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape) {
                event.accepted = true
                wizard.back()
            }
        }
        RowLayout {
            visible: !wizard.mobile
            spacing: 4
            Text {
                id: title
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: wizard.importing ? qsTrId("setup.import")
                    : wizard.choosing ? qsTrId("setup.choose") : wizard.modeName
                font.pixelSize: 22; font.bold: true
                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                color: "#19233f"; elide: Text.ElideRight
            }
            Action {
                id: back
                objectName: wizard.mobile ? "" : "setupBack"
                text: wizard.importing ? qsTrId("glossary.cancel")
                      : wizard.choosing ? qsTrId("setup.skip") : qsTrId("mobile.back")
                enabled: !wizard.controller.keyringBusy
                onClicked: wizard.back()
            }
        }
        Item {
            visible: wizard.mobile
            Layout.fillWidth: true; implicitHeight: 56
            Action {
                id: navigation
                objectName: wizard.mobile ? "setupBack" : ""
                x: wizard.choosing ? parent.width - width - 8 : 8
                anchors.verticalCenter: parent.verticalCenter
                text: wizard.form?.advanced ? qsTrId("mobile.back") : back.text
                enabled: !wizard.controller.keyringBusy
                onClicked: wizard.back()
            }
            Text {
                visible: !wizard.choosing
                anchors.centerIn: parent
                width: Math.max(0, parent.width - 2 * (Math.max(navigation.width, save.width) + 8))
                text: wizard.form?.advanced ? qsTrId("mobile.advanced") : title.text
                textFormat: Text.PlainText; elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: MobileStyle.title; font.weight: Font.DemiBold; color: MobileStyle.ink
            }
            Action {
                id: save
                visible: !!wizard.options
                anchors { verticalCenter: parent.verticalCenter; right: parent.right; rightMargin: 8 }
                objectName: "setupSave"
                text: qsTrId("mobile.save")
                enabled: !!wizard.form?.canSave
                onClicked: {
                    wizard.hideKeyboard()
                    wizard.form.saveChanges()
                }
            }
        }
        Text {
            visible: !wizard.mobile
            Layout.fillWidth: true
            wrapMode: Text.Wrap; font.pixelSize: 14; color: "#586681"
            text: wizard.choosing ? qsTrId("setup.intro")
                : !wizard.options ? qsTrId("setup.paste")
                : wizard.importing ? qsTrId("setup.review") : qsTrId("setup.details")
        }
        Text {
            visible: !!text
            Layout.fillWidth: true
            leftPadding: wizard.mobile ? MobileStyle.gutter : 0; rightPadding: leftPadding
            bottomPadding: wizard.mobile ? 8 : 0
            wrapMode: Text.Wrap; color: wizard.mobile ? MobileStyle.danger : "#a13d28"
            font.pixelSize: wizard.mobile ? MobileStyle.body : 14
            text: wizard.problem || (wizard.mobile ? wizard.form?.error || "" : "")
        }
        GridLayout {
            visible: wizard.importing && !wizard.options
            columns: wizard.mobile ? 1 : 2
            Layout.margins: wizard.mobile ? MobileStyle.gutter : 0
            rowSpacing: 16
            TextField {
                id: link
                objectName: "importLink"
                Layout.fillWidth: true; Layout.preferredWidth: 1
                implicitHeight: wizard.mobile ? 48 : 40
                Component.onCompleted: {
                    if (wizard.mobile) {
                        padding = 0
                        font.pixelSize = MobileStyle.body
                        color = MobileStyle.ink
                        placeholderTextColor = MobileStyle.hint
                        background = rule.createObject(link)
                    }
                }
                Component {
                    id: rule
                    Item {
                        Rectangle {
                            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                            height: 2; color: link.activeFocus ? MobileStyle.accent : MobileStyle.line
                        }
                    }
                }
                placeholderText: "underlined://import?…"
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                selectByMouse: true
                onAccepted: wizard.controller.importLink(text.trim())
            }
            Action {
                Layout.alignment: Qt.AlignRight
                primary: true
                text: qsTrId("setup.preview")
                enabled: link.text.trim().length > 0
                onClicked: wizard.controller.importLink(link.text.trim())
            }
        }
        Item { visible: wizard.mobile && wizard.importing && !wizard.options; Layout.fillHeight: true }
        Flickable {
            id: scroll
            visible: wizard.choosing || !!wizard.options
            Layout.fillHeight: true; Layout.fillWidth: true
            implicitHeight: wizard.choosing ? choices.implicitHeight : 0
            clip: true
            interactive: wizard.choosing || wizard.mobile
            contentHeight: wizard.choosing ? choices.implicitHeight : editor.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            ColumnLayout {
                id: choices
                visible: wizard.choosing
                width: scroll.width
                spacing: wizard.mobile ? 0 : 9
                Image {
                    visible: wizard.mobile
                    Layout.leftMargin: MobileStyle.gutter; Layout.bottomMargin: 16
                    source: Qt.platform.os === "android" ? "underlined.png" : "underlined.svg"
                    sourceSize: Qt.size(56, 56)
                }
                Text {
                    visible: wizard.mobile
                    Layout.fillWidth: true; Layout.leftMargin: MobileStyle.gutter; Layout.rightMargin: MobileStyle.gutter
                    text: qsTrId("mobile.choose"); wrapMode: Text.Wrap
                    font.pixelSize: MobileStyle.reading; font.bold: true; color: MobileStyle.ink
                    bottomPadding: 16
                }
                Repeater {
                    model: wizard.modes
                    delegate: AbstractButton {
                        id: mode
                        required property var modelData
                        required property int index
                        objectName: "setupMode-" + index
                        text: wizard.titleFor(modelData)
                        Accessible.description: hint.text
                        Layout.fillWidth: true
                        padding: wizard.mobile ? 16 : 15
                        horizontalPadding: wizard.mobile ? MobileStyle.gutter : padding
                        implicitHeight: contentItem.implicitHeight + padding * 2
                        background: Rectangle {
                            radius: wizard.mobile ? 0 : 14
                            color: mode.down ? "#eeedff" : "white"
                            visible: !wizard.mobile
                            border.color: mode.hovered || mode.visualFocus ? "#7569e9" : "#dfe4ee"
                        }
                        SettingsControls.Surface {
                            anchors.fill: parent; z: -1
                            visible: wizard.mobile; pressed: mode.down || mode.visualFocus
                        }
                        contentItem: RowLayout {
                            spacing: 12
                            ColumnLayout {
                                spacing: 4
                                Text {
                                    Layout.fillWidth: true
                                    text: mode.text; textFormat: Text.PlainText
                                    wrapMode: Text.Wrap; font.pixelSize: wizard.mobile ? MobileStyle.title : 16
                                    font.weight: wizard.mobile ? Font.DemiBold : Font.Bold
                                    color: wizard.mobile ? MobileStyle.ink : "#202a42"
                                }
                                Text {
                                    id: hint
                                    Layout.fillWidth: true
                                    visible: !!text
                                    text: mode.modelData.description || (wizard.mobile ? "" : qsTrId("setup." + mode.modelData.options.translationId))
                                    textFormat: Text.PlainText
                                    wrapMode: Text.Wrap; font.pixelSize: wizard.mobile ? MobileStyle.body : 13
                                    color: wizard.mobile ? MobileStyle.soft : "#586681"
                                }
                            }
                            Text {
                                visible: wizard.mobile
                                text: mode.modelData.options.translationId === "chatgpt" ? qsTrId("mobile.signIn")
                                    : mode.modelData.options.translationId === "bergamot" ? qsTrId("mobile.download")
                                    : qsTrId("mobile.key")
                                font.pixelSize: MobileStyle.body; color: MobileStyle.soft
                            }
                            Text {
                                text: wizard.mobile ? "›" : "→"; font.pixelSize: wizard.mobile ? MobileStyle.reading : 20
                                color: wizard.mobile ? MobileStyle.faint : "#5149dd"
                            }
                        }
                        onClicked: {
                            wizard.modeName = text
                            wizard.problem = ""
                            wizard.options = modelData.options
                        }
                    }
                }
            }
            Loader {
                id: editor
                objectName: "setupEditor"
                width: scroll.width
                height: wizard.mobile ? implicitHeight : scroll.height
                active: !!wizard.options
                sourceComponent: Preferences {
                    controller: wizard.controller
                    preset: wizard.options
                    mobile: wizard.mobile
                    mobileScroll: wizard.mobile ? scroll : null
                    choicePopup: wizard.choicePopup
                    onSaved: {
                        wizard.modes = []
                        wizard.options = null
                        wizard.importing = false
                        wizard.problem = ""
                        wizard.close()
                        wizard.saved()
                    }
                }
            }
        }
    }
}
