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
    objectName: "setup"
    parent: Overlay.overlay
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    anchors.centerIn: parent
    padding: mobile ? 14 : 24
    width: mobile || options ? parent.width : Math.min(520, parent.width - 48)
    height: mobile || options ? parent.height : Math.min(parent.height - 48, body.implicitHeight + padding * 2)
    background: Rectangle { radius: wizard.mobile || wizard.options ? 0 : 20; color: "#f3f5f9" }
    Overlay.modal: Rectangle { color: wizard.mobile ? "#f3f5f9" : "#8019233f" }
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
        return mode.name || service?.label || mode.options.translationId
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
        implicitHeight: wizard.mobile ? 46 : 38
        implicitWidth: contentItem.implicitWidth + 26
        background: Rectangle {
            radius: 10
            color: button.primary ? (button.enabled ? "#5149dd" : "#979aae")
                 : button.down || button.hovered ? "#e7e7fb" : "transparent"
            border.color: button.visualFocus ? "#8f89e9" : "transparent"
        }
        contentItem: Text {
            text: button.text; color: button.primary ? "white" : "#5149dd"
            font.pixelSize: 14; font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
    }

    contentItem: ColumnLayout {
        id: body
        spacing: wizard.mobile ? 8 : 14
        focus: true
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape) {
                event.accepted = true
                wizard.back()
            }
        }
        RowLayout {
            spacing: 4
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: wizard.importing ? qsTrId("setup.import")
                    : wizard.choosing ? qsTrId("setup.choose") : wizard.modeName
                font.pixelSize: wizard.mobile ? 19 : 22; font.bold: true
                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                color: "#19233f"; elide: Text.ElideRight
            }
            Action {
                objectName: "setupBack"
                text: wizard.importing ? qsTrId("glossary.cancel")
                      : wizard.choosing ? qsTrId("setup.skip") : qsTrId("mobile.back")
                enabled: !wizard.controller.keyringBusy
                onClicked: wizard.back()
            }
            Action {
                visible: wizard.mobile && !!wizard.options
                objectName: "setupSave"
                text: qsTrId("mobile.close"); primary: true
                enabled: !!wizard.form?.canSave
                onClicked: {
                    wizard.hideKeyboard()
                    wizard.form.saveChanges()
                }
            }
        }
        Text {
            visible: !wizard.mobile || !wizard.options
            Layout.fillWidth: true
            wrapMode: Text.Wrap; font.pixelSize: 14; color: "#586681"
            text: wizard.choosing ? qsTrId("setup.intro")
                : !wizard.options ? qsTrId("setup.paste")
                : wizard.importing ? qsTrId("setup.review") : qsTrId("setup.details")
        }
        Text {
            visible: !!text
            Layout.fillWidth: true
            wrapMode: Text.Wrap; color: "#a13d28"; font.pixelSize: 14
            text: wizard.problem || (wizard.mobile ? wizard.form?.error || "" : "")
        }
        RowLayout {
            visible: wizard.importing && !wizard.options
            TextField {
                id: link
                objectName: "importLink"
                Layout.fillWidth: true; Layout.preferredWidth: 1
                implicitHeight: wizard.mobile ? 46 : 40
                placeholderText: "underlined://import?…"
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                selectByMouse: true
                onAccepted: wizard.controller.importLink(text.trim())
            }
            Action {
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
                spacing: 9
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
                        padding: 15
                        implicitHeight: contentItem.implicitHeight + padding * 2
                        background: Rectangle {
                            radius: 14; color: mode.down ? "#eeedff" : "white"
                            border.color: mode.hovered || mode.visualFocus ? "#7569e9" : "#dfe4ee"
                        }
                        contentItem: RowLayout {
                            spacing: 12
                            ColumnLayout {
                                spacing: 4
                                Text {
                                    Layout.fillWidth: true
                                    text: mode.text; textFormat: Text.PlainText
                                    wrapMode: Text.Wrap; font.pixelSize: 16; font.bold: true; color: "#202a42"
                                }
                                Text {
                                    id: hint
                                    Layout.fillWidth: true
                                    text: mode.modelData.description || qsTrId("setup." + mode.modelData.options.translationId)
                                    textFormat: Text.PlainText
                                    wrapMode: Text.Wrap; font.pixelSize: 13; color: "#586681"
                                }
                            }
                            Text { text: "→"; font.pixelSize: 20; color: "#5149dd" }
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
