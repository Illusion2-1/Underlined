pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Flickable {
    id: page
    required property Controller controller
    contentHeight: sections.implicitHeight
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    ColumnLayout {
        id: sections
        width: page.width
        spacing: 16

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: logging.implicitHeight + 44
            radius: 17; color: "white"; border.color: "#dfe4ee"
            ColumnLayout {
                id: logging
                property bool saveFailed: false
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 22 }
                spacing: 10
                Text {
                    text: qsTrId("system.logLevel")
                    font.pixelSize: 17; font.bold: true; color: "#202a42"
                }
                Text {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 6
                    wrapMode: Text.Wrap
                    font.pixelSize: 14; color: "#68738a"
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
                        leftPadding: 48; rightPadding: 16
                        text: modelData
                        Accessible.description: description.text
                        checked: page.controller.logLevel === modelData
                        checkable: false
                        onClicked: logging.saveFailed = !page.controller.setLogLevel(modelData)
                        background: Rectangle {
                            radius: 10
                            color: row.checked ? "#f0efff" : row.hovered ? "#eff2f9" : "#f6f7fc"
                            border.color: row.visualFocus ? "#5149dd" : row.checked ? "#bcb7f6" : "transparent"
                        }
                        indicator: Rectangle {
                            x: 16; anchors.verticalCenter: parent.verticalCenter
                            width: 18; height: 18; radius: 9
                            color: "white"; border.width: row.checked ? 5 : 1
                            border.color: row.checked ? "#5149dd" : "#aab5cd"
                        }
                        contentItem: RowLayout {
                            spacing: 12
                            Text {
                                Layout.preferredWidth: 60
                                text: row.text
                                color: row.checked ? "#5149dd" : "#202a42"
                                font.pixelSize: 15; font.bold: true
                            }
                            Text {
                                id: description
                                Layout.fillWidth: true
                                text: qsTrId("system." + row.modelData)
                                wrapMode: Text.Wrap
                                font.pixelSize: 14; color: "#475571"
                            }
                        }
                    }
                }
                Text {
                    visible: logging.saveFailed
                    Layout.fillWidth: true
                    text: qsTrId("system.saveFailed")
                    wrapMode: Text.Wrap; color: "#bd4f30"; font.pixelSize: 13
                }
            }
        }
    }
}
