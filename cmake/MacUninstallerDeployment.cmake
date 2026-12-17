# Mark only builds containing the worker entry point. The signed capability
# prevents a newer Society from launching an older uninstaller as a worker.
function(society_mark_macos_update_worker target)
    get_target_property(plist "${target}" MACOSX_BUNDLE_INFO_PLIST)
    if(NOT plist OR plist MATCHES "-NOTFOUND$")
        set(plist "${CMAKE_ROOT}/Modules/MacOSXBundleInfo.plist.in")
    endif()
    file(READ "${plist}" contents)
    string(FIND "${contents}" "<dict>" position)
    if(position LESS 0)
        message(FATAL_ERROR "The update worker Info.plist has no root dictionary")
    endif()
    math(EXPR position "${position} + 6")
    string(SUBSTRING "${contents}" 0 ${position} before)
    string(SUBSTRING "${contents}" ${position} -1 after)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/${target}-UpdateWorker.plist.in")
    file(WRITE "${output}" "${before}\n<key>IISaccSocietyUpdateWorker</key><integer>1</integer>\n<key>IISaccSocietyPackageWorker</key><integer>2</integer>\n<key>IISaccSocietyRestartWorker</key><integer>1</integer>\n${after}")
    set_target_properties("${target}" PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${output}")
endfunction()

# iiSDKBuilder wraps the daemon executable as a sibling app after product
# targets are declared. Attach the signed product-gate capability to that
# generated app so the updater can require a daemon that honors the gate.
function(society_mark_macos_product_daemon target)
    if(NOT APPLE OR IOS OR NOT TARGET "${target}")
        return()
    endif()
    get_target_property(plist "${target}" MACOSX_BUNDLE_INFO_PLIST)
    if(NOT plist OR plist MATCHES "-NOTFOUND$")
        set(plist "${CMAKE_ROOT}/Modules/MacOSXBundleInfo.plist.in")
    endif()
    file(READ "${plist}" contents)
    string(FIND "${contents}" "<dict>" position)
    if(position LESS 0)
        message(FATAL_ERROR "The daemon Info.plist has no root dictionary")
    endif()
    math(EXPR position "${position} + 6")
    string(SUBSTRING "${contents}" 0 ${position} before)
    string(SUBSTRING "${contents}" ${position} -1 after)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/${target}-ProductGate.plist.in")
    file(WRITE "${output}" "${before}\n<key>IISaccSocietyPackageGate</key><integer>2</integer>\n${after}")
    set_target_properties("${target}" PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${output}")
endfunction()

# Prepare the independent Uninstaller bundle before iiSDKBuilder packages it.
# The caller supplies tools and signing inputs; selected SDK targets are the
# same dependencies used by the application, so duplicate installed SDKs do
# not decide which runtime is published. This hook never launches the app.
function(society_stage_macos_uninstaller target)
    if(NOT APPLE OR IOS OR SOCIETY_COMPILE_ONLY OR NOT IISDKBUILDER_APP_TREE_ENTRYPOINTS_ONLY)
        return()
    endif()
    cmake_parse_arguments(UNINSTALL "" "PYTHON;DEPLOY_SCRIPT;VERIFY_SCRIPT;MACDEPLOYQT;IDENTITY;ENTITLEMENTS;SQLITE_PLUGIN;SQLITE_RUNTIME;SQLITE_HEADER" "RUNTIME_TARGETS;OPTIONAL_RUNTIME_TARGETS;SEARCH_PATHS" ${ARGN})
    foreach(required IN ITEMS PYTHON DEPLOY_SCRIPT VERIFY_SCRIPT MACDEPLOYQT IDENTITY ENTITLEMENTS)
        if(NOT UNINSTALL_${required})
            message(FATAL_ERROR "Uninstaller deployment requires ${required}")
        endif()
    endforeach()

    set(runtime_arguments)
    set(verify_arguments)
    if(UNINSTALL_SQLITE_PLUGIN OR UNINSTALL_SQLITE_RUNTIME OR UNINSTALL_SQLITE_HEADER)
        foreach(required IN ITEMS SQLITE_PLUGIN SQLITE_RUNTIME SQLITE_HEADER)
            if(NOT UNINSTALL_${required})
                message(FATAL_ERROR "Uninstaller SQLite deployment requires ${required}")
            endif()
        endforeach()
        list(APPEND runtime_arguments --sqlite-plugin "${UNINSTALL_SQLITE_PLUGIN}"
            --sqlite-runtime "${UNINSTALL_SQLITE_RUNTIME}" --sqlite-header "${UNINSTALL_SQLITE_HEADER}")
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS
            "${UNINSTALL_SQLITE_PLUGIN}" "${UNINSTALL_SQLITE_RUNTIME}" "${UNINSTALL_SQLITE_HEADER}")
    endif()
    foreach(runtime IN LISTS UNINSTALL_RUNTIME_TARGETS)
        if(NOT TARGET ${runtime})
            message(FATAL_ERROR "Uninstaller deployment requires target ${runtime}")
        endif()
        get_target_property(runtime_type ${runtime} TYPE)
        if(runtime_type STREQUAL "SHARED_LIBRARY")
            list(APPEND runtime_arguments --library "$<TARGET_FILE:${runtime}>")
            list(APPEND verify_arguments --library "$<TARGET_FILE:${runtime}>")
        endif()
    endforeach()
    foreach(runtime IN LISTS UNINSTALL_OPTIONAL_RUNTIME_TARGETS)
        if(TARGET ${runtime})
            get_target_property(runtime_type ${runtime} TYPE)
            if(runtime_type STREQUAL "SHARED_LIBRARY" OR runtime_type STREQUAL "UNKNOWN_LIBRARY")
                list(APPEND runtime_arguments --library "$<TARGET_FILE:${runtime}>")
            endif()
        endif()
    endforeach()
    foreach(path IN LISTS UNINSTALL_SEARCH_PATHS)
        list(APPEND runtime_arguments --search-path "${path}")
    endforeach()

    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS
        "${UNINSTALL_DEPLOY_SCRIPT}" "${UNINSTALL_VERIFY_SCRIPT}" "${UNINSTALL_ENTITLEMENTS}")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${UNINSTALL_PYTHON}" -B "${UNINSTALL_DEPLOY_SCRIPT}"
            --app "$<TARGET_BUNDLE_DIR:${target}>" --macdeployqt "${UNINSTALL_MACDEPLOYQT}"
            --identity "${UNINSTALL_IDENTITY}" --entitlements "${UNINSTALL_ENTITLEMENTS}"
            --compact --configuration "$<CONFIG>" ${runtime_arguments}
        VERBATIM)
    if(verify_arguments)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${UNINSTALL_PYTHON}" -B "${UNINSTALL_VERIFY_SCRIPT}"
                --app "$<TARGET_BUNDLE_DIR:${target}>" ${verify_arguments}
            VERBATIM)
    endif()
endfunction()
