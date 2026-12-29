pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property Controller controller
    property bool mobile: false
    required property bool multipleGroups
    property Component choicePopup
    required property bool translates
    required property bool defines
    property bool staging: false
    property string preferredModel: ""
    readonly property string selectedModel: modelChoice.currentValue || ""
    readonly property var connection: controller.chatgpt
    readonly property bool registered: !!connection.accounts?.length
    readonly property bool needsReload: !connection.models?.length || !!connection.limited || !!connection.error
    spacing: mobile ? 0 : 10

    component Note: SettingsControls.Hint {
        mobile: panel.mobile
        textFormat: Text.PlainText
        font.pixelSize: mobile ? MobileStyle.body : 13; lineHeight: 1.2
        color: mobile ? MobileStyle.soft : "#586681"
    }
    component Action: Button {
        flat: true
        font.pixelSize: 13
        palette.buttonText: "#5149dd"
        implicitHeight: 30
    }
    component Choice: SettingsControls.Picker {
        mobile: panel.mobile
        choicePopup: panel.choicePopup
        background: Rectangle { radius: 9; color: "#f9fafe"; border.color: "#dfe4ef" }
    }
    SettingsControls.Header { visible: panel.mobile && panel.multipleGroups; text: "ChatGPT" }
    RowLayout {
        visible: !panel.mobile
        Text { text: "ChatGPT"; color: "#202a42"; font.pixelSize: 17; font.bold: true }
        Item { Layout.fillWidth: true }
        Text {
            text: panel.translates && panel.defines ? qsTrId("settings.shared")
                  : panel.translates ? qsTrId("settings.translation") : qsTrId("settings.definition")
            color: "#5149dd"; font.pixelSize: 12
        }
    }
    Note {
        visible: !panel.mobile || !panel.connection.signedIn
        text: panel.mobile ? qsTrId("mobile.plan") : qsTrId("chatgpt.plan")
    }
    Note {
        visible: !panel.mobile && panel.registered
        text: qsTrId("chatgpt.account")
        font.weight: Font.Medium
    }
    Choice {
        id: picker
        heading: qsTrId("mobile.account")
        reselect: true
        objectName: "chatGptAccounts"
        visible: panel.registered
        enabled: !panel.connection.busy
        model: {
            const accounts = panel.connection.accounts || []
            if (!panel.mobile)
                return accounts
            const rows = accounts.map((label, index) => ({id: String(index), label: label}))
            rows.push({id: "add", label: qsTrId("chatgpt.add")})
            if (panel.connection.signedIn)
                rows.push({id: "signOut", label: qsTrId("chatgpt.signOut"), danger: true})
            return rows
        }
        textRole: panel.mobile ? "label" : ""
        valueRole: panel.mobile ? "id" : ""
        currentIndex: Math.max(0, panel.connection.active ?? -1)
        onActivated: index => {
            if (panel.mobile && currentValue === "signOut")
                panel.controller.signOutChatGpt()
            else
                panel.controller.signInChatGpt(panel.mobile && currentValue === "add" ? -1 : index, false)
            currentIndex = Qt.binding(() => Math.max(0, panel.connection.active ?? -1))
        }
    }
    RowLayout {
        visible: !panel.mobile && panel.registered && !panel.connection.busy
        Action {
            text: qsTrId("chatgpt.add")
            onClicked: panel.controller.signInChatGpt(-1, false)
        }
        Item { Layout.fillWidth: true }
        Action {
            visible: !!panel.connection.signedIn
            text: qsTrId("chatgpt.signOut")
            onClicked: panel.controller.signOutChatGpt()
        }
    }
    Note {
        visible: !panel.mobile && !!panel.connection.signedIn && !panel.connection.enabled
        text: qsTrId("chatgpt.permission")
    }
    Button {
        id: login
        objectName: "chatGptSignIn"
        visible: !panel.connection.busy && !panel.connection.enabled
        Layout.fillWidth: true
        Layout.margins: panel.mobile ? MobileStyle.gutter : 0
        implicitHeight: panel.mobile ? 48 : 42
        text: panel.connection.signedIn ? qsTrId("chatgpt.enable") : qsTrId("chatgpt.continue")
        contentItem: Text {
            text: login.text; font.pixelSize: panel.mobile ? MobileStyle.body : 14; color: "white"; font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle { radius: panel.mobile ? 24 : 12; color: login.down ? "#343434" : "#101010" }
        onClicked: panel.controller.signInChatGpt(panel.registered ? picker.currentIndex : -1, !!panel.connection.signedIn)
    }
    RowLayout {
        visible: !panel.mobile && !!panel.connection.busy
        Note { text: panel.connection.waiting ? qsTrId("chatgpt.wait") : qsTrId("chatgpt.busy") }
        Action {
            visible: !!panel.connection.waiting
            text: qsTrId("offline.cancel")
            onClicked: panel.controller.cancelChatGpt()
        }
    }
    Note {
        visible: panel.mobile && !!panel.connection.busy
        text: panel.connection.waiting ? qsTrId("chatgpt.wait") : qsTrId("chatgpt.busy")
    }
    SettingsControls.Action {
        visible: panel.mobile && !!panel.connection.busy && !!panel.connection.waiting
        text: qsTrId("offline.cancel")
        onClicked: panel.controller.cancelChatGpt()
    }
    RowLayout {
        visible: !panel.mobile && !!panel.connection.enabled
        Note { text: qsTrId("settings.model"); font.weight: Font.Medium }
        Action {
            enabled: !panel.connection.busy
            text: qsTrId("quota.refresh")
            onClicked: panel.controller.reloadChatGptModels()
        }
    }
    Choice {
        id: modelChoice
        heading: panel.mobile ? qsTrId("mobile.model") : qsTrId("settings.model")
        objectName: "chatGptModels"
        visible: !!panel.connection.models?.length
        enabled: !panel.connection.busy
        model: panel.connection.models || []
        textRole: "label"; valueRole: "id"
        property string draft: ""
        currentIndex: {
            const preferred = model.findIndex(item => item.id === (draft || panel.preferredModel))
            return preferred >= 0 ? preferred : model.findIndex(item => item.id === panel.connection.model)
        }
        onActivated: {
            if (panel.staging)
                draft = currentValue
            else
                panel.controller.chooseChatGptModel(currentValue)
        }
    }
    SettingsControls.Action {
        visible: panel.mobile && !!panel.connection.enabled
        text: qsTrId("chatgpt.using"); value: qsTrId("chatgpt.manage")
        navigation: true
        onClicked: panel.controller.manageChatGptUsage()
    }
    SettingsControls.Action {
        visible: panel.mobile && !!panel.connection.enabled && panel.needsReload
        enabled: !panel.connection.busy
        text: qsTrId("mobile.reloadModels")
        onClicked: panel.controller.reloadChatGptModels()
    }
    RowLayout {
        visible: !panel.mobile && !!panel.connection.signedIn
        Note {
            text: panel.connection.enabled ? qsTrId("chatgpt.using") : ""
            color: "#187561"
        }
        Action {
            text: qsTrId("chatgpt.manage")
            onClicked: panel.controller.manageChatGptUsage()
        }
    }
    Note {
        visible: !!panel.connection.error || !!panel.connection.limited
        text: panel.connection.limited ? qsTrId("chatgpt.limit") : panel.connection.error || ""
        color: panel.mobile ? MobileStyle.danger : "#bd4f30"
    }
}
