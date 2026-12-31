set_source_files_properties(qml/MobileStyle.qml qml/DesktopStyle.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set(views
    qml/MobileStyle.qml qml/DesktopStyle.qml qml/PanelControls.qml
    qml/Preferences.qml
    qml/SettingsDraft.qml qml/SettingsControls.qml
    qml/TranslationLanguages.qml qml/LanguageChoice.qml qml/LanguageSearch.qml qml/LanguageMenu.qml
    qml/ServiceSelection.qml qml/CredentialSettings.qml qml/TranslationSettings.qml
    qml/VectorSettings.qml
    qml/Setup.qml
    qml/ChatGptPanel.qml
    qml/OfflinePanel.qml
    qml/SystemSettings.qml
    qml/PreprocessingSettings.qml
    qml/UsageData.qml qml/GlossaryView.qml qml/GlossarySenses.qml
    qml/HistoryView.qml qml/HistoryPreview.qml
    qml/DictionaryView.qml
    qml/ResultBody.qml
)
set(mobile_views
    qml/Mobile.qml qml/MobileFlow.qml qml/MobileButton.qml qml/MobileIcon.qml qml/MobileSheet.qml
    qml/MobilePaper.qml qml/MobileTarget.qml qml/MobileHome.qml qml/MobileCrop.qml
    qml/MobileResult.qml qml/ImageSelection.qml
    qml/MobileDashboard.qml qml/MobileGlossary.qml qml/MobileGlossaryEditor.qml
    qml/MobileUsage.qml qml/MobileQuota.qml
    qml/MobileHistory.qml qml/MobileHistorySettings.qml
)
if(ANDROID)
    list(APPEND views ${mobile_views})
    # The only mobile image asset is the setup logo. PNG is built into QtGui.
    set(icon underlined.png)
else()
    set(icon underlined.svg)
    set(UNDERLINED_MOBILE_VIEWS "${mobile_views}" PARENT_SCOPE)
    list(APPEND views qml/Main.qml qml/Dashboard.qml qml/UsagePanel.qml qml/QuotaPanel.qml
        qml/GlossaryPanel.qml qml/HistoryPanel.qml
        qml/ShortcutSettings.qml qml/Selection.qml qml/Result.qml)
endif()
foreach(view IN LISTS views)
    get_filename_component(name "${view}" NAME)
    set_source_files_properties("${view}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
qt_add_qml_module(underlined_ui STATIC
    URI Underlined
    VERSION 1.0
    QML_FILES ${views}
    RESOURCES ${icon}
    SOURCES
        controller.h controller.cpp resultmodel.h
        translationtext.h translationtext.cpp
        textreveal.h textreveal.cpp
        settings.h settings.cpp
        settingspatch.h settingspatch.cpp
        settingsflow.h settingsflow.cpp
        historyflow.h historyflow.cpp
        glossaryflow.h glossaryflow.cpp
        presets.h presets.cpp
        credentials.h credentials.cpp
        usagetracker.h usagetracker.cpp
        uimodels.h uimodels.cpp
        languages.h languages.cpp
)
include("${PROJECT_SOURCE_DIR}/cmake/SetupPresets.cmake")
qt_add_resources(underlined_ui languages
    PREFIX "/"
    FILES i18n/languages.json i18n/zh-CN.json i18n/en.json
)
target_include_directories(underlined_ui PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(underlined_ui PUBLIC underlined_core Qt6::Quick Qt6::QuickControls2
    PRIVATE underlined_storage Qt6::Concurrent)
