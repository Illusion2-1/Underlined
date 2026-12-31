pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

PanelControls.Field {
    id: search
    required property var options
    objectName: "languageSearch"
    placeholderText: qsTrId("language.search")
    Accessible.name: placeholderText
    implicitHeight: mobile ? 46 : 36
    leftPadding: mobile ? 12 : 0
    rightPadding: clearButton.visible ? clearButton.width : leftPadding
    font.pixelSize: mobile ? MobileStyle.body : DesktopStyle.field
    color: MobileStyle.ink
    placeholderTextColor: MobileStyle.hint
    Rectangle {
        visible: search.mobile; anchors.fill: parent; z: -1
        radius: 14; color: MobileStyle.ground
        border.color: search.activeFocus ? MobileStyle.accent : MobileStyle.line
    }
    ToolButton {
        id: clearButton
        anchors.right: parent.right
        width: parent.height; height: width
        visible: search.length > 0
        text: "\u00d7"
        font.pixelSize: 20
        background: Rectangle {
            radius: search.mobile ? width / 2 : 0
            color: clearButton.down || clearButton.visualFocus ? MobileStyle.pressed : "transparent"
        }
        Accessible.name: qsTrId("mobile.clear")
        onClicked: {
            search.clear()
            search.forceActiveFocus()
        }
    }

    function normalized(value: string): string {
        return value.toLowerCase().normalize("NFD").replace(/[\u0300-\u036f\s_-]/g, "")
    }
    function rank(item: var, query: string): int {
        let best = 4
        for (const value of [item.id, item.label, ...(item.aliases || [])]) {
            const name = normalized(value)
            if (name === query)
                return 0
            const start = name.indexOf(query)
            if (start >= 0) {
                best = Math.min(best, start === 0 ? 1 : 2)
            } else if (best > 3) {
                let index = 0
                for (const ch of name) {
                    if (ch === query[index] && ++index === query.length) {
                        best = 3
                        break
                    }
                }
            }
        }
        return best
    }
    readonly property var results: {
        const query = normalized(text)
        if (!query)
            return options
        return options.map(item => ({item, score: rank(item, query)}))
            .filter(hit => hit.score < 4).sort((a, b) => a.score - b.score).map(hit => hit.item)
    }
}
