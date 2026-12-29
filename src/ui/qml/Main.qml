pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

ApplicationWindow {
    id: root
    required property Controller controller
    required property var desktop
    width: 870
    height: 760
    minimumWidth: 730
    minimumHeight: 580
    visible: true
    color: "#f3f5f9"
    title: "Underlined"
    font.pixelSize: 14
    property bool editing: false
    property bool browsingGlossary: false
    property bool browsingHistory: false
    readonly property int pageIndex: browsingHistory ? 3 : browsingGlossary ? 2 : editing ? 1 : 0
    property real slide: pageIndex
    Behavior on slide { NumberAnimation { duration: 230; easing.type: Easing.OutCubic } }
    readonly property string uiLanguage: controller.preferences.uiLanguage
    onUiLanguageChanged: Qt.uiLanguage = uiLanguage
    onClosing: Qt.quit()

    header: Rectangle {
        height: root.height < 690 ? 64 : 78
        color: "white"
        Rectangle {
            width: parent.width
            height: 1
            anchors.bottom: parent.bottom
            color: "#e4e8f0"
        }
        Row {
            anchors { left: parent.left; leftMargin: 36; verticalCenter: parent.verticalCenter }
            spacing: 12
            Image {
                source: "underlined.svg"
                sourceSize: Qt.size(38, 38)
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "Underlined"; font.pixelSize: 22; font.bold: true
                font.letterSpacing: -0.7; color: "#1a2035"
            }
        }
        Rectangle {
            anchors { right: parent.right; rightMargin: 36; verticalCenter: parent.verticalCenter }
            width: 356; height: 40; radius: 11; color: "#f0f2f7"
            Rectangle {
                objectName: "navIndicator"
                width: 87; height: 32; y: 4; x: 4 + 87 * root.slide
                radius: 8; color: "white"; border.color: "#e4e7ef"
            }
            Row {
                anchors.centerIn: parent
                Repeater {
                    model: [qsTrId("nav.dashboard"), qsTrId("nav.settings"), qsTrId("nav.glossary"), qsTrId("nav.history")]
                    delegate: AbstractButton {
                        id: tab
                        required property string modelData
                        required property int index
                        width: 87; height: 34
                        contentItem: Text {
                            text: tab.modelData
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: tab.index === root.pageIndex ? "#4e44d7" : "#626b82"
                            font.pixelSize: 14; font.weight: Font.DemiBold
                        }
                        objectName: "tab-" + index
                        onClicked: {
                            root.browsingHistory = index === 3
                            root.browsingGlossary = index === 2
                            root.editing = index === 1
                        }
                    }
                }
            }
        }
    }

    Item {
        id: pages
        anchors { fill: parent; topMargin: root.height < 690 ? 12 : 22; bottomMargin: root.height < 690 ? 10 : 18 }
        clip: true
        Dashboard {
            objectName: "dashboard"
            x: 36 - pages.width * root.slide
            width: pages.width - 72
            height: pages.height
            visible: root.slide < 1 || root.pageIndex === 0
            enabled: root.pageIndex === 0
            controller: root.controller
            desktop: root.desktop
            onConfigure: root.editing = true
            onStartCapture: ocr => {
                root.showMinimized()
                root.desktop.begin(ocr)
            }
        }
        Preferences {
            id: prefs
            onImportLink: setup.pasteLink()
            objectName: "preferences"
            shortcutPanel: ShortcutSettings { desktop: root.desktop }
            x: 36 + pages.width * (1 - root.slide)
            width: pages.width - 72
            height: pages.height
            visible: (root.slide > 0 && root.slide < 2) || root.editing
            enabled: root.editing
            controller: root.controller
            onSaved: root.editing = false
        }
        GlossaryPanel {
            objectName: "glossaryPanel"
            x: 36 + pages.width * (2 - root.slide)
            width: pages.width - 72
            height: pages.height
            visible: (root.slide > 1 && root.slide < 3) || root.browsingGlossary
            enabled: root.browsingGlossary
            controller: root.controller
        }
        HistoryPanel {
            objectName: "historyPanel"
            x: 36 + pages.width * (3 - root.slide)
            width: pages.width - 72
            height: pages.height
            visible: root.slide > 2 || root.browsingHistory
            enabled: root.browsingHistory
            controller: root.controller
        }
    }

    Setup {
        id: setup
        controller: root.controller
        unsaved: prefs.dirty
        onSaved: root.editing = false
        onOpened: if (root.visibility === Window.Minimized) root.showNormal()
    }
    Selection { controller: root.controller; desktop: root.desktop }
    Result { controller: root.controller; desktop: root.desktop }
    Connections {
        target: root.controller
        function onChatGptWelcome() { welcome.open() }
    }
    Dialog {
        id: welcome
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: 370
        title: qsTrId("chatgpt.using")
        contentItem: Text {
            text: qsTrId("chatgpt.welcome")
            wrapMode: Text.Wrap; color: "#475571"; font.pixelSize: 14
        }
        footer: DialogButtonBox {
            Button { text: qsTrId("chatgpt.gotIt"); onClicked: welcome.close() }
        }
    }
}
