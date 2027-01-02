pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: sheet
    property string title
    property var options: []
    property bool modelSearch: false
    property bool searchable: modelSearch
    property string current
    property real shift: 1
    property real drag: 0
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

    parent: Overlay.overlay
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    width: Math.min(640, parent.width)
    height: Math.min(parent.height * 0.8, heading.implicitHeight + bottomPadding +
                     (searchable ? search.implicitHeight + 8 + Math.min(options.length, 8) * 56 : list.contentHeight))
    x: (parent.width - width) / 2
    y: parent.height - height * (1 - shift) + drag
    padding: 0
    bottomPadding: {
        const content = ApplicationWindow.contentItem
        return 8 + (content ? Math.max(0, parent.height - content.y - content.height) : 0)
    }
    background: Item {
        clip: true
        Rectangle {
            width: parent.width; height: parent.height + radius
            radius: MobileStyle.radius; color: MobileStyle.paper
        }
    }
    Overlay.modal: Rectangle {
        color: Qt.alpha(MobileStyle.canvas, 0.4)
        Behavior on opacity { NumberAnimation { duration: 160 } }
    }
    onAboutToShow: {
        spring.stop()
        drag = 0
        search.clear()
    }
    onAboutToHide: if (search.activeFocus) InputMethod.hide()
    enter: Transition {
        NumberAnimation { target: sheet; property: "shift"; to: 0; duration: 240; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { target: sheet; property: "shift"; to: 1; duration: 160; easing.type: Easing.InCubic }
    }
    NumberAnimation {
        id: spring
        target: sheet; property: "drag"; to: 0; duration: 180; easing.type: Easing.OutCubic
    }

    contentItem: ColumnLayout {
        spacing: 0
        Item {
            id: heading
            Layout.fillWidth: true
            implicitHeight: titleLabel.height + 14
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 10
                implicitWidth: 32; implicitHeight: 4; radius: 2; color: Qt.darker(MobileStyle.line, 1.12)
            }
            Text {
                id: titleLabel
                width: parent.width; y: 14
                leftPadding: 24; rightPadding: 24; topPadding: 16; bottomPadding: 12
                text: sheet.title; font.pixelSize: MobileStyle.title; font.weight: Font.DemiBold
                textFormat: Text.PlainText; color: MobileStyle.ink; wrapMode: Text.Wrap
            }
            MouseArea {
                anchors.fill: parent
                property real start
                property double started
                onPressed: event => {
                    spring.stop()
                    start = mapToItem(sheet.parent, event.x, event.y).y - sheet.drag
                    started = Date.now()
                }
                onPositionChanged: event => {
                    sheet.drag = Math.max(0, mapToItem(sheet.parent, event.x, event.y).y - start)
                }
                onReleased: {
                    if (sheet.drag > 80 || (sheet.drag > 36 && sheet.drag > Date.now() - started))
                        sheet.close()
                    else
                        spring.restart()
                }
                onCanceled: spring.restart()
            }
        }
        LanguageSearch {
            id: search
            visible: sheet.searchable
            mobile: true
            Layout.fillWidth: true; Layout.leftMargin: 20; Layout.rightMargin: 20; Layout.bottomMargin: 8
            options: sheet.searchable ? sheet.options : []
            placeholderText: sheet.modelSearch ? qsTrId("models.search") : qsTrId("language.search")
            onTextChanged: list.positionViewAtBeginning()
            onAccepted: {
                if (results.length) {
                    const id = results[0].id
                    sheet.close()
                    sheet.chosen(id)
                }
            }
        }
        ListView {
            id: list
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            reuseItems: true
            cacheBuffer: Math.ceil(height / 2)
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}
            model: !sheet.visible ? [] : sheet.searchable ? search.results : sheet.options
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                topPadding: 16
                visible: sheet.searchable && list.count === 0
                text: sheet.modelSearch ? qsTrId("models.empty") : qsTrId("language.empty")
                color: MobileStyle.soft; font.pixelSize: MobileStyle.body
            }
            delegate: AbstractButton {
                id: option
                required property var modelData
                width: list.width
                height: Math.max(56, contentItem.implicitHeight + 24)
                horizontalPadding: 24
                readonly property bool selected: !!sheet.current && sheet.current === modelData.id
                enabled: !!modelData.id
                text: modelData.label
                Accessible.name: text
                Accessible.checked: selected
                background: Rectangle {
                    color: option.down || option.visualFocus ? MobileStyle.pressed : "transparent"
                }
                contentItem: RowLayout {
                    spacing: 12
                    MobileIcon {
                        visible: !!option.modelData.glyph
                        name: option.modelData.glyph || ""; color: option.modelData.danger ? MobileStyle.danger : MobileStyle.ink
                    }
                    Text {
                        Layout.fillWidth: true
                        text: option.text; textFormat: Text.PlainText
                        color: option.modelData.danger ? MobileStyle.danger : MobileStyle.ink
                        font.pixelSize: MobileStyle.body; font.weight: option.selected ? Font.DemiBold : Font.Normal
                        wrapMode: Text.Wrap
                    }
                    Text {
                        visible: sheet.searchable && !sheet.modelSearch && option.modelData.id !== "AUTO"
                        text: option.modelData.id || ""; font.pixelSize: 13; color: MobileStyle.soft
                    }
                    MobileIcon { visible: option.selected; name: "check"; color: MobileStyle.accent }
                }
                onClicked: {
                    sheet.close()
                    sheet.chosen(modelData.id)
                }
            }
        }
    }
}
