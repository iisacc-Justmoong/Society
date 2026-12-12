# The native Storage gallery embeds the SDK LVUI view on every iiGUI host.
find_package(iiPhotoLibraryPresentation 0.1 CONFIG REQUIRED)
if(NOT EXISTS "${iiPhotoLibraryPresentation_VIEWS_DIR}/PhotosView.lvui" OR
   NOT EXISTS "${iiPhotoLibraryPresentation_STRINGS_DIR}/en.json" OR
   NOT EXISTS "${iiPhotoLibraryPresentation_STRINGS_DIR}/ko.json")
    message(FATAL_ERROR "The selected photo presentation package lacks the LVUI view or strings")
endif()
lvui_generate(NAME PhotosView SOURCE "${iiPhotoLibraryPresentation_VIEWS_DIR}/PhotosView.lvui"
    FRAMEWORK iiGUI INCLUDES iiPhotoLibrary/PhotoViewModel.h OUTPUT_VARIABLE _society_native_photo_view)
lvui_generate(NAME StoragePhotos SOURCE App/Society/Native/StoragePhotos.lvui
    FRAMEWORK iiGUI INCLUDES iiPhotoLibrary/PhotoViewModel.h NativePhotoGalleryControls.h
    OUTPUT_VARIABLE _society_storage_photos_view)
foreach(locale IN ITEMS en ko)
    set_source_files_properties("${iiPhotoLibraryPresentation_STRINGS_DIR}/${locale}.json"
        PROPERTIES QT_RESOURCE_ALIAS "${locale}.json")
endforeach()
qt_add_resources(Society nativePhotoStrings PREFIX "/iiPhotoLibrary/native-strings"
    FILES "${iiPhotoLibraryPresentation_STRINGS_DIR}/en.json" "${iiPhotoLibraryPresentation_STRINGS_DIR}/ko.json")
target_sources(Society PRIVATE
    App/Society/Native/NativePhotoView.h App/Society/Native/NativePhotoView.cpp
    App/Society/Native/NativePhotoGalleryControls.h
    App/Society/Native/NativePhotoPreparation.h App/Society/Native/NativePhotoPreparation.cpp
    App/Society/Native/NativePhotoLibrary.h App/Society/Native/NativePhotoLibrary.cpp
    App/Society/Native/NativeStorageServices.h App/Society/Native/NativeStorageServices.cpp
    "${_society_native_photo_view}" "${_society_storage_photos_view}")
if(APPLE AND NOT IOS)
    target_sources(Society PRIVATE App/Society/Native/NativePhotoAuthorizationMac.mm)
    target_link_libraries(Society PRIVATE "-framework Photos")
else()
    target_sources(Society PRIVATE App/Society/Native/NativePhotoAuthorization.cpp)
endif()
target_link_libraries(Society PRIVATE iiPhotoLibrary::iiPhotoLibrary iiPhotoLibrary::Presentation LVUI::Native iiGUI::iiGUI Qt6::Gui Qt6::Concurrent)
target_include_directories(Society PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/App" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(Society PRIVATE SOCIETY_NATIVE_STORAGE_PHOTOS=1)

if(BUILD_TESTING)
    add_executable(SocietyStoragePhotosViewTests tests/storage_photos_view.cpp "${_society_storage_photos_view}")
    target_include_directories(SocietyStoragePhotosViewTests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/App/Society/Native" "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(SocietyStoragePhotosViewTests PRIVATE iiPhotoLibrary::Presentation LVUI::Native iiGUI::iiGUI)
    add_test(NAME Society.StoragePhotosView COMMAND SocietyStoragePhotosViewTests)
endif()
