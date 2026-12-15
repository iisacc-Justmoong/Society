# Supply one coherent iiGUI package family to a native helper's CMake cache.
# The caller owns the prefix; generated arguments remain valid only while the
# selected SDK installation remains unchanged.
function(society_native_iigui_cache_args output prefix)
    if("${prefix}" STREQUAL "")
        message(FATAL_ERROR "A native iiGUI prefix is required")
    endif()
    set(${output}
        "-DiiGUI_DIR=${prefix}/lib/cmake/iiGUI"
        "-DiiGUIPainter_DIR=${prefix}/lib/cmake/iiGUIPainter"
        "-Dlunasvg_DIR=${prefix}/lib/cmake/lunasvg"
        "-Dplutovg_DIR=${prefix}/lib/cmake/plutovg"
        PARENT_SCOPE)
endfunction()
