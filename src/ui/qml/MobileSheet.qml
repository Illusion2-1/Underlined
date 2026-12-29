pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: sheet
    property string title
    property var options: []
    property string current
    signal chosen(string id)
    function show(heading: string, rows: var, selected: string) {
        title = heading
        options = rows
        current = selected
        open()
    }
    onOpened: {
        const index = options.findIndex(item => item.id === current)
        list.positionViewAtIndex(Math.max(0, index), ListView.Contain)
    }

    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    width: Math.min(500, parent.width - 16)
    height: Math.min(parent.height - 16, heading.height + list.contentHeight + 30)
    x: (parent.width - width) / 2
    y: parent.height - height - 8
    padding: 12
    background: Rectangle { radius: 24; color: "white" }
    Overlay.modal: Rectangle { color: "#54151e39" }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 130 }
        NumberAnimation { property: "scale"; from: 0.97; to: 1; duration: 165; easing.type: Easing.OutCubic }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 95 } }

    contentItem: ColumnLayout {
        spacing: 6
        RowLayout {
            id: heading
            Text {
                Layout.fillWidth: true; Layout.leftMargin: 12
                text: sheet.title; font.pixelSize: 19; font.bold: true
                color: "#19233f"; elide: Text.ElideRight
            }
            MobileButton { glyph: "close"; text: qsTrId("mobile.cancel"); onClicked: sheet.close() }
        }
        ListView {
            id: list
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            reuseItems: true
            cacheBuffer: Math.ceil(height / 2)
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}
            model: sheet.visible ? sheet.options : []
            delegate: AbstractButton {
                id: option
                required property var modelData
                width: list.width
                height: Math.max(52, contentItem.implicitHeight + 24)
                leftPadding: 12; rightPadding: 12
                readonly property bool selected: !!sheet.current && sheet.current === modelData.id
                enabled: !!modelData.id
                text: modelData.label
                Accessible.name: text
                Accessible.description: modelData.detail || ""
                Accessible.checked: selected
                background: Rectangle {
                    radius: 12
                    color: option.down ? "#e1e4fa" : option.selected ? "#f0efff" : "transparent"
                }
                contentItem: RowLayout {
                    spacing: 12
                    MobileIcon {
                        visible: !!option.modelData.glyph
                        name: option.modelData.glyph || ""; color: "#5149dd"
                    }
                    ColumnLayout {
                        spacing: 4
                        Text {
                            Layout.fillWidth: true
                            text: option.text; textFormat: Text.PlainText
                            color: option.modelData.danger ? "#b23833" : option.selected ? "#5149dd" : "#202a42"
                            font.pixelSize: 16; font.weight: Font.Medium; wrapMode: Text.Wrap
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: !!text
                            text: option.modelData.detail || ""; textFormat: Text.PlainText
                            color: "#576781"; font.pixelSize: 14; wrapMode: Text.Wrap; lineHeight: 1.18
                        }
                    }
                    MobileIcon { visible: option.selected; name: "check"; color: "#5149dd" }
                }
                onClicked: {
                    sheet.close()
                    sheet.chosen(modelData.id)
                }
            }
        }
    }
}
