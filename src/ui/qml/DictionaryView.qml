pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Column {
    id: root
    objectName: "dictionaryView"
    property var entries: []
    property bool mobile: false
    spacing: 20

    function plainText() {
        return entries.map(entry => {
            const lines = [[entry.term, entry.pronunciation].filter(Boolean).join("  ")]
            entry.senses.forEach((sense, i) => {
                lines.push([String(i + 1) + ".", sense.partOfSpeech, sense.definition].filter(Boolean).join(" "))
                if (sense.example) lines.push(sense.example)
                if (sense.exampleTranslation) lines.push(sense.exampleTranslation)
            })
            if (entry.collocations.length) lines.push(entry.collocations.join(" · "))
            return lines.join("\n")
        }).join("\n\n")
    }

    component Line: Text {
        width: parent.width
        visible: text.length > 0
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: "#19233f"
        font.pixelSize: 15
        lineHeight: 1.23
    }

    Repeater {
        model: root.entries
        delegate: Column {
            id: entry
            required property var modelData
            width: root.width
            spacing: 8

            Line {
                text: entry.modelData.term
                font.pixelSize: root.mobile ? MobileStyle.reading : 21
                color: root.mobile ? MobileStyle.ink : "#19233f"
                font.bold: true
            }
            Line {
                text: entry.modelData.pronunciation
                font.pixelSize: root.mobile ? MobileStyle.body : 14
                color: root.mobile ? MobileStyle.soft : "#68738a"
            }
            Repeater {
                model: root.mobile ? entry.modelData.senses : []
                delegate: ColumnLayout {
                    id: meaning
                    required property var modelData
                    required property int index
                    width: entry.width
                    spacing: 4
                    RowLayout {
                        Layout.fillWidth: true; Layout.topMargin: 12
                        spacing: 0
                        Text {
                            Layout.preferredWidth: 28; Layout.alignment: Qt.AlignBaseline
                            text: (meaning.index + 1) + "."; color: MobileStyle.soft; font.pixelSize: MobileStyle.body
                        }
                        Text {
                            Layout.fillWidth: true; Layout.alignment: Qt.AlignBaseline
                            text: meaning.modelData.definition; textFormat: Text.PlainText; wrapMode: Text.Wrap
                            color: MobileStyle.ink; font.pixelSize: MobileStyle.title
                        }
                        Text {
                            Layout.leftMargin: 8; Layout.alignment: Qt.AlignBaseline
                            text: meaning.modelData.partOfSpeech; textFormat: Text.PlainText
                            color: MobileStyle.soft; font.pixelSize: MobileStyle.body
                        }
                    }
                    Text {
                        visible: !!text; Layout.fillWidth: true; Layout.leftMargin: 28
                        text: meaning.modelData.example; textFormat: Text.PlainText; wrapMode: Text.Wrap
                        color: MobileStyle.soft; font.pixelSize: MobileStyle.body
                    }
                    Text {
                        visible: !!text; Layout.fillWidth: true; Layout.leftMargin: 28
                        text: meaning.modelData.exampleTranslation; textFormat: Text.PlainText; wrapMode: Text.Wrap
                        color: MobileStyle.hint; font.pixelSize: MobileStyle.body
                    }
                }
            }
            Repeater {
                model: root.mobile ? [] : entry.modelData.senses
                delegate: Column {
                    id: sense
                    required property var modelData
                    required property int index
                    width: entry.width
                    spacing: 4
                    Line {
                        text: (sense.index + 1) + ".  " + sense.modelData.partOfSpeech
                        font.weight: Font.DemiBold
                        font.pixelSize: 13
                        color: "#5149dd"
                    }
                    Line { text: sense.modelData.definition }
                    Line { text: sense.modelData.example; color: "#445575"; font.pixelSize: 14 }
                    Line { text: sense.modelData.exampleTranslation; color: "#68738a"; font.pixelSize: 14 }
                }
            }
            Item {
                visible: root.mobile && entry.modelData.collocations.length > 0
                width: entry.width; height: 13
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: MobileStyle.line }
            }
            Line {
                text: entry.modelData.collocations.join("  ·  ")
                color: root.mobile ? MobileStyle.soft : "#107966"
                font.pixelSize: root.mobile ? MobileStyle.body : 14
            }
        }
    }
}
