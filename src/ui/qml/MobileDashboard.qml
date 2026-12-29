pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: page
    required property Controller controller
    required property string service
    required property string pair
    signal back()
    spacing: 0

    RowLayout {
        Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 16
        Layout.preferredHeight: 56
        MobileButton { glyph: "back"; text: qsTrId("mobile.back"); onClicked: page.back() }
        Text {
            text: qsTrId("nav.dashboard"); color: MobileStyle.ink
            font.pixelSize: MobileStyle.title; font.weight: Font.DemiBold
        }
        Text {
            Layout.fillWidth: true; Layout.leftMargin: 8
            horizontalAlignment: Text.AlignRight; wrapMode: Text.Wrap
            text: qsTrId("dashboard.count").arg(page.controller.count)
            color: MobileStyle.soft; font.pixelSize: 13
        }
    }
    Flickable {
        id: scroll
        Layout.fillHeight: true; Layout.fillWidth: true
        clip: true; boundsBehavior: Flickable.StopAtBounds
        contentHeight: body.implicitHeight + 16
        ScrollIndicator.vertical: ScrollIndicator {}
        ColumnLayout {
            id: body
            x: 12; width: scroll.width - 24; spacing: 12
            Text {
                Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8
                text: page.service + "  ·  " + page.pair
                textFormat: Text.PlainText; wrapMode: Text.Wrap
                font.pixelSize: MobileStyle.body; color: MobileStyle.ink
            }
            UsagePanel {
                objectName: "usagePanel"
                Layout.fillWidth: true
                mobile: true
                controller: page.controller
            }
        }
    }
}
