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
    padding: mobile ? 0 : width < 800 ? 36 : 48
    leftPadding: mobile ? inset : padding
    rightPadding: leftPadding
    width: parent.width; height: parent.height
    background: Rectangle { color: wizard.mobile ? wizard.surface : DesktopStyle.paper }
    Overlay.modal: Rectangle { color: wizard.mobile ? wizard.surface : DesktopStyle.paper }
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

    component Action: PanelControls.Action {
        id: button
        implicitHeight: wizard.mobile ? 48 : 36
        horizontalPadding: wizard.mobile ? (primary ? 20 : 12) : primary ? 14 : 0
        Component.onCompleted: {
            if (wizard.mobile) {
                background = surface.createObject(button)
                contentItem = label.createObject(button)
            }
        }
        Component {
            id: surface
            Rectangle {
                radius: 24
                color: button.primary
                    ? (!button.enabled ? MobileStyle.disabled : button.down ? MobileStyle.accentDown : MobileStyle.accent)
                    : button.down || button.visualFocus ? MobileStyle.pressed : "transparent"
            }
        }
        Component {
            id: label
            Text {
                text: button.text
                color: !button.enabled ? MobileStyle.faint : button.primary ? MobileStyle.paper : MobileStyle.accent
                font.pixelSize: MobileStyle.body; font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            }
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
                font.pixelSize: DesktopStyle.heading; font.weight: Font.DemiBold
                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14
                color: DesktopStyle.ink; elide: Text.ElideRight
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
            wrapMode: Text.Wrap; font.pixelSize: 14; color: DesktopStyle.soft
            text: wizard.choosing ? qsTrId("setup.intro")
                : !wizard.options ? qsTrId("setup.paste")
                : wizard.importing ? qsTrId("setup.review") : qsTrId("setup.details")
        }
        Text {
            visible: !!text
            Layout.fillWidth: true
            leftPadding: wizard.mobile ? MobileStyle.gutter : 0; rightPadding: leftPadding
            bottomPadding: wizard.mobile ? 8 : 0
            wrapMode: Text.Wrap; color: wizard.mobile ? MobileStyle.danger : DesktopStyle.danger
            font.pixelSize: wizard.mobile ? MobileStyle.body : 14
            text: wizard.problem || (wizard.mobile ? wizard.form?.error || "" : "")
        }
        GridLayout {
            visible: wizard.importing && !wizard.options
            columns: wizard.mobile ? 1 : 2
            Layout.margins: wizard.mobile ? MobileStyle.gutter : 0
            rowSpacing: 16
            PanelControls.Field {
                id: link
                mobile: wizard.mobile
                objectName: "importLink"
                Layout.fillWidth: true; Layout.preferredWidth: 1
                implicitHeight: wizard.mobile ? 48 : 36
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
        Item { visible: wizard.importing && !wizard.options; Layout.fillHeight: true }
        Flickable {
            id: scroll
            visible: wizard.choosing || !!wizard.options
            Layout.fillHeight: true; Layout.fillWidth: true
            implicitHeight: wizard.choosing ? choices.implicitHeight : 0
            clip: true
            interactive: wizard.choosing || wizard.mobile
            contentHeight: wizard.choosing ? choices.implicitHeight : editor.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: PanelControls.Bar { mobile: wizard.mobile }
            ColumnLayout {
                id: choices
                visible: wizard.choosing
                width: scroll.width
                spacing: 0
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
                        hoverEnabled: !wizard.mobile
                        text: wizard.titleFor(modelData)
                        Accessible.description: hint.text
                        Layout.fillWidth: true
                        padding: wizard.mobile ? 16 : 0
                        horizontalPadding: wizard.mobile ? MobileStyle.gutter : padding
                        implicitHeight: Math.max(56, contentItem.implicitHeight + (wizard.mobile ? 32 : 8))
                        SettingsControls.Surface {
                            anchors.fill: parent; z: -1
                            visible: wizard.mobile; pressed: mode.down || mode.visualFocus
                        }
                        contentItem: RowLayout {
                            spacing: 12
                            GridLayout {
                                columns: wizard.mobile ? 1 : 2
                                rowSpacing: 4; columnSpacing: 12
                                Text {
                                    Layout.fillWidth: wizard.mobile
                                    Layout.preferredWidth: wizard.mobile ? -1 : 270
                                    text: mode.text; textFormat: Text.PlainText
                                    wrapMode: Text.Wrap; font.pixelSize: wizard.mobile ? MobileStyle.title : DesktopStyle.prose
                                    font.weight: Font.DemiBold; color: DesktopStyle.ink
                                    PanelControls.Mark {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: parent.paintedWidth; height: parent.height + 4
                                        visible: !wizard.mobile; filled: mode.hovered || mode.visualFocus
                                    }
                                }
                                Text {
                                    id: hint
                                    Layout.fillWidth: true
                                    visible: !!text
                                    text: mode.modelData.description || (wizard.mobile ? "" : qsTrId("setup." + mode.modelData.options.translationId))
                                    textFormat: Text.PlainText
                                    wrapMode: Text.Wrap; font.pixelSize: wizard.mobile ? MobileStyle.body : DesktopStyle.body
                                    color: wizard.mobile ? MobileStyle.soft : DesktopStyle.soft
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
                                visible: wizard.mobile; text: "›"; font.pixelSize: MobileStyle.reading
                                color: MobileStyle.faint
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
