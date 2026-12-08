find_package(iiAccountManagerQtPresentationBridge 0.2.10 CONFIG REQUIRED)
include(cmake/NativeOverlay.cmake)
target_sources(Society PRIVATE
    App/Society/Native/NativeAccountPresenter.h App/Society/Native/NativeAccountPresenter.cpp
    App/Society/Native/CoreDeadlineScheduler.h App/Society/Native/CoreDeadlineScheduler.cpp
    App/Society/Native/OverlayShutdown.h)
target_include_directories(Society PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/App" "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(Society PRIVATE iiAccountManager::QtPresentationBridge iiAccountManager::Presentation
    LVUI::Native iiGUI::iiGUI Qt6::Gui)
target_compile_definitions(Society PRIVATE SOCIETY_NATIVE_ACCOUNT_PRESENTER=1)
