pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Flickable {
    id: page
    required property Controller controller
    contentHeight: logging.implicitHeight
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: PanelControls.Bar {}

    ColumnLayout {
        id: logging
        property bool saveFailed: false
        width: page.width
        spacing: 10
        Text {
            text: qsTrId("system.logLevel")
            font.pixelSize: 17; font.weight: Font.DemiBold; color: DesktopStyle.ink
        }
        Text {
            Layout.fillWidth: true
            Layout.bottomMargin: 6
            wrapMode: Text.Wrap
            font.pixelSize: 14; color: DesktopStyle.soft
            text: page.controller.logLevelOverride
                  ? qsTrId("system.override").arg(page.controller.logLevelOverride)
                  : qsTrId("system.logHint")
        }
        Repeater {
            model: page.controller.logLevels
            delegate: RadioButton {
                id: row
                required property string modelData
                objectName: "logLevel-" + modelData
                Layout.fillWidth: true
                implicitHeight: Math.max(56, contentItem.implicitHeight + 24)
                padding: 0
                hoverEnabled: true
                text: modelData
                Accessible.description: description.text
                checked: page.controller.logLevel === modelData
                checkable: false
                onClicked: logging.saveFailed = !page.controller.setLogLevel(modelData)
                background: null; indicator: null
                contentItem: RowLayout {
                    spacing: 0
                    Text {
                        Layout.preferredWidth: DesktopStyle.label
                        text: row.text
                        color: DesktopStyle.ink
                        font.pixelSize: DesktopStyle.field; font.weight: Font.DemiBold
                        PanelControls.Mark {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.paintedWidth; height: 26
                            filled: row.checked; lined: filled || row.hovered || row.visualFocus
                        }
                    }
                    Text {
                        id: description
                        Layout.fillWidth: true
                        text: qsTrId("system." + row.modelData)
                        wrapMode: Text.Wrap
                        font.pixelSize: 14; color: DesktopStyle.soft
                    }
                }
            }
        }
        Text {
            visible: logging.saveFailed
            Layout.fillWidth: true
            text: qsTrId("system.saveFailed")
            wrapMode: Text.Wrap; color: DesktopStyle.danger; font.pixelSize: 13
        }
    }
}
