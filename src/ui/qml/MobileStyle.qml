pragma Singleton
import QtQuick

QtObject {
    readonly property color ground: "#f1f1f4"
    readonly property color paper: "#ffffff"
    readonly property color line: "#e4e4ea"
    readonly property color pressed: "#1417182b"
    readonly property color ink: "#17182b"
    readonly property color soft: "#5f6275"
    readonly property color hint: "#737587"
    readonly property color faint: "#9294a4"
    readonly property color accent: "#4b42d4"
    readonly property color accentDown: "#372fa8"
    readonly property color mark: "#7df3d1"
    readonly property color danger: "#b3372b"
    readonly property color done: "#0b7a63"
    readonly property color disabled: "#dcdce4"
    readonly property color canvas: "#15162a"
    readonly property int body: 16
    readonly property int title: 18
    readonly property int reading: 22
    readonly property int readingLong: 18
    readonly property int gutter: 20
    readonly property int radius: 28

    // Shared settings and Setup can reach this singleton, not the mobile-only views.
    function serviceName(service: var): string {
        switch (service?.id) {
        case "openai-responses": return qsTrId("mobile.name.openai-responses")
        case "gemini": return qsTrId("mobile.name.gemini")
        case "bergamot": return qsTrId("mobile.name.bergamot")
        case "free-dictionary": return qsTrId("mobile.name.free-dictionary")
        default: return service?.label || ""
        }
    }
}
