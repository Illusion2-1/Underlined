import QtQuick

QtObject {
    required property Controller controller
    readonly property var locale: Qt.locale(controller.preferences.uiLanguage)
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
        return key === "traffic" ? bytes(amount) : amount.toLocaleString(locale, "f", 0)
    }

    function note(day: var): string {
        switch (field) {
        case "traffic": return "↑ " + bytes(day ? day.sent : total("sent")) + "    ↓ " +
                               bytes(day ? day.received : total("received"))
        case "requests": return qsTrId("usage.failed").arg(day ? day.failed : total("failed"))
        case "tokens": return qsTrId("usage.reported").arg(day ? day.tokenReports : total("tokenReports"))
        default: return ""
        }
    }
}
