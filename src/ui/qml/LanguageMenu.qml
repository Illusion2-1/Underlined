pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

PanelControls.Hanging {
    required property ComboBox field
    property bool modelSearch: false
    id: menu
    x: field.leftPadding - padding
    y: (field.height + field.contentItem.height) / 2 - 2
    width: Math.min(field.Window.width - 16, Math.max(300, field.availableWidth + padding * 2))
    height: 306
    onOpened: {
        search.clear()
        list.currentIndex = menu.field.currentIndex
        list.positionViewAtIndex(list.currentIndex, ListView.Contain)
        search.forceActiveFocus()
    }
    function select(index: int) {
        if (index < 0 || index >= list.count)
            return
        const id = search.results[index].id
        menu.close()
        if (menu.field.currentValue !== id)
            menu.field.activated(menu.field.indexOfValue(id))
    }
    contentItem: ColumnLayout {
        spacing: 6
        LanguageSearch {
            id: search
            Layout.fillWidth: true
            options: menu.field.model
            placeholderText: menu.modelSearch ? qsTrId("models.search") : qsTrId("language.search")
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
            ScrollBar.vertical: PanelControls.Bar {}
            model: search.results
            delegate: PanelControls.Option {
                required property var modelData
                required property int index
                width: list.width; height: 36
                text: modelData.label
                code: menu.modelSearch || modelData.id === "AUTO" ? "" : modelData.id
                highlighted: ListView.isCurrentItem
                selected: modelData.id === menu.field.currentValue
                onClicked: menu.select(index)
            }
            Label {
                anchors.centerIn: parent
                visible: list.count === 0
                text: menu.modelSearch ? qsTrId("models.empty") : qsTrId("language.empty")
                color: MobileStyle.soft
            }
        }
    }
}
