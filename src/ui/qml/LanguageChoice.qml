pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

SettingsControls.Choice {
    id: choice
    searchable: true
    popup: Popup {
        id: menu
        y: choice.height + 4
        width: choice.width
        height: 306
        margins: 8
        padding: 8
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle { radius: 12; color: "white"; border.color: "#dfe4ef" }
        onOpened: {
            search.clear()
            list.currentIndex = choice.currentIndex
            list.positionViewAtIndex(list.currentIndex, ListView.Contain)
            search.forceActiveFocus()
        }
        function select(index: int) {
            if (index < 0 || index >= list.count)
                return
            const id = search.results[index].id
            menu.close()
            if (choice.currentValue !== id)
                choice.activated(choice.indexOfValue(id))
        }
        contentItem: ColumnLayout {
            spacing: 6
            LanguageSearch {
                id: search
                Layout.fillWidth: true
                options: choice.model
                onResultsChanged: list.currentIndex = 0
                onAccepted: menu.select(list.currentIndex)
                Keys.onDownPressed: list.incrementCurrentIndex()
                Keys.onUpPressed: list.decrementCurrentIndex()
            }
            ListView {
                id: list
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                model: search.results
                delegate: ItemDelegate {
                    id: option
                    required property var modelData
                    required property int index
                    width: list.width; height: 36
                    text: modelData.label
                    highlighted: ListView.isCurrentItem
                    contentItem: RowLayout {
                        Text {
                            Layout.fillWidth: true
                            text: option.text; elide: Text.ElideRight
                            font.pixelSize: 14; font.bold: option.modelData.id === choice.currentValue
                            color: font.bold ? MobileStyle.accent : MobileStyle.ink
                        }
                        Text {
                            visible: option.modelData.id !== "AUTO"
                            text: option.modelData.id
                            color: MobileStyle.soft; font.pixelSize: 11
                        }
                    }
                    background: Rectangle {
                        radius: 6
                        color: option.highlighted ? "#eeedff" : option.hovered ? "#f4f5f9" : "transparent"
                    }
                    onClicked: menu.select(index)
                }
                Label {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    text: qsTrId("language.empty")
                    color: MobileStyle.soft
                }
            }
        }
    }
}
