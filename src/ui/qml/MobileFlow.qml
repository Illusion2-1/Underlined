pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

// The image token survives a return to the crop page. Session owns the
// lifetime of each individual OCR or image request on that page.
QtObject {
    id: flow
    required property Controller controller
    required property var mobile
    required property TextArea editor
    required property ImageSelection selection
    required property bool busy
    required property bool ready
    property bool settingsOpen: false
    property bool external: false
    property int imageToken: 0
    property bool pending: false
    property bool processing: false
    property bool direct: false
    property string problem: ""
    property string recognized: ""
    readonly property bool showing: processing || controller.result.active
    readonly property bool canGoBack: settingsOpen || showing || imageToken !== 0 || external || pending
    signal receiving()

    function submit() {
        if (busy || !pending || settingsOpen)
            return
        pending = false
        if (ready)
            mobile.translate(editor.text)
    }
    onBusyChanged: if (!busy) Qt.callLater(submit)

    function translate() {
        problem = ""
        pending = true
        submit()
    }

    function process(sendImage: bool) {
        problem = ""
        direct = sendImage
        mobile.crop(imageToken, selection.area, direct)
        processing = !controller.result.active
    }

    function dismiss() {
        pending = false
        controller.dismiss()
        problem = ""
    }

    function clearInput() {
        dismiss()
        if (!imageToken || external)
            editor.clear()
        selection.source = ""
        imageToken = 0
        mobile.clearImage()
        if (external) {
            external = false
            mobile.returnToSource()
        }
    }

    function openSettings() {
        pending = false
        settingsOpen = true
    }

    function back() {
        if (showing && (imageToken || !external))
            dismiss()
        else
            clearInput()
    }

    readonly property Connections inputEvents: Connections {
        target: flow.mobile
        function onReceived(text, token, url, external) {
            flow.receiving()
            flow.dismiss()
            flow.settingsOpen = false
            flow.external = external
            flow.imageToken = token
            flow.selection.reset()
            flow.selection.source = url
            if (!token || external)
                flow.editor.text = text
            if (!token)
                flow.translate()
        }
        function onRecognized(text) { flow.recognized = text }
        function onProblem(message) {
            flow.dismiss()
            flow.imageToken = 0
            flow.selection.source = ""
            flow.problem = message
        }
    }
    readonly property Connections sessionEvents: Connections {
        target: flow.controller
        function onHidden() {
            flow.processing = false
            flow.recognized = ""
        }
        function onResultChanged() { flow.processing = false }
        function onSaveFinished(message) {
            if (!flow.settingsOpen)
                flow.problem = message
        }
    }
}
