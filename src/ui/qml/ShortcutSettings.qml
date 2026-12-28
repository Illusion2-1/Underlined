pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: page
    required property Controller controller
    readonly property bool kde: controller.shortcutEditor === "kde"
    property bool failed: false
    spacing: 16

    Connections {
        target: page.controller
        function onShortcutConfigurationFailed() { page.failed = true }
    }

    Text {
        text: page.controller.shortcuts[2]
        font.pixelSize: 15; font.weight: Font.DemiBold; color: "#202a42"
    }
    Repeater {
        model: [qsTrId("capture.text"), qsTrId("capture.ocr")]
        delegate: Rectangle {
            id: row
            required property int index
            required property string modelData
            Layout.fillWidth: true
            implicitHeight: 58; radius: 10
            color: "#f6f7fc"
            Text {
                anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
                text: row.modelData
                color: "#202a42"; font.pixelSize: 15
            }
            Text {
                objectName: "binding-" + row.index
                anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                text: page.controller.shortcuts[row.index]
                color: "#5149dd"; font.pixelSize: 15; font.weight: Font.DemiBold
            }
        }
    }
    Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap; font.pixelSize: 14; lineHeight: 1.3
        color: page.failed ? "#bd4f30" : "#68738a"
        text: page.failed ? qsTrId("shortcuts.openFailed")
              : page.kde ? qsTrId("shortcuts.kdeHint")
              : page.controller.shortcutEditor === "portal" ? qsTrId("shortcuts.portalHint")
              : qsTrId("shortcuts.fixed")
    }
    AbstractButton {
        id: configure
        objectName: "configureShortcuts"
        visible: page.controller.shortcutEditor.length > 0
        implicitHeight: 40; implicitWidth: contentItem.implicitWidth + 32
        background: Rectangle { radius: 9; color: configure.down ? "#dcd9fc" : "#eceafe" }
        contentItem: Text {
            text: page.kde ? qsTrId("shortcuts.kde") : qsTrId("shortcuts.system")
            font.pixelSize: 14; font.bold: true; color: "#5149dd"
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
        onClicked: {
            page.failed = false
            page.controller.configureShortcuts()
        }
    }
}
