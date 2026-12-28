pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property Controller controller
    property bool mobile: false
    required property bool translates
    required property bool defines
    property bool staging: false
    property string preferredModel: ""
    readonly property string selectedModel: modelChoice.currentValue || ""
    readonly property var connection: controller.chatgpt
    readonly property bool registered: !!connection.accounts?.length
    spacing: 10

    component Note: Text {
        Layout.fillWidth: true
        textFormat: Text.PlainText; wrapMode: Text.Wrap
        font.pixelSize: 13; lineHeight: 1.2; color: "#586681"
    }
    component Action: Button {
        flat: true
        font.pixelSize: 13
        palette.buttonText: "#5149dd"
        implicitHeight: panel.mobile ? 48 : 30
    }
    component Choice: ComboBox {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: panel.mobile ? 48 : 38; leftPadding: 12; font.pixelSize: 14
        palette.text: "#1e2841"; palette.buttonText: "#1e2841"
        palette.base: "white"; palette.window: "white"; palette.windowText: "#1e2841"
        palette.highlight: "#5149dd"; palette.highlightedText: "white"
        background: Rectangle { radius: 9; color: "#f9fafe"; border.color: "#dfe4ef" }
    }
    RowLayout {
        Text { text: "ChatGPT"; color: "#202a42"; font.pixelSize: 17; font.bold: true }
        Item { Layout.fillWidth: true }
        Text {
            text: panel.translates && panel.defines ? qsTrId("settings.shared")
                  : panel.translates ? qsTrId("settings.translation") : qsTrId("settings.definition")
            color: "#5149dd"; font.pixelSize: 12
        }
    }
    Note { text: qsTrId("chatgpt.plan") }
    Note {
        visible: panel.registered
        text: qsTrId("chatgpt.account")
        font.weight: Font.Medium
    }
    Choice {
        id: picker
        objectName: "chatGptAccounts"
        visible: panel.registered
        enabled: !panel.connection.busy
        model: panel.connection.accounts || []
        currentIndex: Math.max(0, panel.connection.active ?? -1)
        onActivated: index => {
            panel.controller.signInChatGpt(index, false)
            currentIndex = Qt.binding(() => Math.max(0, panel.connection.active ?? -1))
        }
    }
    RowLayout {
        visible: panel.registered && !panel.connection.busy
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
        visible: !!panel.connection.signedIn && !panel.connection.enabled
        text: qsTrId("chatgpt.permission")
    }
    Button {
        id: login
        objectName: "chatGptSignIn"
        visible: !panel.connection.busy && !panel.connection.enabled
        Layout.fillWidth: true
        implicitHeight: panel.mobile ? 48 : 42
        text: panel.connection.signedIn ? qsTrId("chatgpt.enable") : qsTrId("chatgpt.continue")
        contentItem: Text {
            text: login.text; font.pixelSize: 14; color: "white"; font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle { radius: 12; color: login.down ? "#343434" : "#101010" }
        onClicked: panel.controller.signInChatGpt(panel.registered ? picker.currentIndex : -1, !!panel.connection.signedIn)
    }
    RowLayout {
        visible: !!panel.connection.busy
        Note { text: panel.connection.waiting ? qsTrId("chatgpt.wait") : qsTrId("chatgpt.busy") }
        Action {
            visible: !!panel.connection.waiting
            text: qsTrId("offline.cancel")
            onClicked: panel.controller.cancelChatGpt()
        }
    }
    RowLayout {
        visible: !!panel.connection.enabled
        Note { text: qsTrId("settings.model"); font.weight: Font.Medium }
        Action {
            enabled: !panel.connection.busy
            text: qsTrId("quota.refresh")
            onClicked: panel.controller.reloadChatGptModels()
        }
    }
    Choice {
        id: modelChoice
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
    RowLayout {
        visible: !!panel.connection.signedIn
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
        color: "#bd4f30"
    }
}
