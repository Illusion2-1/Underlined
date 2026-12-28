pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: result
    required property var answer
    property bool mobile: false
    property string fallback: ""
    property bool hadDraft: false
    readonly property int progressHeight: activity.height + (activity.height && body.text ? 8 : 0)
    implicitHeight: scroll.contentHeight + progressHeight

    function plainText() {
        return words.visible ? words.plainText() : body.text
    }

    // Retain the reader's position across both appends and in-place edits.
    onAnswerChanged: {
        const translating = !!answer && !answer.dictionary && !answer.error
        const animate = translating && (answer.preview || answer.streamed)
        if (!hadDraft || !translating || !answer.content)
            scroll.contentY = 0
        const text = translating ? answer.content : ""
        if (body.text !== text || (!animate && body.animating))
            body.display(text, animate)
        hadDraft = !!answer?.preview
    }

    Flickable {
        id: scroll
        objectName: "resultScroll"
        width: result.width
        height: Math.max(0, result.height - result.progressHeight)
        contentHeight: words.visible ? words.height : message.visible ? message.height : body.implicitHeight
        clip: true; boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        DictionaryView {
            id: words
            width: body.width
            entries: result.answer?.entries || []
            visible: entries.length > 0
        }
        TranslationText {
            id: body
            objectName: "resultText"
            mobile: result.mobile
            visible: !words.visible && !message.visible
            width: scroll.width - (result.mobile ? 0 : 10)
            height: scroll.height
            y: scroll.contentY
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            FrameAnimation {
                running: body.animating && body.visible
                onTriggered: body.advance()
            }
        }
        Text {
            id: message
            visible: !result.answer || !!result.answer.error || (result.answer.dictionary && !words.visible)
            width: body.width
            text: visible ? (result.answer?.content ?? result.fallback) : ""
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
