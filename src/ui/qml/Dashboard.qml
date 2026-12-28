pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Flickable {
    id: page
    required property Controller controller
    signal configure()
    signal startCapture(bool ocr)
    boundsBehavior: Flickable.StopAtBounds
    contentWidth: width
    contentHeight: body.height
    ScrollBar.vertical: ScrollBar {}
    readonly property bool compact: height < 625
    readonly property var config: controller.preferences
    readonly property var service: config.translators.find(option => option.id === config.translationId)
    readonly property var target: config.targets.find(option => option.id === config.language)
    readonly property var pair: config.offlineModels.find(item => item.id === config.offlineModel)
    readonly property bool ready: config.offline ? !!controller.offline.installed?.includes(config.offlineModel)
                                                 : service?.id === "chatgpt" ? !!controller.chatgpt.ready : !!service?.ready
    readonly property string provider: service ? service.label : qsTrId("dashboard.unavailable")

    ColumnLayout {
        id: body
        width: page.width
        height: Math.max(implicitHeight, page.height)
        spacing: page.compact ? 8 : 14
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: page.compact ? 104 : 136
            Layout.fillHeight: true
            Layout.maximumHeight: 190
            radius: 20; color: "#19233f"
            clip: true
            Canvas {
                id: wave
                width: Math.min(300, parent.width * 0.36); height: parent.height - 12
                anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                onPaint: {
                    const c = getContext("2d")
                    c.reset()
                    c.scale(width / 300, 1)
                    for (let x = 8; x < 300; x += 14) {
                        for (let y = 10; y < height; y += 14) {
                            c.fillStyle = "rgba(178,191,255,0.18)"
                            c.fillRect(x, y, 1.6, 1.6)
                        }
                    }
                    for (let n = 0; n < 16; ++n) {
                        c.beginPath()
                        c.moveTo(0, height * 0.61)
                        c.bezierCurveTo(85, height * (0.71 - 0.022 * n), 75,
                                        height * (0.08 + n * 0.045), 150, height / 2)
                        c.bezierCurveTo(216, height * (0.92 - 0.05*n), 220,
                                        height * (0.18 + 0.027*n), 296, height * 0.35)
                        c.lineWidth = 1.45
                        c.strokeStyle = Qt.rgba(0.36 + 0.012*n, 0.9 - 0.025*n, 0.88 + 0.007*n, 0.9)
                        c.stroke()
                    }
                }
                onHeightChanged: requestPaint()
                onWidthChanged: requestPaint()
            }
            Column {
                width: parent.width - wave.width - 58
                anchors { left: parent.left; leftMargin: 28; verticalCenter: parent.verticalCenter }
                spacing: page.compact ? 5 : 10
                Row {
                    spacing: 9
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 9; height: width; radius: 5; color: page.ready ? "#63ecc0" : "#ffcc84"
                    }
                    Text {
                        color: "#d1d8ee"; font.pixelSize: 14
                        text: page.controller.status || (page.controller.keyringBusy ? qsTrId("settings.busy")
                              : page.ready ? qsTrId("dashboard.idle")
                              : page.config.offline ? qsTrId("offline.absent")
                              : page.service?.id === "chatgpt" ? qsTrId("chatgpt.setup") : qsTrId("dashboard.noKey"))
                    }
                }
                Text {
                    width: parent.width
                    fontSizeMode: Text.HorizontalFit; minimumPixelSize: 15; elide: Text.ElideRight
                    color: "white"; font.pixelSize: page.compact ? 23 : 27; font.weight: Font.DemiBold
                    text: page.config.offline ? "Bergamot  ·  " + (page.pair?.label || page.config.offlineModel)
                          : page.provider + "  →  " + (page.target ? page.target.label : page.config.language)
                }
                Text {
                    width: parent.width
                    fontSizeMode: Text.HorizontalFit; minimumPixelSize: 11
                    color: "#b8c5df"; font.pixelSize: 14
                    text: qsTrId("dashboard.count").arg(page.controller.count) + "    /    " +
                          (page.controller.hasOcr ? qsTrId("dashboard.ocr") : qsTrId("dashboard.noOcr"))
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Text { text: qsTrId("dashboard.capture"); font.pixelSize: 17; font.bold: true; color: "#202a42" }
            Item { Layout.fillWidth: true }
            Text { text: page.controller.shortcuts[2]; color: "#68738a"; font.pixelSize: 13 }
        }

        RowLayout {
            spacing: 18
            Layout.fillWidth: true
            Repeater {
                model: 2
                delegate: AbstractButton {
                    id: action
                    required property int index
                    readonly property bool ocr: index === 1
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: page.compact ? 62 : 110
                    padding: page.compact ? 11 : 16
                    enabled: !page.controller.keyringBusy
                    hoverEnabled: true
                    text: ocr ? qsTrId("capture.ocr") : qsTrId("capture.text")
                    onClicked: page.startCapture(ocr)
                    background: Rectangle {
                        color: action.down ? "#f1f0ff" : "white"; radius: 16
                        border.color: action.hovered || action.visualFocus ? "#7569e9" : "#dfe4ee"
                    }
                    contentItem: ColumnLayout {
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            Rectangle {
                                implicitWidth: 38; implicitHeight: 38; radius: 11
                                color: action.ocr ? "#daf6ef" : "#eceafe"
                                Canvas {
                                    anchors.fill: parent
                                    onPaint: {
                                        const c = getContext("2d")
                                        c.lineWidth = 2; c.lineCap = "round"
                                        c.strokeStyle = action.ocr ? "#10836e" : "#574bda"
                                        c.beginPath()
                                        if (action.ocr) {
                                            for (let i = 0; i < 4; ++i) {
                                                c.moveTo(9, 15); c.lineTo(9, 10); c.lineTo(15, 10)
                                                c.translate(19, 19); c.rotate(Math.PI / 2); c.translate(-19, -19)
                                            }
                                            c.moveTo(12, 19); c.lineTo(26, 19)
                                        } else {
                                            c.moveTo(11, 14); c.lineTo(11, 10); c.lineTo(27, 10); c.lineTo(27, 14)
                                            c.moveTo(19, 10); c.lineTo(19, 23)
                                            c.moveTo(14, 23); c.lineTo(24, 23)
                                            c.moveTo(10, 28); c.lineTo(28, 28)
                                        }
                                        c.stroke()
                                    }
                                }
                            }
                            Text {
                                Layout.fillWidth: true; Layout.leftMargin: 6
                                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 12
                                text: action.text; color: "#1e2841"; font.pixelSize: 17; font.bold: true
                            }
                            Rectangle {
                                implicitWidth: Math.min(key.implicitWidth + 20, action.width * 0.46); implicitHeight: 27
                                color: "#f5f7fb"; radius: 6; border.color: "#e5e8f0"
                                Text {
                                    id: key
                                    anchors.centerIn: parent
                                    width: parent.width - 16
                                    horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                                    text: page.controller.shortcuts[action.index]; font.pixelSize: 12; color: "#475571"
                                }
                            }
                        }
                        Item { Layout.fillHeight: true; visible: !page.compact }
                        Text {
                            visible: !page.compact
                            Layout.fillWidth: true; wrapMode: Text.Wrap
                            text: action.ocr ? qsTrId("dashboard.ocrHint") : qsTrId("dashboard.textHint")
                            color: "#677289"; font.pixelSize: 13
                        }
                    }
                }
            }
        }
        UsagePanel {
            objectName: "usagePanel"
            controller: page.controller
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: page.compact ? 240 : 270
        }
        RowLayout {
            Layout.preferredHeight: page.compact ? 28 : 32
            Text {
                text: page.config.offline ? (page.ready ? qsTrId("offline.hint") : qsTrId("offline.missing"))
                      : page.ready ? qsTrId("dashboard.hint")
                      : page.service?.id === "chatgpt" ? qsTrId("chatgpt.signInRequired") : qsTrId("dashboard.setup")
                Layout.fillWidth: true; wrapMode: Text.Wrap
                color: "#68738a"; font.pixelSize: 13
            }
            Item { Layout.fillWidth: true }
            AbstractButton {
                implicitWidth: 100; implicitHeight: page.compact ? 28 : 32
                onClicked: page.configure()
                contentItem: Text {
                    text: page.ready ? qsTrId("dashboard.edit") : qsTrId("dashboard.configure")
                    font.pixelSize: 14; color: "#5149dd"; font.bold: true
                    horizontalAlignment: Text.AlignRight; verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
