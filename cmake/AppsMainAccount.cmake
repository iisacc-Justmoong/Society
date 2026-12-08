# The 0.1.0 window embeds the SDK's existing account sheet on every supported
# desktop host. Its generated view and catalogues are shared with the legacy
# native presenter without installing or replacing an SDK package.
find_package(iiAccountManagerPresentation 0.2.10 CONFIG REQUIRED)
if(NOT EXISTS "${iiAccountManagerPresentation_VIEWS_DIR}/AccountDialog.lvui" OR
   NOT EXISTS "${iiAccountManagerPresentation_STRINGS_DIR}/en.json" OR
   NOT EXISTS "${iiAccountManagerPresentation_STRINGS_DIR}/ko.json")
    message(FATAL_ERROR "The selected account presentation package lacks the LVUI view or strings")
endif()
lvui_generate(NAME AccountDialog SOURCE "${iiAccountManagerPresentation_VIEWS_DIR}/AccountDialog.lvui"
    FRAMEWORK iiGUI INCLUDES iiAccountManager/AccountViewModel.h OUTPUT_VARIABLE _society_native_account_view)
foreach(locale IN ITEMS en ko)
    set_source_files_properties("${iiAccountManagerPresentation_STRINGS_DIR}/${locale}.json"
        PROPERTIES QT_RESOURCE_ALIAS "${locale}.json")
endforeach()
qt_add_resources(Society nativeAccountStrings PREFIX "/iiAccountManager/native-strings"
    FILES "${iiAccountManagerPresentation_STRINGS_DIR}/en.json" "${iiAccountManagerPresentation_STRINGS_DIR}/ko.json")
target_sources(Society PRIVATE App/Society/Native/AppsAccountAdapter.cpp App/Society/Native/AppsAccountAdapter.h
    App/Society/Native/AppsAccountView.cpp App/Society/Native/AppsAccountView.h "${_society_native_account_view}")
target_link_libraries(Society PRIVATE iiAccountManager::Presentation LVUI::Native iiGUI::iiGUI)
