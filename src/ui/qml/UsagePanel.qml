pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: panel
    required property Controller controller
    UsageData { id: usage; controller: panel.controller }
    property alias period: usage.period
    property alias metric: usage.metric
    readonly property alias field: usage.field
    readonly property alias peak: usage.peak
    readonly property int cursor: hover.hovered ? dayAt(hover.point.position.x) : -1
    function dayAt(x: real): int {
        return Math.max(0, Math.min(period - 1, Math.floor(x * period / plot.width)))
    }
    implicitHeight: Math.max(local.implicitHeight, quota.implicitHeight)
    Layout.minimumHeight: Math.min(implicitHeight, Layout.maximumHeight)
    // Include wrapped quota rows beyond the chart's height cap in the dashboard's scroll range.
    Layout.bottomMargin: Math.max(0, quota.implicitHeight - Layout.maximumHeight)
    ColumnLayout {
        id: local
        width: panel.width - quota.width - (panel.width < 720 ? 24 : 40)
        height: panel.height
        spacing: 12
        RowLayout {
            spacing: 16
            Text {
                text: qsTrId("usage.title")
                font.pixelSize: DesktopStyle.field; font.weight: Font.DemiBold; color: DesktopStyle.ink
            }
            Repeater {
                model: [7, 30]
                delegate: PanelControls.Action {
                    required property int modelData
                    objectName: "days-" + modelData
                    text: qsTrId("usage.period").arg(modelData)
                    font.pixelSize: 13
                    tab: true; selected: panel.period === modelData
                    onClicked: panel.period = modelData
                }
            }
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                readonly property var day: usage.days[panel.cursor]
                text: (day ? day.date + "   " + usage.format(panel.field, day) + "    " : "") + usage.note(day)
                color: DesktopStyle.soft; font.pixelSize: DesktopStyle.small
                horizontalAlignment: Text.AlignRight
                wrapMode: Text.WordWrap; maximumLineCount: 2
                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10; elide: Text.ElideRight
            }
        }
        RowLayout {
            spacing: 6
            Repeater {
                model: usage.metrics
                delegate: AbstractButton {
                    id: metricButton
                    hoverEnabled: true
                    required property var modelData
                    required property int index
                    readonly property bool selected: index === panel.metric
                    objectName: "metric-" + modelData.key
                    Layout.fillWidth: true; Layout.preferredWidth: index ? 100 : 133
                    implicitHeight: 48
                    text: modelData.label + " " + amount.text
                    onClicked: panel.metric = index
                    contentItem: Column {
                        spacing: 3
                        Text {
                            id: amount
                            width: parent.width; height: 28
                            text: usage.format(metricButton.modelData.key, null)
                            color: metricButton.selected ? DesktopStyle.ink : DesktopStyle.soft
                            font.pixelSize: DesktopStyle.prose; font.weight: Font.DemiBold
                            verticalAlignment: Text.AlignVCenter
                            fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10; elide: Text.ElideRight
                            PanelControls.Mark {
                                width: amount.paintedWidth; height: parent.height
                                filled: metricButton.selected
                                lined: filled || metricButton.hovered || metricButton.visualFocus
                            }
                        }
                        Text {
                            width: parent.width; text: metricButton.modelData.label
                            font.pixelSize: DesktopStyle.small; color: DesktopStyle.soft
                            fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10
                        }
                    }
                }
            }
        }
        Item {
            id: plot
            objectName: "usageChart"
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 88
            HoverHandler { id: hover }
            Rectangle { y: 20; width: parent.width; height: 2; color: DesktopStyle.line }
            Repeater {
                model: usage.days
                delegate: Item {
                    id: slot
                    required property int index
                    required property var modelData
                    readonly property bool active: panel.cursor === index
                    readonly property bool week: panel.period === 7
                    readonly property real amount: modelData[panel.field]
                    readonly property int tick: Math.round(Math.round(index * 5 / 29) * 29 / 5)
                    width: plot.width / panel.period; height: plot.height; x: index * width
                    component Label: Text {
                        x: Math.min(plot.width - slot.x - width, Math.max(-slot.x, (slot.width - width) / 2))
                        font.pixelSize: 11; color: slot.active ? DesktopStyle.ink : DesktopStyle.soft
                    }
                    Label {
                        visible: slot.week || slot.active || (slot.index === slot.tick
                            && (panel.cursor < 0 || Math.abs(slot.index - panel.cursor) > 2))
                        text: slot.modelData.date
                    }
                    Rectangle {
                        id: bar
                        property real fraction: panel.peak ? slot.amount / panel.peak : 0
                        y: 22; x: slot.week ? 3 : 1; width: parent.width - x * 2
                        height: Math.round((parent.height - 44) * fraction)
                        color: slot.active ? DesktopStyle.mark : DesktopStyle.line
                        Behavior on fraction { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
                    }
                    Label {
                        id: valueLabel
                        FontMetrics { id: valueMetrics; font: valueLabel.font }
                        y: bar.y + bar.height + 3
                        width: slot.week ? Math.max(0, slot.width - 4)
                                         : Math.min(Math.ceil(valueMetrics.advanceWidth(text)), plot.width)
                        horizontalAlignment: Text.AlignHCenter
                        fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10; elide: Text.ElideRight
                        visible: slot.amount > 0 && (slot.week || slot.active
                            || (!usage.series[panel.cursor] && slot.index === usage.series.indexOf(panel.peak)))
                        text: usage.format(panel.field, slot.modelData)
                    }
                }
            }
            Text {
                visible: !panel.peak; y: 36
                text: panel.field === "tokens" && !usage.total("tokenReports") ?
                      qsTrId("usage.noTokens") : qsTrId("usage.empty")
                font.pixelSize: DesktopStyle.small; color: DesktopStyle.soft
            }
        }
    }
    QuotaPanel {
        id: quota
        anchors.right: parent.right
        width: Math.max(214, Math.round(panel.width * 0.28))
        controller: panel.controller
    }
}
