pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: result
    required property resultModel answer
    property bool mobile: false
    property int readingSize: MobileStyle.reading
    readonly property bool scrolled: scroll.contentY > 0
    property string fallback: ""
    property bool hadDraft: false
    readonly property real deviceScale: body.deviceScale
    readonly property bool painted: !mobile && answer.active && !answer.dictionary && !answer.error
    readonly property int progressHeight: activity.height + (activity.height && answer.content ? 8 : 0)
    implicitHeight: scroll.contentHeight + progressHeight

    function plainText() {
        return answer.complete ? (answer.dictionary ? words.plainText() : answer.content) : ""
    }

    // Retain the reader's position across both appends and in-place edits.
    onAnswerChanged: {
        const translating = answer.active && !answer.dictionary && !answer.error
        if (!hadDraft || !translating || !answer.content) {
            scroll.cancelFlick()
            scroll.contentY = 0
        }
        if (!mobile) {
            const animate = translating && (answer.preview || answer.streamed)
            const text = translating ? answer.content : ""
            if (body.text !== text || (!animate && body.animating))
                body.display(text, animate)
        }
        hadDraft = answer.preview
    }

    Flickable {
        id: scroll
        objectName: "resultScroll"
        width: result.width
        height: Math.max(0, result.height - result.progressHeight)
        contentHeight: words.entries.length ? words.height : result.painted ? body.implicitHeight : message.implicitHeight
        clip: true; boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: PanelControls.Bar { mobile: result.mobile; interactive: !mobile }
        DictionaryView {
            id: words
            mobile: result.mobile
            width: body.width
            entries: result.answer.entries
            visible: entries.length > 0
        }
        TranslationText {
            id: body
            objectName: result.mobile ? "" : "resultText"
            // Desktop glyphs are already antialiased at device resolution.
            smooth: false
            visible: result.painted
            width: scroll.width - (result.mobile ? 0 : 10)
            height: result.painted ? scroll.height : 0
            y: result.painted ? scroll.contentY : 0
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            FrameAnimation {
                running: body.animating && body.visible
                onTriggered: body.advance()
            }
        }
        // Let the scene graph move cached glyphs with the flickable on Android.
        // A viewport-sized PaintedItem would rasterize and upload every scroll frame.
        Text {
            id: message
            objectName: result.mobile ? "resultText" : ""
            visible: !result.painted && !words.entries.length
            width: body.width
            text: {
                if (result.painted || words.entries.length)
                    return ""
                if (!result.answer.active)
                    return result.fallback
                if (result.mobile && result.answer.progress.length && !result.answer.content)
                    return qsTrId("status.translating")
                return result.answer.content
            }
            textFormat: Text.PlainText; wrapMode: Text.Wrap
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            font.pixelSize: !result.mobile ? DesktopStyle.title : result.answer.error ? MobileStyle.title : result.readingSize
            lineHeight: result.mobile ? 1.45 : 1.35
            color: !result.mobile ? DesktopStyle.ink : result.answer.error ? MobileStyle.danger
                 : result.answer.complete || result.answer.preview ? MobileStyle.ink : MobileStyle.hint
        }
    }
    Column {
        id: activity
        objectName: "resultProgress"
        width: result.width
        y: result.answer.content ? scroll.height + 8 : 0
        spacing: 4
        Repeater {
            // On mobile a progress bar leaves the reading area stable as tools change.
            model: result.mobile ? 0 : result.answer.progress.length
            delegate: Text {
                required property int index
                width: activity.width
                text: result.answer.progress[index] || ""; textFormat: Text.PlainText
                color: DesktopStyle.soft; font.pixelSize: 13
                elide: Text.ElideRight
            }
        }
    }
}
