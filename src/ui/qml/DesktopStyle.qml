pragma Singleton
import QtQuick

QtObject {
    readonly property color paper: MobileStyle.paper
    readonly property color ink: MobileStyle.ink
    readonly property color soft: MobileStyle.soft
    readonly property color hint: MobileStyle.hint
    readonly property color faint: MobileStyle.faint
    readonly property color line: MobileStyle.accent
    readonly property color mark: MobileStyle.mark
    readonly property color danger: MobileStyle.danger
    readonly property color done: MobileStyle.done
    readonly property color wash: "#e4fbf5"
    readonly property color ground: MobileStyle.ground
    readonly property color rule: "#dcdce6"
    readonly property color edge: "#c4c5d0"
    readonly property color dangerWash: "#f9ddd8"
    readonly property color night: MobileStyle.canvas
    readonly property int small: 12
    readonly property int body: 14
    readonly property int field: 15
    readonly property int title: 17
    readonly property int prose: 20
    readonly property int heading: 28
    readonly property int display: 50
    readonly property int label: 184
    readonly property string original: {
        const families = Qt.fontFamilies()
        return ["Georgia", "Charter", "Noto Serif", "DejaVu Serif"].find(name => families.includes(name)) || "serif"
    }
}
