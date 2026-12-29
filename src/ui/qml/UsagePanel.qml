pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

GridLayout {
    id: panel
    required property Controller controller
    property bool mobile: false
    readonly property bool compact: !mobile && height < 260
    readonly property var locale: Qt.locale(controller.preferences.uiLanguage)
    columns: mobile ? 1 : 2
    columnSpacing: 16; rowSpacing: 12
    property int period: 7
    property int metric: 0
    readonly property var metrics: [
        { key: "traffic", label: qsTrId("usage.traffic") },
        { key: "requests", label: qsTrId("usage.requests") },
        { key: "translations", label: qsTrId("usage.translations") },
        { key: "dictionaries", label: qsTrId("usage.dictionaries") },
        { key: "characters", label: qsTrId("usage.characters") },
        { key: "tokens", label: "Tokens" }
    ]
    readonly property var days: controller.usage.slice(-period)
    readonly property string field: metrics[metric].key
    readonly property var series: days.map(day => day[field])
    readonly property real peak: Math.max(...series)
    property int selectedDay: -1
    readonly property int cursor: mobile ? selectedDay : hover.hovered ? dayAt(hover.point.position.x) : -1
    onPeriodChanged: selectedDay = -1

    function dayAt(x: real): int {
        return Math.max(0, Math.min(period - 1, Math.round((x - 5) * (period - 1) / Math.max(1, plot.width - 10))))
    }

    function total(key: string): real {
        return days.reduce((sum, day) => sum + day[key], 0)
    }

    function bytes(n: real): string {
        const units = ["B", "KB", "MB", "GB", "TB"]
        let i = 0
        while (n >= 1024 && i < units.length - 1) {
            n /= 1024
            ++i
        }
        return Number(n.toFixed(i && n < 100 ? 1 : 0)) + " " + units[i]
    }

    function format(key: string, day: var): string {
        const amount = day ? day[key] : total(key)
        if (key === "tokens" && !(day ? day.tokenReports : total("tokenReports")))
            return "—"
        return key === "traffic" ? bytes(amount) : amount.toLocaleString(panel.locale, "f", 0)
    }

    Rectangle {
        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.minimumHeight: panel.mobile ? 440 : 238
        radius: 16; color: "white"; border.color: "#dfe4ee"
        ColumnLayout {
            anchors { fill: parent; margins: panel.compact || panel.mobile ? 13 : 17 }
            spacing: panel.compact ? 6 : 10
            RowLayout {
                Text { text: qsTrId("usage.title"); font.pixelSize: 17; font.bold: true; color: "#202a42" }
                Item { Layout.fillWidth: true }
                Repeater {
                    model: [7, 30]
                    delegate: AbstractButton {
                        id: range
                        required property int modelData
                        objectName: "days-" + modelData
                        implicitHeight: panel.mobile ? 44 : 27; implicitWidth: 65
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
                columns: panel.mobile && panel.width < 580 ? 3 : 6
                columnSpacing: 2; rowSpacing: 2
                Repeater {
                    model: panel.metrics
                    delegate: AbstractButton {
                        id: metricButton
                        required property var modelData
                        required property int index
                        readonly property bool selected: panel.metric === index
                        objectName: "metric-" + modelData.key
                        Layout.fillWidth: true
                        Layout.preferredWidth: !panel.mobile && index === 0 ? 1.25 : 1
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
                                text: panel.format(metricButton.modelData.key, null)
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
                columns: panel.mobile ? 1 : 3
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    color: "#475571"; font.pixelSize: 12
                    text: panel.metrics[panel.metric].label + (panel.cursor < 0 ? "" :
                          "   " + panel.days[panel.cursor].date + "   " + panel.format(panel.field, panel.days[panel.cursor]))
                }
                Item { visible: !panel.mobile; Layout.fillWidth: true }
                Text {
                    Layout.fillWidth: panel.mobile
                    elide: Text.ElideRight
                    readonly property var day: panel.cursor < 0 ? null : panel.days[panel.cursor]
                    font.pixelSize: 12; color: "#68738a"
                    text: panel.field === "traffic"
                          ? "↑ " + panel.bytes(day ? day.sent : panel.total("sent")) + "    ↓ " +
                            panel.bytes(day ? day.received : panel.total("received"))
                          : panel.field === "requests" ? qsTrId("usage.failed").arg(day ? day.failed : panel.total("failed"))
                          : panel.field === "tokens" ? qsTrId("usage.reported").arg(day ? day.tokenReports : panel.total("tokenReports"))
                          : ""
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
                    text: panel.field === "traffic" ? panel.bytes(panel.peak)
                                                  : panel.peak.toLocaleString(panel.locale, "f", 0)
                    color: "#78849b"; font.pixelSize: 11
                }
                Text {
                    visible: panel.peak > 0
                    anchors { right: axis.right; bottom: parent.bottom }
                    text: "0"; color: "#78849b"; font.pixelSize: 11
                }
                HoverHandler { id: hover; enabled: !panel.mobile }
                TapHandler {
                    enabled: panel.mobile
                    onTapped: eventPoint => {
                        const index = panel.dayAt(eventPoint.position.x)
                        panel.selectedDay = index === panel.selectedDay ? -1 : index
                    }
                }
                Connections {
                    target: panel
                    function onSeriesChanged() { plot.requestPaint() }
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
                    const points = panel.series.map((n, i) => [5 + step * i, 5 + h * (1 - n / panel.peak)])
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
                    text: panel.field === "tokens" && !panel.total("tokenReports") ?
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
                    model: panel.mobile && plot.width < 270 ? 4 : panel.period === 7 ? 7 : 6
                    delegate: Text {
                        required property int index
                        readonly property int dayIndex: Math.round(index * (panel.period - 1) / (dates.count - 1))
                        x: Math.max(0, Math.min(parent.width - width,
                            5 + (parent.width - 10) * dayIndex / (panel.period - 1) - width / 2))
                        text: panel.days[dayIndex]?.date || ""
                        color: panel.cursor === dayIndex ? "#5149dd" : "#78849b"; font.pixelSize: 11
                    }
                }
            }
        }
    }

    QuotaPanel {
        mobile: panel.mobile
        Layout.fillHeight: !panel.mobile
        Layout.fillWidth: panel.mobile
        Layout.preferredWidth: panel.mobile ? 1 : Math.max(214, panel.width * 0.31)
        controller: panel.controller
    }
}
