pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property Controller controller
    property bool mobile: false
    property bool recent: false
    property bool busy: false
    property var local: ({})
    readonly property var report: recent ? controller.lastHistoryCall : local
    readonly property var examples: report.examples || []
    spacing: mobile ? 8 : 10

    function begin(text: string) {
        recent = false
        query.text = text.slice(0, query.maximumLength)
        if (!mobile)
            query.forceActiveFocus()
        if (query.text.trim())
            run()
    }
    function reset() {
        if (busy)
            controller.previewHistory("")
        busy = false
        local = {}
        query.clear()
    }
    function run() {
        if (!query.text.trim() || busy)
            return
        if (mobile)
            InputMethod.hide()
        local = {}
        busy = true
        controller.previewHistory(query.text)
    }
    Connections {
        target: panel.controller
        function onHistoryPreviewReady(result) {
            panel.busy = false
            panel.local = result
        }
        function onHistoryChanged() { panel.reset() }
    }

    component Caption: Text {
        Layout.fillWidth: true; Layout.preferredWidth: 1
        wrapMode: Text.Wrap; textFormat: Text.PlainText
        color: DesktopStyle.soft
        font.pixelSize: panel.mobile ? 14 : DesktopStyle.small
    }
    component Link: Loader {
        id: link
        property string text
        property bool primary: false
        property bool current: false
        signal clicked()
        sourceComponent: panel.mobile ? button : action
        Component {
            id: action
            PanelControls.Action {
                text: link.text; primary: link.primary
                tab: !primary; selected: link.current
                onClicked: link.clicked()
            }
        }
        Component {
            id: button
            AbstractButton {
                id: control
                text: link.text
                horizontalPadding: 14; implicitHeight: 48
                opacity: enabled ? 1 : 0.5
                background: Rectangle {
                    radius: 24; color: link.current ? MobileStyle.accent : MobileStyle.paper
                    border.color: control.visualFocus ? "#a29bec" : "transparent"
                }
                contentItem: Text {
                    text: link.text; font.pixelSize: MobileStyle.body; font.weight: Font.DemiBold
                    color: link.current ? "white" : "#475571"
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                onClicked: link.clicked()
            }
        }
    }
    RowLayout {
        spacing: panel.mobile ? 5 : 24
        Link {
            text: qsTrId("history.localSearch"); current: !panel.recent
            onClicked: panel.recent = false
        }
        Link {
            objectName: "historyRecent"
            text: panel.mobile ? qsTrId("mobile.lastSearch") : qsTrId("history.recent")
            current: panel.recent
            onClicked: {
                if (panel.mobile)
                    InputMethod.hide()
                panel.recent = true
            }
        }
        Item { Layout.fillWidth: true }
        Caption {
            visible: !panel.mobile
            Layout.fillWidth: false; Layout.preferredWidth: implicitWidth
            text: panel.recent && panel.report.time ? Qt.formatDateTime(panel.report.time, "yyyy-MM-dd  hh:mm:ss") : ""
        }
    }
    RowLayout {
        visible: !panel.recent
        spacing: 10
        PanelControls.Field {
            id: query
            mobile: panel.mobile
            objectName: "historyPreviewQuery"
            Layout.fillWidth: true; Layout.preferredWidth: 1
            implicitHeight: panel.mobile ? 48 : 36
            font.pixelSize: panel.mobile ? MobileStyle.body : DesktopStyle.field
            leftPadding: panel.mobile ? 12 : 0
            maximumLength: 256; readOnly: panel.busy
            placeholderText: qsTrId("history.search")
            color: panel.mobile ? "#202a42" : DesktopStyle.ink; placeholderTextColor: panel.mobile ? "#8590a6" : DesktopStyle.hint
            Rectangle {
                visible: panel.mobile; anchors.fill: parent; z: -1
                radius: 14; color: MobileStyle.paper
                border.color: query.activeFocus ? "#5149dd" : "#dfe4ef"
            }
            onTextEdited: panel.local = ({})
            onAccepted: panel.run()
        }
        Link {
            objectName: "historyPreviewRun"
            text: qsTrId("history.try"); current: true; primary: true
            enabled: !!query.text.trim() && !panel.busy
            onClicked: panel.run()
        }
    }
    Flickable {
        id: scroll
        Layout.fillWidth: true; Layout.fillHeight: true
        clip: true; contentHeight: results.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: PanelControls.Bar { mobile: panel.mobile }
        ColumnLayout {
            id: results
            width: scroll.width - (panel.mobile ? 0 : 10)
            spacing: 10
            Caption {
                visible: !panel.mobile || panel.height >= 320
                text: panel.recent ? qsTrId("history.recentHint") : qsTrId("history.localHint")
            }
            Caption {
                visible: panel.mobile && panel.recent && !!panel.report.time
                text: visible ? Qt.formatDateTime(panel.report.time, "yyyy-MM-dd  hh:mm:ss") : ""
            }
            Caption {
                visible: !!panel.report.query
                text: (panel.report.tool || "vector_similarity_rrf")
                      + (panel.mobile && scroll.width < 400 ? "\n" : "   ·   ")
                      + (panel.report.target || "") + "   ·   " + qsTrId("history.hits").arg(panel.examples.length)
                color: "#5149dd"; font.weight: Font.DemiBold
                lineHeight: panel.mobile ? 1.25 : 1
            }
            Caption {
                objectName: "historyToolQuery"
                visible: panel.recent && !!panel.report.query
                text: qsTrId("history.query").arg(panel.report.query || "")
                font.pixelSize: 15; color: "#202a42"
            }
            Caption {
                visible: !!panel.report.fallback
                text: qsTrId("history.fallback"); color: "#a13d28"
            }
            Caption {
                visible: !panel.examples.length
                Layout.topMargin: 22
                horizontalAlignment: Text.AlignHCenter
                text: panel.report.query ? qsTrId("history.noMatches")
                      : panel.recent ? qsTrId("history.noCalls")
                      : panel.busy ? qsTrId("history.searching") : qsTrId("history.tryHint")
            }
            Repeater {
                model: panel.examples
                delegate: Rectangle {
                    id: example
                    required property var modelData
                    required property int index
                    objectName: "historyHit-" + index
                    Layout.fillWidth: true
                    Layout.topMargin: !panel.mobile && index ? 14 : 0
                    implicitHeight: pair.implicitHeight + (panel.mobile ? 26 : 0)
                    radius: panel.mobile ? 16 : 0; color: panel.mobile ? MobileStyle.paper : "transparent"
                    ColumnLayout {
                        id: pair
                        anchors { top: parent.top; left: parent.left; right: parent.right; margins: panel.mobile ? 13 : 0 }
                        spacing: panel.mobile ? 7 : 5
                        Caption {
                            text: "#" + (example.index + 1)
                                + (example.modelData.edited ? "   ·   " + qsTrId("history.edited") : "")
                                + (example.modelData.rating ? "   ★ " + example.modelData.rating + "/5" : "")
                                + (example.modelData.rrf > 0
                                ? "     " + qsTrId("history.scores").arg(example.modelData.cosine.toFixed(3))
                                    .arg(example.modelData.keyword).arg(example.modelData.rrf.toFixed(6)) : "")
                            color: panel.mobile ? "#5149dd" : DesktopStyle.soft; font.weight: Font.Medium
                        }
                        Caption {
                            text: example.modelData.source; color: panel.mobile ? "#475571" : DesktopStyle.soft
                            font.family: panel.mobile ? query.font.family : DesktopStyle.original
                            font.pixelSize: panel.mobile ? MobileStyle.body : DesktopStyle.field
                        }
                        Caption {
                            text: example.modelData.translation; color: panel.mobile ? "#202a42" : DesktopStyle.ink
                            font.pixelSize: panel.mobile ? MobileStyle.readingLong : 15
                        }
                    }
                }
            }
        }
    }
    onReportChanged: scroll.contentY = 0
}
