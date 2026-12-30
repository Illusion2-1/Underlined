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

    component SenseField: TextField {
        id: input
        Layout.fillWidth: true; Layout.preferredWidth: 1
        implicitHeight: senses.mobile ? 52 : 38
        leftPadding: 12; rightPadding: 12
        font.pixelSize: senses.mobile ? MobileStyle.body : 14
        color: senses.mobile ? MobileStyle.ink : "#202a42"
        placeholderTextColor: MobileStyle.hint
        onTextEdited: senses.dirty = true
        onActiveFocusChanged: if (activeFocus) senses.reveal()
        background: Rectangle {
            radius: senses.mobile ? 12 : 9
            color: senses.mobile ? MobileStyle.paper : "#f9fafe"
            border.color: input.activeFocus ? MobileStyle.accent : MobileStyle.line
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
            color: MobileStyle.soft; font.pixelSize: senses.mobile ? 14 : 13
        }
        Button {
            objectName: "addSense"
            flat: true; enabled: rows.count < 4
            implicitHeight: senses.mobile ? 44 : 30
            text: qsTrId("glossary.addSense"); palette.windowText: MobileStyle.accent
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
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: MobileStyle.line }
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
                Button {
                    flat: true; implicitHeight: senses.mobile ? 44 : 36
                    objectName: "removeSense-" + row.index
                    text: qsTrId("glossary.removeSense"); palette.windowText: MobileStyle.danger
                    onClicked: { senses.dirty = true; rows.remove(row.index) }
                }
            }
        }
    }
}
