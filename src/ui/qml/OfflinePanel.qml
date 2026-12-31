pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property Controller controller
    required property var pair
    property bool mobile: false
    required property bool advanced
    onAdvancedChanged: confirming = false
    readonly property var transfer: controller.offline
    readonly property bool installed: !!transfer.installed?.includes(pair?.id)
    readonly property bool downloading: !!transfer.active
    readonly property var current: downloading
        ? controller.preferences.offlineModels.find(item => item.id === transfer.active) : pair
    property bool confirming: false
    onPairChanged: confirming = false
    onVisibleChanged: confirming = false
    spacing: mobile ? 0 : 12
    Layout.preferredHeight: mobile ? implicitHeight : -1

    component Note: SettingsControls.Hint {
        mobile: panel.mobile
        font.pixelSize: mobile ? MobileStyle.body : 13; lineHeight: 1.25
        textFormat: Text.PlainText
    }

    SettingsControls.Action {
        visible: panel.mobile && panel.advanced === (panel.installed && !panel.downloading)
        objectName: panel.mobile ? "modelAction" : ""
        enabled: !!panel.current
        text: action.text
        value: panel.downloading
            ? (panel.current?.id !== panel.pair?.id ? panel.current?.label + " · " : "") + panel.transfer.progress + "%"
            : Number((panel.current?.bytes || 0) / 1000000).toFixed(1) + " MB"
        danger: panel.installed && !panel.downloading
        onClicked: panel.modelAction()
        Rectangle {
            visible: panel.downloading
            anchors.bottom: parent.bottom
            width: parent.width * (panel.transfer.progress || 0) / 100; height: 2; color: MobileStyle.accent
        }
    }
    function modelAction() {
        if (downloading)
            controller.cancelDownload()
        else if (!installed)
            controller.downloadModel(pair.id)
        else if (!confirming) {
            confirming = true
            reset.restart()
        } else {
            confirming = false
            controller.removeModel(pair.id)
        }
    }
    Timer { id: reset; interval: 4000; onTriggered: panel.confirming = false }
    GridLayout {
        visible: !panel.mobile
        columns: 2
        columnSpacing: 10; rowSpacing: 10
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Text {
                Layout.fillWidth: true
                text: panel.current?.label || ""
                color: DesktopStyle.ink; font.pixelSize: DesktopStyle.title; font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Note {
                text: Number((panel.current?.bytes || 0) / 1000000).toFixed(1) + " MB  ·  " +
                    (panel.downloading ? panel.transfer.progress + "%"
                     : panel.installed ? qsTrId("offline.installed") : qsTrId("offline.absent"))
            }
        }
        PanelControls.Action {
            id: action
            objectName: panel.mobile ? "" : "modelAction"
            enabled: !!panel.current
            primary: !panel.installed && !panel.downloading
            danger: panel.installed && !panel.downloading
            text: panel.downloading ? qsTrId("offline.cancel")
                : !panel.installed ? qsTrId("offline.download")
                : panel.confirming ? qsTrId("offline.confirm") : qsTrId("offline.remove")
            onClicked: panel.modelAction()
        }
    }
    PanelControls.Trace {
        visible: !panel.mobile && panel.downloading
        Layout.fillWidth: true
        ratio: (panel.transfer.progress || 0) / 100
    }
    Note { visible: !panel.mobile; text: qsTrId("offline.description") }
    Note {
        visible: !!panel.transfer.error
        text: panel.transfer.error || ""
        color: DesktopStyle.danger
    }
    Note { visible: !panel.mobile; text: qsTrId("offline.noDictionary") }
    SettingsControls.Divider { visible: !panel.mobile }
    Text {
        visible: !panel.mobile
        text: qsTrId("offline.location")
        color: DesktopStyle.soft; font.pixelSize: 13; font.weight: Font.Medium
    }
    Note {
        visible: !panel.mobile
        text: panel.controller.preferences.configDir
        wrapMode: Text.WrapAnywhere
    }
}
