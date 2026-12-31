pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Flickable {
    id: page
    required property Controller controller
    required property var desktop
    property bool settingsDirty: false
    signal configure(string model)
    signal showHistory()
    signal startCapture(bool ocr)
    boundsBehavior: Flickable.StopAtBounds
    contentWidth: width
    contentHeight: body.height
    ScrollBar.vertical: PanelControls.Bar {}
    readonly property bool compact: height < 560
    readonly property var config: controller.preferences
    readonly property var service: config.translators.find(option => option.id === config.translationId)
    TranslationLanguages { id: languages; config: page.config }
    readonly property bool ready: config.offline ? !!controller.offline.installed?.includes(config.offlineModel)
                                                 : service?.chatgpt ? !!controller.chatgpt.ready : !!service?.ready

    component Language: PanelControls.Choice {
        id: language
        required property bool source
        objectName: source ? "homeSource" : "homeTarget"
        heading: source ? qsTrId("settings.source") : qsTrId("settings.target")
        label: source ? qsTrId("prose.from") : qsTrId("prose.into")
        model: source ? languages.sources : languages.targets
        textRole: "label"; valueRole: "id"
        readonly property int savedIndex: model.findIndex(item => item.id === (source ? languages.source : languages.target))
        currentIndex: savedIndex
        enabled: !page.settingsDirty && !page.controller.keyringBusy && !page.controller.offline.active
        width: Math.min(implicitWidth, page.width - 4)
        size: page.compact ? 34 : DesktopStyle.display
        weight: page.compact ? 4 : 5
        popup: LanguageMenu { field: language; y: language.lineY }
        onActivated: index => {
            // Arrow keys move the closed combo even when the pair still needs setup.
            if (currentIndex !== savedIndex)
                currentIndex = Qt.binding(() => language.savedIndex)
            if (!enabled)
                return
            const id = model[index].id
            if (!page.config.offline) {
                page.controller.apply(source ? {sourceLanguage: id} : {language: id})
                return
            }
            const pair = languages.modelFor(source, id)
            if (page.controller.offline.installed.includes(pair))
                page.controller.apply({offlineModel: pair})
            else
                page.configure(pair)
        }
    }
    component Space: Item {
        Layout.fillHeight: true
        Layout.minimumHeight: page.compact ? 10 : 18
        Layout.preferredHeight: Layout.minimumHeight
    }
    ColumnLayout {
        id: body
        width: page.width; height: Math.max(implicitHeight, page.height)
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Rectangle { implicitWidth: 18; implicitHeight: 3; color: page.ready ? DesktopStyle.done : DesktopStyle.danger }
            Text {
                color: DesktopStyle.soft; font.pixelSize: DesktopStyle.body
                text: page.controller.status || (page.controller.keyringBusy ? qsTrId("settings.busy")
                      : page.ready ? qsTrId("dashboard.idle")
                      : page.config.offline ? qsTrId("offline.absent")
                      : page.service?.chatgpt ? qsTrId("chatgpt.setup") : qsTrId("dashboard.noKey"))
                elide: Text.ElideRight
                Layout.maximumWidth: page.width * 0.46
            }
            PanelControls.Action {
                text: page.settingsDirty ? qsTrId("dashboard.saveBeforeSwitching")
                      : page.config.offline ? "Bergamot" : page.service?.label || qsTrId("dashboard.unavailable")
                font.pixelSize: page.settingsDirty ? 13 : DesktopStyle.body
                Layout.minimumWidth: page.settingsDirty ? implicitWidth : 0
                onClicked: page.configure("")
            }
            PanelControls.Action {
                visible: !page.ready && !page.settingsDirty; primary: true
                text: qsTrId("dashboard.configure"); onClicked: page.configure("")
            }
            Item {
                Layout.fillWidth: true
                Text {
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    visible: page.controller.count > 0 && implicitWidth <= parent.width
                    text: qsTrId("dashboard.count").arg(page.controller.count)
                    color: DesktopStyle.soft; font.pixelSize: DesktopStyle.small
                }
            }
        }
        Space {}
        Item {
            Layout.fillWidth: true; implicitHeight: sentence.height
            Column {
                id: sentence
                spacing: page.compact ? 5 : 10
                Language { id: from; source: true }
                Language { source: false }
            }
            AbstractButton {
                id: latest
                hoverEnabled: true
                objectName: "latestTranslation"
                Accessible.name: qsTrId("home.latest")
                readonly property var entry: page.controller.latestTranslation
                x: Math.max(sentence.width + 32, page.width * 0.55)
                width: parent.width - x; height: parent.height
                visible: !!entry.source && width >= 220
                onClicked: page.showHistory()
                contentItem: Column {
                    spacing: sentence.spacing
                    Repeater {
                        model: 2
                        delegate: Item {
                            id: line
                            required property int index
                            width: latest.width; height: from.height
                            Text {
                                id: excerpt
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width
                                text: ((parent.index ? latest.entry.translation : latest.entry.source) || "")
                                    .slice(0, 200).replace(/\s+/g, " ")
                                textFormat: Text.PlainText; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                                font.pixelSize: DesktopStyle.title
                                font.family: parent.index ? latest.font.family : DesktopStyle.original
                                color: parent.index ? DesktopStyle.ink : DesktopStyle.soft
                                PanelControls.Mark {
                                    visible: !line.index
                                    width: excerpt.paintedWidth; height: excerpt.height + 3
                                    filled: latest.hovered || latest.visualFocus
                                }
                            }
                        }
                    }
                }
            }
        }
        Space {}
        RowLayout {
            Layout.fillWidth: true
            spacing: 32
            Repeater {
                model: 2
                delegate: AbstractButton {
                    id: action
                    hoverEnabled: true
                    required property int index
                    readonly property bool ocr: index === 1
                    readonly property bool missing: ocr && !page.desktop.hasOcr
                    readonly property bool hot: hovered || visualFocus
                    property real progress: hot ? 1 : 0
                    Behavior on progress { NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }
                    Layout.fillWidth: true; Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    implicitHeight: contentItem.implicitHeight
                    enabled: !page.controller.keyringBusy
                    text: ocr ? qsTrId("capture.ocr") : qsTrId("capture.text")
                    onClicked: page.startCapture(ocr)
                    contentItem: Column {
                        spacing: 6
                        Text {
                            id: gesture
                            text: action.text; color: DesktopStyle.ink
                            font.pixelSize: 24; font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                            leftPadding: action.ocr ? 10 : 0; rightPadding: leftPadding; height: 40
                            Rectangle {
                                z: -1; color: DesktopStyle.mark
                                width: parent.width * action.progress
                                height: action.ocr ? parent.height * action.progress : parent.height
                                Rectangle {
                                    visible: !action.ocr && action.progress > 0
                                    anchors.right: parent.right; y: -3
                                    width: 2; height: parent.height + 6; color: DesktopStyle.ink
                                }
                            }
                            PanelControls.Mark {
                                visible: !action.ocr; anchors.fill: parent
                                bleed: 0; weight: 3
                            }
                            PanelControls.Corners {
                                visible: action.ocr; anchors.fill: parent; anchors.margins: -action.progress * 3
                            }
                        }
                        Text {
                            text: page.desktop.shortcuts[action.index]; color: DesktopStyle.ink
                            font.pixelSize: DesktopStyle.body; font.weight: Font.DemiBold
                        }
                        Text {
                            width: parent.width; wrapMode: Text.Wrap
                            visible: action.missing || !page.compact
                            text: action.missing ? qsTrId("dashboard.noOcr")
                                  : action.ocr ? qsTrId("dashboard.ocrHint") : qsTrId("dashboard.textHint")
                            color: action.missing ? DesktopStyle.danger : DesktopStyle.soft; font.pixelSize: 13
                        }
                    }
                }
            }
        }
        Text {
            Layout.topMargin: 8; Layout.fillWidth: true; wrapMode: Text.Wrap
            text: page.desktop.shortcuts[2]; visible: text !== qsTrId("shortcuts.enabled")
            color: text === qsTrId("shortcuts.registering") ? DesktopStyle.soft : DesktopStyle.danger
            font.pixelSize: 13
        }
        Space {}
        UsagePanel {
            objectName: "usagePanel"
            controller: page.controller
            Layout.fillWidth: true; Layout.fillHeight: true
            Layout.maximumHeight: page.compact ? 212 : 256
        }
    }
}
