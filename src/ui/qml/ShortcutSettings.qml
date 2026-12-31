pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    required property var desktop
    readonly property bool kde: desktop.shortcutEditor === "kde"
    property bool failed: false
    spacing: 16

    Connections {
        target: page.desktop
        function onShortcutConfigurationFailed() { page.failed = true }
    }

    Text {
        text: page.desktop.shortcuts[2]
        font.pixelSize: 15; font.weight: Font.DemiBold; color: DesktopStyle.ink
    }
    Repeater {
        model: [qsTrId("capture.text"), qsTrId("capture.ocr")]
        delegate: RowLayout {
            id: row
            required property int index
            required property string modelData
            Layout.fillWidth: true
            spacing: 0; Layout.preferredHeight: 40
            Text {
                Layout.preferredWidth: DesktopStyle.label
                text: row.modelData
                color: DesktopStyle.ink; font.pixelSize: 15
            }
            Text {
                objectName: "binding-" + row.index
                text: page.desktop.shortcuts[row.index]
                color: DesktopStyle.ink; font.pixelSize: DesktopStyle.title; font.weight: Font.DemiBold
            }
        }
    }
    Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap; font.pixelSize: 14; lineHeight: 1.3
        color: page.failed ? DesktopStyle.danger : DesktopStyle.soft
        text: page.failed ? qsTrId("shortcuts.openFailed")
              : page.kde ? qsTrId("shortcuts.kdeHint")
              : page.desktop.shortcutEditor === "portal" ? qsTrId("shortcuts.portalHint")
              : qsTrId("shortcuts.fixed")
    }
    PanelControls.Action {
        objectName: "configureShortcuts"
        visible: page.desktop.shortcutEditor.length > 0
        text: page.kde ? qsTrId("shortcuts.kde") : qsTrId("shortcuts.system")
        onClicked: {
            page.failed = false
            page.desktop.configureShortcuts()
        }
    }
}
