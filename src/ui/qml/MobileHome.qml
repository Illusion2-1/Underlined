pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: home
    required property int gutter
    required property bool compact
    required property bool typing
    required property bool busy
    required property bool ready
    required property string target
    required property bool targetEnabled
    required property string setupText
    property alias editor: source
    signal configure()
    signal pick(bool camera)
    signal targets()
    signal translate()
    spacing: 0

    MobilePaper {
        Layout.fillWidth: true; Layout.fillHeight: true
        ScrollView {
            anchors { left: parent.left; right: parent.right; top: parent.top; bottom: footer.top }
            TextArea {
                id: source
                objectName: "mobileSource"
                placeholderText: qsTrId("mobile.placeholder")
                font.pixelSize: length > 140 ? MobileStyle.readingLong : MobileStyle.reading
                wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText
                padding: 12; leftPadding: home.gutter; rightPadding: home.gutter
                color: MobileStyle.ink; placeholderTextColor: MobileStyle.hint
                selectionColor: MobileStyle.mark; selectedTextColor: MobileStyle.ink
                cursorDelegate: Rectangle { width: 2; color: MobileStyle.accent }
                background: Item {}
            }
        }
        ColumnLayout {
            id: footer
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            spacing: 0
            Text {
                visible: source.length > 7000
                Layout.alignment: Qt.AlignRight; Layout.rightMargin: home.gutter; Layout.bottomMargin: 12
                text: source.length + " / 8000"
                color: source.length > 8000 ? MobileStyle.danger : MobileStyle.soft
                font.pixelSize: MobileStyle.body
            }
            AbstractButton {
                id: setup
                visible: !home.ready && !home.busy && !home.typing
                Layout.fillWidth: true; Layout.leftMargin: home.gutter - 8; Layout.rightMargin: home.gutter - 8
                Layout.bottomMargin: 12
                implicitHeight: Math.max(52, contentItem.implicitHeight + 24)
                padding: 12; text: home.setupText
                background: Rectangle {
                    radius: 16; color: setup.down || setup.visualFocus ? MobileStyle.line : MobileStyle.ground
                }
                contentItem: RowLayout {
                    spacing: 12
                    Text {
                        Layout.fillWidth: true
                        text: setup.text; textFormat: Text.PlainText; wrapMode: Text.Wrap
                        color: MobileStyle.ink; font.pixelSize: MobileStyle.body
                    }
                    MobileIcon { name: "next"; size: 18; color: MobileStyle.soft }
                }
                onClicked: home.configure()
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true; Layout.preferredHeight: home.compact ? 56 : 72
        Layout.leftMargin: home.gutter - 12; Layout.rightMargin: home.gutter - 8
        spacing: 0
        MobileButton {
            glyph: "camera"; text: qsTrId("mobile.camera"); ink: MobileStyle.soft
            onClicked: home.pick(true)
        }
        MobileButton {
            glyph: "photo"; text: qsTrId("mobile.pick"); ink: MobileStyle.soft
            onClicked: home.pick(false)
        }
        MobileButton {
            visible: !source.length
            glyph: "paste"; text: qsTrId("mobile.paste"); ink: MobileStyle.soft
            onClicked: {
                source.paste()
                if (!source.length)
                    ToolTip.show(qsTrId("mobile.emptyClipboard"), 1600)
            }
        }
        MobileButton {
            visible: source.length > 0
            glyph: "close"; text: qsTrId("mobile.clear"); ink: MobileStyle.soft
            onClicked: source.clear()
        }
        Item { Layout.fillWidth: true }
        MobileTarget {
            Layout.fillWidth: true; Layout.maximumWidth: implicitWidth
            leftPadding: 0
            enabled: home.targetEnabled; text: home.target
            onClicked: home.targets()
        }
        MobileButton {
            glyph: "forward"; text: qsTrId("mobile.translate")
            primary: true
            enabled: !!source.text.trim() && source.length <= 8000 && !home.busy
            onClicked: home.translate()
        }
    }
}
