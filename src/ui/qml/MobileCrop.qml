pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

GridLayout {
    id: crop
    required property int gutter
    required property bool wide
    required property bool ready
    required property bool busy
    required property bool supportsImages
    required property string target
    required property bool targetEnabled
    property alias selection: picture
    signal configure()
    signal targets()
    signal process(bool direct)
    columns: wide ? 2 : 1
    rowSpacing: 0; columnSpacing: 0

    MobilePaper {
        Layout.fillWidth: true; Layout.fillHeight: true
        Layout.bottomMargin: crop.wide ? 12 : 0
        stage: true; color: MobileStyle.canvas
        ImageSelection {
            id: picture
            objectName: "imageSelection"
            anchors { fill: parent; margins: 12 }
        }
        Label {
            visible: !picture.cropped
            anchors { bottom: parent.bottom; bottomMargin: 20; horizontalCenter: parent.horizontalCenter }
            text: qsTrId("mobile.drag"); color: MobileStyle.paper; font.pixelSize: MobileStyle.body
            padding: 7; leftPadding: 14; rightPadding: 14
            background: Rectangle { radius: 16; color: Qt.alpha(MobileStyle.canvas, 0.7) }
        }
    }
    GridLayout {
        Layout.fillWidth: !crop.wide
        Layout.preferredWidth: crop.wide ? 260 : 1
        Layout.preferredHeight: crop.wide ? implicitHeight : 72
        Layout.leftMargin: crop.gutter - 12; Layout.rightMargin: crop.gutter - 8
        Layout.alignment: Qt.AlignBottom
        Layout.bottomMargin: crop.wide ? 12 : 0
        columns: crop.wide ? 1 : 3
        columnSpacing: 0; rowSpacing: 0
        MobileTarget {
            Layout.fillWidth: true; Layout.maximumWidth: implicitWidth
            text: crop.target; enabled: crop.targetEnabled
            onClicked: crop.targets()
        }
        Item { visible: !crop.wide; Layout.fillWidth: true }
        Row {
            Layout.alignment: Qt.AlignLeft
            MobileButton {
                visible: crop.ready && crop.supportsImages
                enabled: picture.status === Image.Ready && !crop.busy
                objectName: crop.supportsImages ? "scanSelection" : ""
                glyph: "scan"; ink: MobileStyle.soft; text: qsTrId("mobile.ocr")
                onClicked: crop.process(false)
            }
            MobileButton {
                enabled: !crop.busy && (!crop.ready || picture.status === Image.Ready)
                objectName: crop.supportsImages ? "sendSelection" : "scanSelection"
                glyph: ""; labeled: true; primary: true
                text: !crop.ready ? qsTrId("mobile.configure")
                    : picture.cropped ? qsTrId("mobile.directSelection") : qsTrId("mobile.direct")
                onClicked: crop.ready ? crop.process(crop.supportsImages) : crop.configure()
            }
        }
    }
}
