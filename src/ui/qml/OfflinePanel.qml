pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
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
    Text {
        visible: !panel.mobile
        text: qsTrId("offline.title")
        color: "#202a42"; font.pixelSize: 18; font.bold: true
    }
    Note { visible: !panel.mobile; text: qsTrId("offline.description") }
    Rectangle {
        visible: !panel.mobile
        Layout.fillWidth: true
        implicitHeight: details.implicitHeight + 32
        color: "#f7f8fe"; radius: 12; border.color: "#e1e5f0"
        ColumnLayout {
            id: details
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
            spacing: 12
            GridLayout {
                columns: 2
                columnSpacing: 10; rowSpacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text {
                        Layout.fillWidth: true
                        text: panel.current?.label || ""
                        color: "#202a42"; font.pixelSize: 16; font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }
                    Note {
                        text: Number((panel.current?.bytes || 0) / 1000000).toFixed(1) + " MB  ·  " +
                            (panel.downloading ? panel.transfer.progress + "%"
                             : panel.installed ? qsTrId("offline.installed") : qsTrId("offline.absent"))
                        color: panel.installed && !panel.downloading ? "#107863" : "#68738a"
                    }
                }
                Button {
                    id: action
                    objectName: panel.mobile ? "" : "modelAction"
                    enabled: !!panel.current
                    implicitWidth: Math.max(92, contentItem.implicitWidth + 24)
                    implicitHeight: 36
                    text: panel.downloading ? qsTrId("offline.cancel")
                        : !panel.installed ? qsTrId("offline.download")
                        : panel.confirming ? qsTrId("offline.confirm") : qsTrId("offline.remove")
                    background: Rectangle {
                        radius: 8
                        color: action.down ? "#dcdcf5" : panel.installed || panel.downloading ? "#e9ebfa" : "#5149dd"
                    }
                    contentItem: Text {
                        text: action.text; font.pixelSize: 13; font.weight: Font.DemiBold
                        color: panel.confirming ? "#b25038"
                             : panel.installed || panel.downloading || action.down ? "#5149dd" : "white"
                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: panel.modelAction()
                }
            }
            Rectangle {
                visible: panel.downloading
                Layout.fillWidth: true
                implicitHeight: 6; radius: 3; color: "#e1e4f4"
                Rectangle {
                    width: parent.width * (panel.transfer.progress || 0) / 100; height: parent.height
                    radius: 3; color: "#5149dd"
                }
            }
        }
    }
    Note {
        visible: !!panel.transfer.error
        text: panel.transfer.error || ""
        color: panel.mobile ? MobileStyle.danger : "#b25038"
    }
    Note { visible: !panel.mobile; text: qsTrId("offline.noDictionary") }
    Rectangle {
        visible: !panel.mobile
        Layout.fillWidth: true; Layout.topMargin: 6; Layout.bottomMargin: 4
        color: "#e7eaf2"; implicitHeight: 1
    }
    Text {
        visible: !panel.mobile
        text: qsTrId("offline.location")
        color: "#475571"; font.pixelSize: 13; font.weight: Font.Medium
    }
    Note {
        visible: !panel.mobile
        text: panel.controller.preferences.configDir
        wrapMode: Text.WrapAnywhere
    }
}
