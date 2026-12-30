import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

QtObject {
    component Action: Button {
        id: action
        property bool primary: false
        property bool danger: false
        implicitHeight: 36
        horizontalPadding: 14
        opacity: enabled ? 1 : 0.45
        background: Rectangle {
            radius: 9
            color: action.primary ? (action.hovered ? "#433acb" : "#5149dd")
                                  : action.hovered ? "#f1f0ff" : "white"
            border.color: action.primary || action.visualFocus ? "#5149dd" : "#dfe4ef"
        }
        contentItem: Text {
            text: action.text; textFormat: Text.PlainText; elide: Text.ElideRight
            font.pixelSize: 13; font.weight: Font.DemiBold
            color: action.primary ? "white" : action.danger ? "#b53946" : "#5149dd"
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
    }

    component Field: TextField {
        id: field
        Layout.fillWidth: true
        implicitHeight: 38
        leftPadding: 12; selectByMouse: true
        color: "#202a42"; placeholderTextColor: "#8590a6"
        background: Rectangle {
            radius: 9; color: "#f9fafe"; border.color: field.activeFocus ? "#5149dd" : "#dfe4ef"
        }
    }
}
