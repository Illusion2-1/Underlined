pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: senses
    required property bool mobile
    property bool dirty: false
    signal reveal()
    Layout.fillWidth: true
    spacing: 8

    component SenseField: PanelControls.Field {
        id: input
        mobile: senses.mobile
        Layout.fillWidth: true; Layout.preferredWidth: 1
        implicitHeight: senses.mobile ? 52 : 38
        leftPadding: senses.mobile ? 12 : 0; rightPadding: leftPadding
        font.pixelSize: senses.mobile ? MobileStyle.body : DesktopStyle.field
        color: DesktopStyle.ink
        placeholderTextColor: MobileStyle.hint
        onTextEdited: senses.dirty = true
        onActiveFocusChanged: if (activeFocus) senses.reveal()
        Rectangle {
            visible: senses.mobile; anchors.fill: parent; z: -1
            radius: 12; color: MobileStyle.paper
            border.color: input.activeFocus ? MobileStyle.accent : MobileStyle.line
        }
    }

    component SenseAction: Loader {
        id: action
        property string text
        property bool danger
        signal clicked()
        sourceComponent: senses.mobile ? mobileButton : desktopButton
        Component {
            id: mobileButton
            Button {
                flat: true; implicitHeight: 44
                text: action.text; palette.windowText: action.danger ? MobileStyle.danger : MobileStyle.accent
                onClicked: action.clicked()
            }
        }
        Component {
            id: desktopButton
            PanelControls.Action {
                text: action.text; danger: action.danger
                onClicked: action.clicked()
            }
        }
    }

    function load(usage: var) {
        meaning.text = usage?.meaning || ""
        rows.clear()
        for (const item of usage?.alternatives || [])
            rows.append({meaning: item.meaning, translation: item.translation})
        dirty = false
    }
    function value(): var {
        const alternatives = []
        for (let i = 0; i < rows.count; ++i) {
            const item = rows.get(i)
            alternatives.push({meaning: item.meaning, translation: item.translation})
        }
        return {meaning: meaning.text, alternatives}
    }
    ListModel { id: rows }
    RowLayout {
        Text {
            Layout.fillWidth: true; text: qsTrId("glossary.meaning")
            color: MobileStyle.soft; font.pixelSize: senses.mobile ? 14 : DesktopStyle.small
        }
        SenseAction {
            objectName: "addSense"
            enabled: rows.count < 4
            text: qsTrId("glossary.addSense")
            onClicked: {
                rows.append({meaning: "", translation: ""})
                senses.dirty = true
            }
        }
    }
    SenseField {
        id: meaning
        objectName: "termMeaning"; maximumLength: 240
        placeholderText: qsTrId("glossary.meaningHint")
    }
    Repeater {
        model: rows
        delegate: ColumnLayout {
            id: row
            required property int index
            required property string meaning
            required property string translation
            Layout.fillWidth: true
            Rectangle { visible: senses.mobile; Layout.fillWidth: true; implicitHeight: 1; color: MobileStyle.line }
            SenseField {
                objectName: "senseMeaning-" + row.index
                maximumLength: 240; text: row.meaning
                placeholderText: qsTrId("glossary.otherMeaning")
                Component.onCompleted: if (!row.meaning) forceActiveFocus()
                onTextChanged: if (row.index >= 0 && text !== row.meaning) rows.setProperty(row.index, "meaning", text)
                onAccepted: rendering.forceActiveFocus()
            }
            RowLayout {
                SenseField {
                    id: rendering
                    objectName: "senseTranslation-" + row.index
                    maximumLength: 320; text: row.translation
                    placeholderText: qsTrId("glossary.otherTranslation")
                    onTextChanged: if (row.index >= 0 && text !== row.translation) rows.setProperty(row.index, "translation", text)
                }
                SenseAction {
                    objectName: "removeSense-" + row.index
                    danger: true
                    text: qsTrId("glossary.removeSense")
                    onClicked: { senses.dirty = true; rows.remove(row.index) }
                }
            }
        }
    }
}
