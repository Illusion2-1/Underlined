pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: panel
    required property Controller controller
    property bool mobile: false
    implicitHeight: mobile ? body.implicitHeight + 34 : 0
    readonly property bool compact: !mobile && height < 260
    readonly property var config: controller.preferences
    readonly property var services: config.quotaServices
    property string choice: ""
    readonly property var provider: services.find(item => item.id === (choice || config.translationId))
    readonly property var quota: controller.quotas[provider?.id] || {}
    readonly property bool chatgpt: !!provider?.chatgpt
    readonly property bool refreshable: !!provider?.canRefresh
    readonly property bool ready: !!provider?.ready
    readonly property bool hasData: !!quota.rows?.length
    onConfigChanged: choice = ""
    radius: 16; color: "white"; border.color: "#dfe4ee"

    ColumnLayout {
        id: body
        anchors { fill: parent; margins: panel.compact ? 13 : 17 }
        spacing: panel.compact ? 5 : 9
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: panel.config.offline ? qsTrId("offline.title") : qsTrId("quota.title")
                font.pixelSize: 17; font.bold: true; color: "#202a42"
            }
            Item { Layout.fillWidth: true }
            AbstractButton {
                id: refresh
                objectName: "refreshQuota"
                visible: panel.ready && panel.refreshable
                enabled: !panel.controller.keyringBusy && !panel.quota.loading
                implicitHeight: panel.mobile ? 44 : 27; implicitWidth: contentItem.implicitWidth + 12
                text: enabled ? qsTrId("quota.refresh") : qsTrId("quota.loading")
                onClicked: panel.controller.refreshQuota()
                contentItem: Text {
                    text: refresh.text; color: "#5149dd"; font.pixelSize: 12; font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle { color: refresh.hovered ? "#eceafe" : "#f5f5fd"; radius: 7 }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Repeater {
                model: panel.services
                delegate: AbstractButton {
                    id: service
                    required property var modelData
                    readonly property bool selected: modelData.id === panel.provider?.id
                    readonly property bool multiple: panel.services.length > 1
                    enabled: multiple
                    text: modelData.label
                    implicitHeight: panel.mobile && multiple ? 44 : 26
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    onClicked: panel.choice = modelData.id
                    contentItem: Text {
                        text: service.multiple && service.modelData.inference
                              ? service.modelData.keyLabel : service.text
                        font.pixelSize: 13; font.weight: Font.DemiBold
                        fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10
                        color: service.selected ? "#5149dd" : "#68738a"
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: service.multiple ? Text.AlignHCenter : Text.AlignLeft
                    }
                    background: Rectangle {
                        color: service.multiple && service.selected ? "#eceafe" : "transparent"; radius: 7
                    }
                }
            }
        }
        Text {
            Layout.fillWidth: true
            text: panel.config.offline ? qsTrId("offline.noQuota")
                  : panel.chatgpt ? qsTrId("chatgpt.plan")
                  : panel.refreshable ? qsTrId("quota.period") : qsTrId("quota.rate")
            color: "#68738a"; font.pixelSize: 12; wrapMode: Text.Wrap
        }
        Item { Layout.fillHeight: true }
        Repeater {
            model: panel.quota.rows || []
            delegate: ColumnLayout {
                id: row
                required property var modelData
                readonly property real ratio: modelData.limit > 0 ? Math.min(1, modelData.used / modelData.limit) : 0
                spacing: 4
                Layout.fillWidth: true
                RowLayout {
                    Text {
                        Layout.fillWidth: true
                        text: qsTrId(row.modelData.label)
                        font.pixelSize: 12; color: "#475571"
                    }
                    Text {
                        visible: row.modelData.limit > 0
                        text: Number(100 * row.ratio).toFixed(1) + "%"
                        font.pixelSize: 12; font.weight: Font.DemiBold; color: "#202a42"
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    visible: row.modelData.limit > 0
                    implicitHeight: 6; radius: 3; color: "#edf0f7"
                    Rectangle {
                        height: parent.height; width: parent.width * row.ratio
                        radius: 3; color: row.ratio >= 0.9 ? "#e3973e" : "#20b399"
                        Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    }
                }
                Text {
                    Layout.fillWidth: true
                    text: row.modelData.used.toLocaleString(Qt.locale(panel.config.uiLanguage), "f", 0) + " / " +
                          (row.modelData.limit < 0 ? qsTrId("quota.unlimited") :
                           row.modelData.limit.toLocaleString(Qt.locale(panel.config.uiLanguage), "f", 0))
                    color: "#475571"; font.pixelSize: 12
                    fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10
                }
            }
        }
        Text {
            visible: !panel.hasData && !panel.chatgpt
            Layout.fillWidth: true
            text: panel.config.offline ? qsTrId("offline.noDictionary")
                  : panel.quota.error || (!panel.ready ? qsTrId("quota.noKey")
                  : panel.quota.loading ? qsTrId("quota.loading")
                  : panel.refreshable ? qsTrId("quota.fetch")
                  : panel.quota.time ? qsTrId("quota.missing") : qsTrId("quota.wait"))
            wrapMode: Text.Wrap; lineHeight: 1.25
            font.pixelSize: 13; color: panel.quota.error ? "#bd4f30" : "#68738a"
        }
        Item { Layout.fillHeight: true }
        Button {
            visible: panel.chatgpt
            Layout.minimumHeight: panel.mobile ? 48 : 0
            text: qsTrId("chatgpt.manage")
            onClicked: panel.controller.manageChatGptUsage()
        }
        Text {
            visible: panel.hasData
            text: qsTrId("quota.asOf").arg(panel.quota.time || "")
            font.pixelSize: 11; color: "#78849b"
        }
    }
}
