pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: result
    required property Controller controller
    required property var answer
    required property string original
    required property bool imageInput
    required property bool external
    signal edit()
    signal done()
    readonly property bool dictionary: !!answer?.dictionary
    readonly property bool complete: !!answer && !answer.error && !answer.preview
                                     && controller.status === qsTrId("status.done")
    onAnswerChanged: {
        copied.stop()
        if (!answer?.preview)
            scroll.contentY = 0
    }

    Rectangle {
        id: card
        width: result.width
        height: Math.max(0, Math.min(result.height - 60, content.implicitHeight + 24))
        radius: 20; color: "white"; border.color: "#e0e5f0"
        ColumnLayout {
            id: content
            anchors { fill: parent; margins: 12 }
            spacing: 6
            RowLayout {
                visible: !!result.original && result.height > 320
                Layout.leftMargin: 6
                Text {
                    Layout.fillWidth: true
                    text: result.original; textFormat: Text.PlainText
                    maximumLineCount: 3; elide: Text.ElideRight; wrapMode: Text.Wrap
                    color: "#596781"; font.pixelSize: 16; lineHeight: 1.18
                }
                MobileButton {
                    visible: !result.imageInput
                    glyph: "edit"; text: qsTrId("mobile.edit")
                    onClicked: result.edit()
                }
            }
            Rectangle {
                visible: !!result.original && result.height > 320
                Layout.fillWidth: true; implicitHeight: 1; color: "#e7ebf3"
            }
            RowLayout {
                spacing: 2
                Layout.minimumHeight: 48
                Text {
                    visible: !result.answer?.switchable
                    Layout.leftMargin: 6
                    text: result.answer?.error ? qsTrId("result.error") : qsTrId("result.translation")
                    color: result.answer?.error ? "#ae412f" : "#5149dd"
                    font.pixelSize: 15; font.weight: Font.DemiBold
                }
                MobileButton {
                    visible: !!result.answer?.switchable
                    glyph: result.width < 350 ? "" : "translate"; iconSize: 18; labeled: true
                    leftPadding: result.width < 350 ? 5 : 10
                    text: qsTrId("result.translation"); checked: !result.dictionary
                    onClicked: if (result.dictionary) result.controller.toggle()
                }
                MobileButton {
                    visible: !!result.answer?.switchable
                    glyph: result.width < 350 ? "" : "book"; iconSize: 18; labeled: true
                    leftPadding: result.width < 350 ? 5 : 10
                    text: qsTrId("settings.definition"); checked: result.dictionary
                    onClicked: if (!result.dictionary) result.controller.toggle()
                }
                Item { Layout.fillWidth: true }
                MobileButton {
                    visible: !!result.answer?.retryable
                    glyph: "retry"; text: qsTrId("result.retry")
                    onClicked: result.controller.retry()
                }
                MobileButton {
                    visible: result.complete
                    glyph: copied.running ? "check" : "copy"
                    ink: copied.running ? "#117665" : "#43516c"
                    text: copied.running ? qsTrId("mobile.copied") : qsTrId("result.copy")
                    onClicked: {
                        result.controller.copy(words.visible ? words.plainText() : body.text)
                        copied.restart()
                    }
                    Timer { id: copied; interval: 1600 }
                }
            }
            ProgressBar {
                visible: !result.complete && !result.answer?.error
                Layout.fillWidth: true
                implicitHeight: 3; indeterminate: visible
                palette.highlight: "#5149dd"; palette.dark: "#5149dd"
            }
            Flickable {
                id: scroll
                Layout.fillWidth: true; Layout.fillHeight: true
                Layout.leftMargin: 6; Layout.rightMargin: 6; Layout.bottomMargin: 8
                implicitHeight: contentHeight + 4
                contentHeight: words.visible ? words.height : body.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                Text {
                    id: body
                    visible: !words.visible
                    width: scroll.width
                    text: result.answer?.content || result.controller.status
                    textFormat: Text.PlainText; wrapMode: Text.Wrap
                    font.pixelSize: result.answer?.error ? 16 : 21; lineHeight: 1.28
                    color: result.answer?.error ? "#ae412f" : "#19233f"
                }
                DictionaryView {
                    id: words
                    width: scroll.width
                    entries: result.answer?.entries || []
                    visible: entries.length > 0
                }
            }
        }
    }
    RowLayout {
        width: result.width
        y: card.height + 12
        spacing: 10
        MobileButton {
            visible: result.imageInput || result.height <= 320
            glyph: result.imageInput ? "crop" : "edit"
            text: result.imageInput ? qsTrId("mobile.reselect") : qsTrId("mobile.edit")
            raised: true; labeled: result.width >= 340
            onClicked: result.edit()
        }
        MobileButton {
            Layout.fillWidth: true
            glyph: result.external ? "return" : "check"
            text: result.external ? qsTrId("mobile.return") : qsTrId("mobile.close")
            labeled: true; primary: true
            onClicked: result.done()
        }
    }
}
