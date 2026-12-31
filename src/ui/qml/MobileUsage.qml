pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

GridLayout {
    id: panel
    required property Controller controller
    columns: 1
    columnSpacing: 16; rowSpacing: 12
    UsageData { id: usage; controller: panel.controller }
    property alias period: usage.period
    property alias metric: usage.metric
    readonly property alias field: usage.field
    readonly property alias peak: usage.peak
    property int cursor: -1
    onPeriodChanged: cursor = -1

    function dayAt(x: real): int {
        return Math.max(0, Math.min(period - 1, Math.round((x - 5) * (period - 1) / Math.max(1, plot.width - 10))))
    }

    Rectangle {
        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.minimumHeight: 440
        radius: 16; color: "white"; border.color: "#dfe4ee"
        ColumnLayout {
            anchors { fill: parent; margins: 13 }
            spacing: 10
            RowLayout {
                Text { text: qsTrId("usage.title"); font.pixelSize: 17; font.bold: true; color: "#202a42" }
                Item { Layout.fillWidth: true }
                Repeater {
                    model: [7, 30]
                    delegate: AbstractButton {
                        id: range
                        required property int modelData
                        objectName: "days-" + modelData
                        implicitHeight: 44; implicitWidth: 65
                        text: qsTrId("usage.period").arg(modelData)
                        onClicked: panel.period = modelData
                        background: Rectangle {
                            radius: 7
                            color: panel.period === range.modelData ? "#eceafe" : range.hovered ? "#f5f7fb" : "transparent"
                        }
                        contentItem: Text {
                            text: range.text
                            color: panel.period === range.modelData ? "#5149dd" : "#68738a"
                            font.pixelSize: 12; font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
            GridLayout {
                columns: panel.width < 580 ? 3 : 6
                columnSpacing: 2; rowSpacing: 2
                Repeater {
                    model: usage.metrics
                    delegate: AbstractButton {
                        id: metricButton
                        required property var modelData
                        required property int index
                        readonly property bool selected: panel.metric === index
                        objectName: "metric-" + modelData.key
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: 58
                        onClicked: panel.metric = index
                        text: modelData.label + " " + value.text
                        background: Rectangle {
                            radius: 9
                            color: metricButton.selected ? "#f0efff" : metricButton.hovered ? "#f5f7fb" : "transparent"
                        }
                        contentItem: Column {
                            topPadding: 6
                            spacing: 3
                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                text: metricButton.modelData.label
                                color: metricButton.selected ? "#5149dd" : "#68738a"
                                font.pixelSize: 12; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10
                            }
                            Text {
                                id: value
                                width: parent.width - 6; x: 3
                                horizontalAlignment: Text.AlignHCenter
                                text: usage.format(metricButton.modelData.key, null)
                                color: metricButton.selected ? "#5149dd" : "#202a42"
                                font.pixelSize: 17; font.weight: Font.DemiBold
                                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
            GridLayout {
                columns: 1
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    color: "#475571"; font.pixelSize: 12
                    text: usage.metrics[panel.metric].label + (panel.cursor < 0 ? "" :
                          "   " + usage.days[panel.cursor].date + "   " + usage.format(panel.field, usage.days[panel.cursor]))
                }
                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    readonly property var day: panel.cursor < 0 ? null : usage.days[panel.cursor]
                    font.pixelSize: 12; color: "#68738a"
                    text: usage.note(day)
                }
            }
            Canvas {
                id: plot
                Layout.leftMargin: panel.peak ? axis.implicitWidth + 7 : 0
                objectName: "usageChart"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 55
                Text {
                    id: axis
                    visible: panel.peak > 0
                    anchors { right: parent.left; rightMargin: 5 }
                    text: panel.field === "traffic" ? usage.bytes(panel.peak)
                                                  : panel.peak.toLocaleString(usage.locale, "f", 0)
                    color: "#78849b"; font.pixelSize: 11
                }
                Text {
                    visible: panel.peak > 0
                    anchors { right: axis.right; bottom: parent.bottom }
                    text: "0"; color: "#78849b"; font.pixelSize: 11
                }
                TapHandler {
                    onTapped: eventPoint => {
                        const index = panel.dayAt(eventPoint.position.x)
                        panel.cursor = index === panel.cursor ? -1 : index
                    }
                }
                Connections {
                    target: usage
                    function onSeriesChanged() { plot.requestPaint() }
                }
                Connections {
                    target: panel
                    function onCursorChanged() { plot.requestPaint() }
                }
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    const c = getContext("2d")
                    c.reset()
                    const h = height - 10
                    const step = (width - 10) / (panel.period - 1)
                    c.strokeStyle = "#e9edf5"
                    for (let i = 0; i <= 3; ++i) {
                        const y = Math.round(5 + i * h / 3) + 0.5
                        c.beginPath(); c.moveTo(5, y); c.lineTo(width - 5, y); c.stroke()
                    }
                    if (panel.peak <= 0)
                        return
                    const points = usage.series.map((n, i) => [5 + step * i, 5 + h * (1 - n / panel.peak)])
                    c.beginPath()
                    for (const p of points)
                        c.lineTo(p[0], p[1])
                    c.strokeStyle = "#6056dc"; c.lineWidth = 2.2; c.lineJoin = "round"; c.stroke()
                    c.lineTo(width - 5, height - 5); c.lineTo(5, height - 5); c.closePath()
                    const gradient = c.createLinearGradient(0, 0, 0, height)
                    gradient.addColorStop(0, "rgba(100,91,235,0.24)")
                    gradient.addColorStop(1, "rgba(100,91,235,0.01)")
                    c.fillStyle = gradient; c.fill()
                    for (let i = 0; i < points.length; ++i) {
                        const p = points[i]
                        const active = i === panel.cursor
                        if (!active && panel.period > 7 && i !== points.length - 1)
                            continue
                        c.beginPath(); c.arc(p[0], p[1], active ? 4 : 2.7, 0, Math.PI * 2)
                        c.fillStyle = active ? "#1ba18c" : "#6056dc"; c.fill()
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: panel.peak === 0
                    text: panel.field === "tokens" && !usage.total("tokenReports") ?
                          qsTrId("usage.noTokens") : qsTrId("usage.empty")
                    color: "#78849b"; font.pixelSize: 12
                }
            }
            Item {
                Layout.fillWidth: true
                Layout.leftMargin: plot.Layout.leftMargin
                implicitHeight: 16
                Repeater {
                    id: dates
                    model: plot.width < 270 ? 4 : panel.period === 7 ? 7 : 6
                    delegate: Text {
                        required property int index
                        readonly property int dayIndex: Math.round(index * (panel.period - 1) / (dates.count - 1))
                        x: Math.max(0, Math.min(parent.width - width,
                            5 + (parent.width - 10) * dayIndex / (panel.period - 1) - width / 2))
                        text: usage.days[dayIndex]?.date || ""
                        color: panel.cursor === dayIndex ? "#5149dd" : "#78849b"; font.pixelSize: 11
                    }
                }
            }
        }
    }

    MobileQuota {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        controller: panel.controller
    }
}
