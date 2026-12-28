pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: result
    required property var answer
    property bool mobile: false
    property string fallback: ""
    property string lastDraft: ""
    readonly property int progressHeight: activity.height + (activity.height && body.text ? 8 : 0)
    implicitHeight: scroll.contentHeight + progressHeight

    function plainText() {
        return words.visible ? words.plainText() : body.text
    }

    // Appending text must not move the reader, even when they reached the old end.
    onAnswerChanged: {
        if (!lastDraft || !answer || answer.dictionary || answer.error || !answer.content.startsWith(lastDraft))
            scroll.contentY = 0
        lastDraft = answer?.preview ? answer.content : ""
    }

    Flickable {
        id: scroll
        objectName: "resultScroll"
        width: result.width
        height: Math.max(0, result.height - result.progressHeight)
        contentHeight: words.visible ? words.height : body.text ? body.height : 0
        clip: true; boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        DictionaryView {
            id: words
            width: body.width
            entries: result.answer?.entries || []
            visible: entries.length > 0
        }
        Text {
            id: body
            objectName: "resultText"
            visible: !words.visible
            width: scroll.width - (result.mobile ? 0 : 10)
            text: result.answer?.content ?? result.fallback
            textFormat: Text.PlainText; wrapMode: Text.Wrap
            font.pixelSize: result.mobile && !result.answer?.error ? 21 : 16
            lineHeight: result.mobile ? 1.28 : 1.35
            color: result.mobile && result.answer?.error ? "#ae412f" : "#19233f"
        }
    }
    Column {
        id: activity
        objectName: "resultProgress"
        width: result.width
        y: body.text ? scroll.height + 8 : 0
        spacing: 4
        Repeater {
            model: result.answer?.progress.length || 0
            delegate: Text {
                required property int index
                width: activity.width
                text: result.answer?.progress[index] || ""; textFormat: Text.PlainText
                color: "#69758a"; font.pixelSize: result.mobile ? 15 : 13
                elide: Text.ElideRight
            }
        }
    }
}
