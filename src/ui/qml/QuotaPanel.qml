pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property Controller controller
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
    spacing: hasData && width < 240 ? 5 : 8
    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 32
        Text {
            text: panel.config.offline ? qsTrId("offline.title") : qsTrId("quota.title")
            font.pixelSize: DesktopStyle.field; font.weight: Font.DemiBold; color: DesktopStyle.ink
        }
        Item { Layout.fillWidth: true }
        PanelControls.Action {
            objectName: "refreshQuota"
            visible: panel.ready && panel.refreshable
            enabled: !panel.controller.keyringBusy && !panel.quota.loading
            font.pixelSize: DesktopStyle.small
            text: enabled ? qsTrId("quota.refresh") : qsTrId("quota.loading")
            onClicked: panel.controller.refreshQuota()
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 12
        Text {
            visible: panel.services.length === 1
            text: panel.provider?.label || ""
            color: DesktopStyle.ink; font.pixelSize: 13; font.weight: Font.DemiBold
            Layout.fillWidth: true; elide: Text.ElideRight
        }
        Repeater {
            model: panel.services.length > 1 ? panel.services : []
            delegate: PanelControls.Action {
                required property var modelData
                tab: true
                selected: modelData.id === panel.provider?.id
                text: modelData.inference ? modelData.keyLabel : modelData.label
                font.pixelSize: 13
                Layout.maximumWidth: (panel.width - 12) / panel.services.length
                onClicked: panel.choice = modelData.id
            }
        }
    }
    Text {
        Layout.fillWidth: true
        text: panel.config.offline ? qsTrId("offline.noQuota")
              : panel.chatgpt ? qsTrId("chatgpt.plan")
              : panel.refreshable ? qsTrId("quota.period") : qsTrId("quota.rate")
        color: DesktopStyle.soft; font.pixelSize: 12; wrapMode: Text.Wrap
    }
    Repeater {
        model: panel.quota.rows || []
        delegate: ColumnLayout {
            id: row
            required property var modelData
            readonly property real ratio: modelData.limit > 0 ? Math.min(1, modelData.used / modelData.limit) : 0
            spacing: 4
            Layout.fillWidth: true
            GridLayout {
                Layout.fillWidth: true
                columns: label.implicitWidth + columnSpacing + amount.implicitWidth <= panel.width ? 2 : 1
                rowSpacing: 1
                Text {
                    id: label
                    Layout.fillWidth: true
                    text: qsTrId(row.modelData.label)
                    wrapMode: Text.Wrap
                    font.pixelSize: 12; color: DesktopStyle.soft
                }
                Text {
                    id: amount
                    Layout.alignment: Qt.AlignRight
                    Layout.maximumWidth: panel.width
                    horizontalAlignment: Text.AlignRight; wrapMode: Text.Wrap
                    color: DesktopStyle.ink; font.pixelSize: DesktopStyle.small
                    text: row.modelData.used.toLocaleString(Qt.locale(panel.config.uiLanguage), "f", 0) + " / " +
                      (row.modelData.limit < 0 ? qsTrId("quota.unlimited") :
                       row.modelData.limit.toLocaleString(Qt.locale(panel.config.uiLanguage), "f", 0))
                }
            }
            PanelControls.Trace {
                Layout.fillWidth: true
                visible: row.modelData.limit > 0
                ratio: row.ratio; weight: 5
                color: ratio >= 0.9 ? DesktopStyle.danger : DesktopStyle.line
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
        font.pixelSize: 13; color: panel.quota.error ? DesktopStyle.danger : DesktopStyle.soft
    }
    PanelControls.Action {
        visible: panel.chatgpt
        text: qsTrId("chatgpt.manageUsage")
        onClicked: panel.controller.manageChatGptUsage()
    }
    Text {
        visible: panel.hasData
        text: qsTrId("quota.asOf").arg(panel.quota.time || "")
        font.pixelSize: 11; color: DesktopStyle.hint
    }
}
