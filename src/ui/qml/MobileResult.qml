pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: result
    required property Controller controller
    required property resultModel answer
    required property string original
    required property string processingLabel
    required property int gutter
    required property bool compact
    required property bool image
    signal adjust()
    signal collect(string source, string translation)
    onAnswerChanged: copied.stop()
    spacing: 0

    MobilePaper {
        Layout.fillWidth: true; Layout.fillHeight: true
        ColumnLayout {
            anchors { fill: parent; leftMargin: result.gutter; rightMargin: result.gutter; topMargin: 16 }
            spacing: 0
            Text {
                id: original
                visible: !!result.original && result.height > 320 && !(result.answer.dictionary && result.answer.entries.length)
                Layout.fillWidth: true
                text: result.original; textFormat: Text.PlainText
                maximumLineCount: 3; elide: Text.ElideRight; wrapMode: Text.Wrap
                color: MobileStyle.soft; font.pixelSize: MobileStyle.body; lineHeight: 1.45
                property var lines: []
                function commit() { marks.model = lines }
                onTextChanged: marks.model = []
                onWidthChanged: marks.model = []
                onLineLaidOut: line => {
                    if (!line.number)
                        lines = []
                    if (line.number < maximumLineCount) {
                        lines[line.number] = { x: line.x, y: line.y, width: line.implicitWidth }
                        Qt.callLater(commit)
                    }
                }
                FontMetrics { id: metrics; font: original.font }
                Repeater {
                    id: marks
                    delegate: Rectangle {
                        required property var modelData
                        z: -1
                        x: modelData.x; y: modelData.y + metrics.ascent + 4
                        width: Math.min(original.width - x, modelData.width)
                        height: 4; radius: 2; color: MobileStyle.mark
                    }
                }
                TapHandler { enabled: !result.image; onTapped: result.adjust() }
            }
            Item {
                id: seam
                Layout.fillWidth: true; implicitHeight: 3
                Layout.topMargin: original.visible ? 20 : 0; Layout.bottomMargin: 16
                clip: true
                Rectangle {
                    visible: !comet.visible && output.scrolled
                    width: seam.width; height: 1; color: MobileStyle.line
                }
                Rectangle {
                    id: comet
                    visible: !result.answer.complete && !result.answer.error
                    width: seam.width * 0.36; height: 3; radius: 1.5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "transparent" }
                        GradientStop { position: 0.65; color: MobileStyle.mark }
                        GradientStop { position: 1; color: MobileStyle.accent }
                    }
                    NumberAnimation on x {
                        running: comet.visible
                        from: -comet.width; to: seam.width
                        duration: 1200; loops: Animation.Infinite; easing.type: Easing.InOutQuad
                    }
                }
            }
            ResultBody {
                id: output
                answer: result.answer
                mobile: true
                readingSize: !result.original || result.original.length > 160 ? MobileStyle.readingLong : MobileStyle.reading
                fallback: result.processingLabel
                Layout.fillWidth: true; Layout.fillHeight: true
                Layout.preferredHeight: 1; Layout.bottomMargin: 12
            }
        }
    }

    component Tab: AbstractButton {
        id: tab
        visible: result.answer.switchable
        implicitHeight: 48; implicitWidth: contentItem.implicitWidth + horizontalPadding * 2
        horizontalPadding: result.width < 350 ? 6 : 12
        Layout.fillWidth: true; Layout.maximumWidth: implicitWidth
        contentItem: Text {
            id: label
            text: tab.text; color: tab.checked ? MobileStyle.ink : MobileStyle.soft
            font.pixelSize: MobileStyle.body; font.weight: tab.checked ? Font.DemiBold : Font.Normal
            fontSizeMode: Text.HorizontalFit; minimumPixelSize: 14; elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            Rectangle {
                visible: tab.checked
                y: label.baselineOffset + 5; anchors.horizontalCenter: parent.horizontalCenter
                width: label.contentWidth; height: 3; radius: 1.5; color: MobileStyle.mark
            }
        }
        onClicked: if (!checked) result.controller.toggle()
    }
    RowLayout {
        Layout.fillWidth: true; Layout.preferredHeight: result.compact ? 56 : 72
        Layout.leftMargin: result.gutter - 12; Layout.rightMargin: result.gutter - 8
        spacing: 0
        MobileButton {
            objectName: "adjustInput"
            glyph: result.image ? "crop" : "edit"
            text: result.image ? qsTrId("mobile.adjust") : qsTrId("mobile.edit")
            onClicked: result.adjust()
        }
        Tab { text: qsTrId("result.translation"); checked: !result.answer.dictionary }
        Tab { text: qsTrId("settings.definition"); checked: result.answer.dictionary }
        Item { Layout.fillWidth: true }
        MobileButton {
            objectName: "retry"
            visible: result.answer.retryable
            glyph: "retry"; text: qsTrId("result.retry")
            primary: true; labeled: !result.answer.switchable || result.width >= 400
            onClicked: result.controller.retry()
        }
        MobileButton {
            objectName: "collectTerm"
            visible: result.answer.complete && !!result.original.trim()
            glyph: "book"; text: qsTrId("mobile.collect")
            onClicked: result.collect(result.original.trim(), result.answer.dictionary ? "" : result.answer.content.trim())
        }
        MobileButton {
            objectName: "copyResult"
            visible: result.answer.complete
            tonal: true
            glyph: copied.running ? "check" : "copy"
            ink: copied.running ? MobileStyle.done : MobileStyle.ink
            text: copied.running ? qsTrId("mobile.copied") : qsTrId("result.copy")
            onClicked: {
                result.controller.copy(output.plainText())
                copied.restart()
            }
            Timer { id: copied; interval: 1600 }
        }
    }
}
