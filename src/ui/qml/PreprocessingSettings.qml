pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property Controller controller
    required property bool mobile
    signal reveal(Item field)
    readonly property bool dirty: script.text !== controller.preprocessingScript
    readonly property var preview: visible ? controller.previewPreprocessing(script.text, sample.text) : ({})
    readonly property string error: preview.error || saveError
    readonly property bool canSave: dirty && !preview.error && !controller.keyringBusy
    property string saveError: ""
    property bool saved: false
    spacing: 12

    function reset() {
        script.text = controller.preprocessingScript
        saveError = ""
        saved = false
    }
    function save(): bool {
        saveError = controller.setPreprocessingScript(script.text)
        saved = !saveError
        return saved
    }

    component Caption: Text {
        color: DesktopStyle.ink
        font.pixelSize: DesktopStyle.field; font.weight: Font.DemiBold
    }
    component Note: Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap; textFormat: Text.PlainText
        color: DesktopStyle.soft; font.pixelSize: DesktopStyle.body
    }
    component Editor: ScrollView {
        id: box
        required property string label
        property alias field: input
        Layout.fillWidth: true; Layout.fillHeight: true
        Layout.preferredWidth: 1; Layout.preferredHeight: 126
        Layout.minimumHeight: 84
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ScrollBar.vertical: PanelControls.Bar {
            anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        }
        background: Rectangle {
            color: input.readOnly ? DesktopStyle.wash : DesktopStyle.paper
            border.color: input.activeFocus ? DesktopStyle.line : DesktopStyle.rule
        }
        TextArea {
            id: input
            Accessible.name: box.label
            textFormat: TextEdit.PlainText; wrapMode: TextEdit.Wrap; selectByMouse: true
            padding: 12; rightPadding: 18
            font.pixelSize: panel.mobile ? MobileStyle.body : DesktopStyle.field
            color: DesktopStyle.ink; placeholderTextColor: DesktopStyle.hint
            selectionColor: DesktopStyle.mark; selectedTextColor: DesktopStyle.ink
            background: null
            onActiveFocusChanged: if (activeFocus && panel.mobile) Qt.callLater(panel.reveal, box)
        }
    }

    GridLayout {
        Layout.fillWidth: true; Layout.fillHeight: true
        Layout.margins: panel.mobile ? MobileStyle.gutter : 0
        columns: panel.mobile ? 1 : 2
        columnSpacing: 24; rowSpacing: 18
        ColumnLayout {
            id: scriptColumn
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
            spacing: 8
            RowLayout {
                id: scriptActions
                spacing: panel.mobile ? 18 : 14
                Caption { id: scriptTitle; text: qsTrId("preprocess.rules") }
                Item { Layout.fillWidth: true }
                PanelControls.Action {
                    objectName: "preprocessingExample"
                    visible: !panel.script.length
                    text: qsTrId("preprocess.example")
                    onClicked: panel.script.text = "dehyphenate\njoin\nsqueeze"
                }
                PanelControls.Action {
                    visible: !!panel.script.length
                    text: qsTrId("preprocess.clear")
                    onClicked: panel.script.clear()
                }
                PanelControls.Action {
                    visible: panel.dirty
                    text: qsTrId("preprocess.reset")
                    onClicked: panel.reset()
                }
            }
            Editor {
                id: ruleEditor
                label: scriptTitle.text
                field.objectName: "preprocessingScript"
                field.text: panel.controller.preprocessingScript
                field.placeholderText: qsTrId("preprocess.placeholder")
                field.font.family: "monospace"
                field.inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                field.onTextChanged: {
                    panel.saveError = ""
                    panel.saved = false
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: panel.mobile ? 0 : scriptActions.implicitHeight + scriptColumn.spacing
            spacing: 12
            Rectangle {
                Layout.fillHeight: true
                implicitWidth: 3; color: DesktopStyle.rule
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Note { text: qsTrId("preprocess.guide"); font.weight: Font.DemiBold }
                Note { text: qsTrId("preprocess.instructions") }
                Note { text: qsTrId("preprocess.join") }
                Note { text: qsTrId("preprocess.cleanup") }
                Note { text: qsTrId("preprocess.replace") }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
            spacing: 10
            Caption { id: inputTitle; text: qsTrId("preprocess.sample") }
            Editor {
                id: sampleEditor
                label: inputTitle.text
                field.objectName: "preprocessingSample"
                field.text: "An inter-\nnational  team\narrived.\n\nNext paragraph."
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
            spacing: 10
            Caption { id: outputTitle; text: qsTrId("preprocess.preview") }
            Editor {
                label: outputTitle.text
                field.objectName: "preprocessingOutput"
                field.readOnly: true
                field.text: panel.preview.text || ""
                field.placeholderText: panel.preview.warning || ""
                field.placeholderTextColor: DesktopStyle.danger
            }
        }
    }
    Rectangle {
        visible: !panel.mobile
        Layout.fillWidth: true; implicitHeight: 1; color: DesktopStyle.rule
    }
    RowLayout {
        visible: !panel.mobile
        Note {
            text: panel.error || (panel.saved ? qsTrId("preprocess.saved") : qsTrId("preprocess.hint"))
            color: panel.error ? DesktopStyle.danger : panel.saved ? DesktopStyle.done : DesktopStyle.soft
        }
        PanelControls.Action {
            objectName: "savePreprocessing"
            text: qsTrId("settings.save"); primary: true; enabled: panel.canSave
            onClicked: panel.save()
        }
    }
    readonly property TextArea script: ruleEditor.field
    readonly property TextArea sample: sampleEditor.field
}
