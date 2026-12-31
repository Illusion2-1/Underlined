pragma ComponentBehavior: Bound
import QtQuick

SettingsControls.Choice {
    id: choice
    searchable: true
    popup: LanguageMenu { field: choice }
}
