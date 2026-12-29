pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: editor
    required property HistoryView view
    readonly property var config: view.config
    property string eviction: config.eviction
    readonly property int count: limit.acceptableInput ? Number(limit.text) : -1
    readonly property bool dirty: count !== config.limit || eviction !== config.eviction
                                  || allow.checked !== config.allowModel
    signal done()
    spacing: 0

    function cancel() {
        if (actions.visible)
            actions.close()
        else if (dirty)
            actions.show(qsTrId("mobile.unsaved"), [
                {id: "keep", label: qsTrId("mobile.keep"), glyph: "edit"},
                {id: "discard", label: qsTrId("mobile.discard"), danger: true, glyph: "close"}
            ], "")
        else
            done()
    }
    function save() {
        view.failed = !view.controller.setHistory(count, eviction, count > 0 && allow.checked)
        if (!view.failed)
            done()
    }
    RowLayout {
        Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8
        Layout.preferredHeight: 56; spacing: 0
        MobileButton {
            glyph: "back"; text: qsTrId("mobile.back")
            onClicked: { InputMethod.hide(); editor.cancel() }
        }
        Text {
            Layout.fillWidth: true
            text: qsTrId("history.settings"); color: MobileStyle.ink
            font.pixelSize: MobileStyle.title; font.weight: Font.DemiBold; elide: Text.ElideRight
        }
        MobileButton {
            objectName: "historySave"
            glyph: ""; labeled: true; text: qsTrId("mobile.save")
            enabled: editor.dirty && editor.count >= 0 && editor.count <= editor.config.maximum
                     && !editor.view.controller.keyringBusy && !!editor.config.available
            onClicked: {
                InputMethod.hide()
                if (editor.count < editor.view.rows.length)
                    actions.confirm("trim", editor.count ? qsTrId("mobile.trimHistory").arg(editor.count)
                                                         : qsTrId("history.deleteAll"))
                else
                    editor.save()
            }
        }
    }
    SettingsControls.Hint {
        mobile: true; color: MobileStyle.danger; text: qsTrId("history.error")
        visible: editor.view.failed || !editor.config.available
    }
    Flickable {
        id: scroll
        Layout.fillWidth: true; Layout.fillHeight: true
        clip: true; contentHeight: body.implicitHeight + 16
        boundsBehavior: Flickable.StopAtBounds
        ScrollIndicator.vertical: ScrollIndicator {}
        ColumnLayout {
            id: body
            width: scroll.width; spacing: 0
            SettingsControls.Surface {
                Layout.fillWidth: true; implicitHeight: 56
                RowLayout {
                    anchors { fill: parent; leftMargin: MobileStyle.gutter; rightMargin: MobileStyle.gutter }
                    Text {
                        Layout.fillWidth: true
                        text: qsTrId("mobile.historyLimit").arg(editor.config.maximum)
                        font.pixelSize: MobileStyle.body; color: MobileStyle.ink; wrapMode: Text.Wrap
                        TapHandler { onTapped: limit.forceActiveFocus() }
                    }
                    TextField {
                        id: limit
                        objectName: "historyLimit"
                        implicitWidth: 86; implicitHeight: 48
                        Accessible.name: qsTrId("history.limit")
                        text: String(editor.config.limit); maximumLength: 4
                        validator: RegularExpressionValidator { regularExpression: /[0-9]{1,4}/ }
                        inputMethodHints: Qt.ImhDigitsOnly
                        background: Item {}
                        horizontalAlignment: TextInput.AlignRight; rightPadding: 0
                        font.pixelSize: MobileStyle.body
                        color: editor.count >= 0 && editor.count <= editor.config.maximum
                               ? MobileStyle.accent : MobileStyle.danger
                        onAccepted: InputMethod.hide()
                    }
                }
            }
            SettingsControls.Action {
                objectName: "historyEviction"
                text: qsTrId("history.eviction"); value: editor.eviction; navigation: true
                onClicked: actions.show(text, ["FIFO", "LRU", "LFU"].map(id => ({
                    id: id, label: qsTrId("history." + id)
                })), editor.eviction)
            }
            SettingsControls.Hint {
                mobile: true
                text: qsTrId("history." + editor.eviction) + " " + qsTrId("history.trim")
            }
            SettingsControls.Divider { mobile: true }
            SettingsControls.Toggle {
                id: allow
                objectName: "historyAllowModel"
                mobile: true; checked: editor.config.allowModel
                enabled: editor.count > 0
                text: qsTrId("mobile.historyAllow")
            }
            SettingsControls.Hint { mobile: true; text: qsTrId("history.privacy") }
            SettingsControls.Divider { mobile: true }
            SettingsControls.Action {
                objectName: "clearHistory"
                text: qsTrId("history.clear"); danger: true
                enabled: editor.view.rows.length > 0
                onClicked: actions.confirm("clear", qsTrId("history.deleteAll"))
            }
        }
    }
    MobileSheet {
        id: actions
        objectName: "historyActions"
        onAboutToShow: InputMethod.hide()
        function confirm(action: string, heading: string) {
            show(heading, [
                {id: action, label: qsTrId("glossary.delete"), danger: true, glyph: "delete"},
                {id: "cancel", label: qsTrId("glossary.cancel")}
            ], "")
        }
        onChosen: id => {
            if (id === "discard")
                editor.done()
            else if (id === "trim")
                editor.save()
            else if (id === "clear") {
                editor.view.failed = !editor.view.controller.clearHistory()
                if (!editor.view.failed && !editor.dirty)
                    editor.done()
            } else if (["FIFO", "LRU", "LFU"].includes(id))
                editor.eviction = id
        }
    }
}
