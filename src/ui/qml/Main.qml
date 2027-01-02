pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property Controller controller
    required property var desktop
    width: 920; height: 760
    minimumWidth: 730; minimumHeight: 580
    visible: true
    color: DesktopStyle.paper
    title: "Underlined"
    font.pixelSize: DesktopStyle.body
    readonly property int gutter: width < 800 ? 36 : 48
    property bool editing: false
    property int browseIndex: 0
    readonly property int pageIndex: editing ? 3 : browseIndex
    property real slide: pageIndex
    property real slideStart: 0
    onPageIndexChanged: slideStart = slide
    Behavior on slide { NumberAnimation { duration: 230; easing.type: Easing.OutCubic } }
    readonly property string uiLanguage: controller.preferences.uiLanguage
    onUiLanguageChanged: Qt.uiLanguage = uiLanguage
    property bool trayAvailable: true
    // Without a notification area the taskbar must still offer a way back.
    onClosing: close => {
        if (!trayAvailable) {
            close.accepted = false
            showMinimized()
        }
    }

    function go(index: int) {
        // Change the underlying tab while Settings is active so no third page opens.
        if (index === 3) {
            editing = true
            browseIndex = 0
        } else {
            browseIndex = index
            editing = false
        }
    }
    header: Item {
        height: root.height < 690 ? 60 : 72
        AbstractButton {
            anchors { left: parent.left; leftMargin: root.gutter; verticalCenter: parent.verticalCenter }
            implicitWidth: contentItem.implicitWidth; implicitHeight: 32
            text: "Underlined"
            onClicked: root.go(0)
            contentItem: Row {
                spacing: 9
                Image { anchors.verticalCenter: parent.verticalCenter; source: "underlined.svg"; sourceSize: Qt.size(28, 28) }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Underlined"; font.pixelSize: 19; font.weight: Font.DemiBold
                    font.letterSpacing: -0.6; color: DesktopStyle.ink
                    PanelControls.Mark {
                        anchors.fill: parent; anchors.bottomMargin: -2
                        bleed: 0; weight: 3; line: DesktopStyle.mark
                    }
                }
            }
        }
        Row {
            id: nav
            anchors { right: parent.right; rightMargin: root.gutter; verticalCenter: parent.verticalCenter }
            spacing: 28
            component Tab: PanelControls.Action {
                id: word
                required property int index
                font.pixelSize: DesktopStyle.field
                tab: true
                selected: index === root.pageIndex
                background: PanelControls.Mark {
                    lined: !word.selected && word.hot
                }
                onClicked: root.go(index)
            }
            PanelControls.Action {
                visible: !root.trayAvailable
                text: qsTrId("tray.quit")
                onClicked: Qt.exit(0)
            }
            Tab { id: home; index: 0; objectName: "tab-home"; text: qsTrId("nav.home") }
            Tab { id: glossary; index: 1; objectName: "tab-glossary"; text: qsTrId("nav.glossary") }
            Tab { id: history; index: 2; objectName: "tab-history"; text: qsTrId("nav.history") }
            Tab { id: settings; index: 3; objectName: "tab-settings"; text: qsTrId("nav.settings") }
        }
        PanelControls.Mark {
            objectName: "navIndicator"
            readonly property list<Item> tabs: [home, glossary, history, settings]
            readonly property Item start: tabs[Math.floor(root.slide)]
            readonly property Item end: tabs[Math.ceil(root.slide)]
            readonly property real fraction: root.slide % 1
            x: nav.x + start.x + (end.x - start.x) * fraction - 3
            width: start.width + (end.width - start.width) * fraction + 6
            anchors.verticalCenter: nav.verticalCenter
            height: 26; bleed: 0; filled: true
            Rectangle {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: 2; height: parent.height + 6; color: DesktopStyle.ink
            }
        }
    }

    Item {
        id: pages
        anchors { fill: parent; topMargin: root.height < 690 ? 8 : 16; bottomMargin: root.height < 690 ? 14 : 26 }
        clip: true
        readonly property real pageWidth: width - 2 * root.gutter
        // Normalize the indicator's remaining travel, even when interrupted mid-slide.
        readonly property real distance: Math.abs(root.pageIndex - root.slideStart)
        readonly property real remaining: distance ? (root.pageIndex - root.slide) / distance : 0
        opacity: 1 - Math.abs(remaining)
        function offset(index: int): real { return root.gutter + (index === root.pageIndex ? 16 * remaining : 0) }
        Dashboard {
            objectName: "dashboard"
            x: pages.offset(0); width: pages.pageWidth; height: pages.height
            visible: root.pageIndex === 0
            enabled: visible
            controller: root.controller
            desktop: root.desktop
            settingsDirty: prefs.dirty
            onConfigure: model => {
                prefs.section = Preferences.General
                if (model)
                    prefs.preselect("", model)
                root.go(3)
            }
            onShowHistory: {
                root.go(2)
                historyPanel.showLatest()
            }
            onStartCapture: ocr => {
                root.showMinimized()
                root.desktop.begin(ocr)
            }
        }
        GlossaryPanel {
            objectName: "glossaryPanel"
            x: pages.offset(1); width: pages.pageWidth; height: pages.height
            visible: root.pageIndex === 1
            enabled: visible
            controller: root.controller
        }
        HistoryPanel {
            id: historyPanel
            objectName: "historyPanel"
            x: pages.offset(2); width: pages.pageWidth; height: pages.height
            visible: root.pageIndex === 2
            enabled: visible
            controller: root.controller
        }
        Preferences {
            id: prefs
            onImportLink: setup.pasteLink()
            objectName: "preferences"
            shortcutPanel: ShortcutSettings { desktop: root.desktop }
            x: pages.offset(3); width: pages.pageWidth; height: pages.height
            visible: root.pageIndex === 3
            enabled: visible
            controller: root.controller
            onSaved: root.editing = false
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
    PanelControls.Sheet {
        id: welcome
        contentItem: ColumnLayout {
            spacing: 20
            Text {
                text: qsTrId("chatgpt.using")
                font.pixelSize: DesktopStyle.prose; font.weight: Font.DemiBold; color: DesktopStyle.ink
            }
            Text {
                Layout.fillWidth: true; text: qsTrId("chatgpt.welcome")
                wrapMode: Text.Wrap; color: DesktopStyle.soft; font.pixelSize: DesktopStyle.body
            }
            PanelControls.Action {
                Layout.alignment: Qt.AlignRight
                primary: true; text: qsTrId("chatgpt.gotIt"); onClicked: welcome.close()
            }
        }
    }
}
