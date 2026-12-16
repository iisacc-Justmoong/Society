# Workspace-wide contract: one application bundle per product, all helpers/tests
# are ordinary executables. Ordinary builds share an output slot; iiSDKBuilder
# gives each isolated build tree its own application output and platform marker.
option(SOCIETY_IOS_STORE_ARCHIVE "Permit the iOS application to be installed into an Xcode archive" OFF)
function(product_plain_executables directory application)
    # Dynamic macOS QML deployment scans only the authored QML directory in the
    # deployer; Qt's default scan of the repository also crawls historical builds.
    if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS" AND TARGET Qt6::Qml AND TARGET "${application}")
        get_target_property(qml_type Qt6::Qml TYPE)
        if(qml_type STREQUAL "SHARED_LIBRARY")
            set_property(TARGET "${application}" PROPERTY QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
        endif()
    endif()
    get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS targets)
        get_target_property(type "${target}" TYPE)
        if(type STREQUAL "EXECUTABLE" AND NOT target STREQUAL application)
            get_target_property(product_type "${target}" XCODE_PRODUCT_TYPE)
            if(product_type STREQUAL "com.apple.product-type.app-extension")
                # A signed .appex needs its Info.plist and is not another .app.
                continue()
            endif()
            set_target_properties("${target}" PROPERTIES MACOSX_BUNDLE FALSE)
            if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
                set_property(TARGET "${target}" PROPERTY QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
            endif()
        endif()
    endforeach()
    get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    foreach(child IN LISTS children)
        product_plain_executables("${child}" "${application}")
    endforeach()
endfunction()

function(product_single_app application output)
    if(NOT APPLE OR NOT TARGET "${application}")
        return()
    endif()
    if(IISDKBUILDER_APP_TREE_ENTRYPOINTS_ONLY)
        # Builder redirects the app into this binary tree. A shared source-tree
        # marker would let another isolated kit invalidate or delete its output.
        set(marker "${CMAKE_BINARY_DIR}/.iisdkbuilder-app-platform")
    else()
        set(marker "${CMAKE_SOURCE_DIR}/build/.single-app-platform")
    endif()
    set(platform "${CMAKE_SYSTEM_NAME}|${CMAKE_OSX_SYSROOT}|${CMAKE_OSX_ARCHITECTURES}")
    if(IS_SYMLINK "${marker}")
        message(FATAL_ERROR "The Apple platform marker must not be a symbolic link.")
    endif()
    if(IISDKBUILDER_APP_TREE_ENTRYPOINTS_ONLY AND NOT EXISTS "${marker}")
        get_target_property(name "${application}" OUTPUT_NAME)
        if(NOT name)
            set(name "${application}")
        endif()
        set(existing_bundle "${CMAKE_BINARY_DIR}/iiSDKBuilderApps/${name}.app")
        if(EXISTS "${existing_bundle}" OR IS_SYMLINK "${existing_bundle}")
            # A tree produced before isolated markers has no trustworthy
            # per-tree platform identity. Do not adopt or remove its bundle.
            message(FATAL_ERROR "Existing Builder bundle has no isolated platform marker; use a new build tree and preserve the bundle.")
        endif()
    endif()
    if(EXISTS "${marker}")
        file(READ "${marker}" previous)
        if(NOT previous STREQUAL platform)
            # The output may be in use or contain prior build evidence. Never
            # delete it when a different platform attempts to reuse this slot.
            message(FATAL_ERROR "Another Apple platform owns this output; use a separate build tree and preserve the existing bundle.")
        endif()
    endif()
    file(WRITE "${marker}" "${platform}")
    add_custom_target("${application}OutputPlatform"
        COMMAND "${CMAKE_COMMAND}" "-DMARKER=${marker}" "-DEXPECTED=${platform}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/CheckPlatform.cmake" VERBATIM)
    add_dependencies("${application}" "${application}OutputPlatform")
    product_plain_executables("${CMAKE_SOURCE_DIR}" "${application}")
    set_target_properties("${application}" PROPERTIES
        MACOSX_BUNDLE TRUE
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/build/${output}$<0:>")
    foreach(config IN ITEMS Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER "${config}" upper)
        set_property(TARGET "${application}" PROPERTY RUNTIME_OUTPUT_DIRECTORY_${upper}
            "${CMAKE_SOURCE_DIR}/build/${output}")
    endforeach()
    # Ordinary builds keep a single app output. The iOS store archive is the
    # explicit exception: Xcode must install the main app into its archive,
    # while the embedded extensions keep their own skip-install settings.
    set_target_properties("${application}" PROPERTIES
        XCODE_ATTRIBUTE_CONFIGURATION_BUILD_DIR "${CMAKE_SOURCE_DIR}/build/${output}")
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS" AND SOCIETY_IOS_STORE_ARCHIVE)
        set_target_properties("${application}" PROPERTIES
            XCODE_ATTRIBUTE_INSTALL_PATH "$(LOCAL_APPS_DIR)"
            XCODE_ATTRIBUTE_SKIP_INSTALL NO)
    else()
        set_target_properties("${application}" PROPERTIES
            XCODE_ATTRIBUTE_DEPLOYMENT_LOCATION NO
            XCODE_ATTRIBUTE_SKIP_INSTALL YES)
    endif()
endfunction()

function(product_deploy_app application qml)
    cmake_parse_arguments(PARSE_ARGV 2 DEPLOY "COMPACT" "QUICK_STYLE" "EMBEDDED_RESOURCES_MODULES;RUNTIME_PLUGINS")
    if(NOT APPLE OR CMAKE_SYSTEM_NAME STREQUAL "iOS" OR NOT TARGET "${application}")
        return()
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    find_program(product_macdeployqt macdeployqt HINTS "${Qt6_DIR}/../../../bin" REQUIRED)
    set(deployer "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/deploy_macos.py")
    set(args)
    if(DEPLOY_COMPACT)
        list(APPEND args --compact --configuration "$<CONFIG>")
    endif()
    if(DEPLOY_QUICK_STYLE)
        list(APPEND args --quick-style "${DEPLOY_QUICK_STYLE}")
    endif()
    foreach(module IN LISTS DEPLOY_EMBEDDED_RESOURCES_MODULES)
        list(APPEND args --embedded-resources-module "${module}")
    endforeach()
    foreach(plugin IN LISTS DEPLOY_RUNTIME_PLUGINS)
        list(APPEND args --runtime-plugin "${plugin}")
    endforeach()
    if(qml)
        list(APPEND args --qml-dir "${CMAKE_SOURCE_DIR}/${qml}")
    endif()
    foreach(path IN ITEMS "${LVRS_QML_IMPORT_PATH}" "${iiAccountManager_QML_IMPORT_PATH}" "${CMAKE_BINARY_DIR}")
        if(path)
            list(APPEND args --qml-import "${path}")
        endif()
    endforeach()
    get_property(imported DIRECTORY "${CMAKE_SOURCE_DIR}" PROPERTY IMPORTED_TARGETS)
    foreach(dependency IN LISTS imported)
        get_target_property(type "${dependency}" TYPE)
        if(type STREQUAL "SHARED_LIBRARY")
            list(APPEND args --library "$<TARGET_FILE:${dependency}>")
        endif()
    endforeach()
    set_property(TARGET "${application}" APPEND PROPERTY LINK_DEPENDS "${deployer}")
    add_custom_command(TARGET "${application}" POST_BUILD
        COMMAND "${Python3_EXECUTABLE}" -B "${deployer}"
            --app "$<TARGET_BUNDLE_DIR:${application}>" --macdeployqt "${product_macdeployqt}"
            --lock-dir "${CMAKE_SOURCE_DIR}/resources/.state/deploy-locks" ${args}
        VERBATIM)
endfunction()
