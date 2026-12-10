# Prefer a product-local compatible runtime when one has been prepared.
# Explicit caller-selected packages always take precedence.
function(society_use_local_macos_runtime_packages root)
    if(NOT APPLE OR NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        return()
    endif()
    # The AOT compiler, headers and native library are one versioned unit.
    # Prefer the product-local package when it contains the Storage editing
    # contract; never override an explicitly selected LVUI component.
    set(lvui_root "${root}/LVUI-rows-stage")
    if(EXISTS "${lvui_root}/lib/cmake/LVUI/LVUIConfig.cmake" AND
            EXISTS "${lvui_root}/bin/lvui-compile" AND
            EXISTS "${lvui_root}/include/LVUI/EditCommand.h" AND
            NOT DEFINED LVUI_DIR AND NOT DEFINED SOCIETY_NAV_LVUI_DIR AND
            NOT DEFINED SOCIETY_NATIVE_LVUI_DIR AND NOT DEFINED LVUI_HOST_COMPILER)
        set(LVUI_DIR "${lvui_root}/lib/cmake/LVUI" CACHE PATH "Society matching LVUI package" FORCE)
        set(SOCIETY_NAV_LVUI_DIR "${LVUI_DIR}" CACHE PATH "Society navigation LVUI package" FORCE)
        set(SOCIETY_NATIVE_LVUI_DIR "${LVUI_DIR}" CACHE PATH "Society helper LVUI package" FORCE)
        set(LVUI_HOST_COMPILER "${lvui_root}/bin/lvui-compile" CACHE FILEPATH "Society matching LVUI compiler" FORCE)
    endif()
    # A staged iiGUI rebuilt against this product's Core must be selected as a
    # unit, including the helper tools and codec packages. Explicit caller
    # choices remain authoritative and are checked by the execution ABI probe.
    set(iigui_root "${root}/iiGUI-core-compatible")
    if("${LVUI_DIR}" STREQUAL "${lvui_root}/lib/cmake/LVUI" AND
            EXISTS "${root}/iiGUI-rows-stage/lib/cmake/iiGUI/iiGUIConfig.cmake")
        set(iigui_root "${root}/iiGUI-rows-stage")
    endif()
    if(EXISTS "${iigui_root}/lib/cmake/iiGUI/iiGUIConfig.cmake" AND
            (NOT DEFINED iiGUI_DIR OR "${iiGUI_DIR}" MATCHES "-NOTFOUND$") AND
            (NOT DEFINED SOCIETY_NAV_IIGUI_PREFIX OR "${SOCIETY_NAV_IIGUI_PREFIX}" MATCHES "-NOTFOUND$"))
        set(SOCIETY_NAV_IIGUI_PREFIX "${iigui_root}" CACHE PATH "Society matching iiGUI package" FORCE)
        if(NOT DEFINED SOCIETY_NATIVE_IIGUI_PREFIX OR "${SOCIETY_NATIVE_IIGUI_PREFIX}" MATCHES "-NOTFOUND$")
            set(SOCIETY_NATIVE_IIGUI_PREFIX "${iigui_root}" CACHE PATH "Society helper iiGUI package" FORCE)
        endif()
        foreach(package IN ITEMS iiGUI iiGUIPainter lunasvg plutovg)
            set(variable "${package}_DIR")
            set(candidate "${iigui_root}/lib/cmake/${package}")
            if(EXISTS "${candidate}/${package}Config.cmake" AND
                    (NOT DEFINED ${variable} OR "${${variable}}" MATCHES "-NOTFOUND$"))
                set(${variable} "${candidate}" CACHE PATH "Society matching ${package} package" FORCE)
            endif()
        endforeach()
    endif()
    # Embedded Society model packages require iiLocalLLM's bounded GGUF range
    # reader. Prefer the matching local package while retaining an explicitly
    # selected package and the existing fallback for other configurations.
    set(embedded_llm "${root}/iiLocalLLM-embedded-range/lib/cmake/iiLocalLLM")
    if(EXISTS "${embedded_llm}/iiLocalLLMConfig.cmake" AND
            (NOT DEFINED iiLocalLLM_DIR OR "${iiLocalLLM_DIR}" MATCHES "-NOTFOUND$"))
        set(iiLocalLLM_DIR "${embedded_llm}" CACHE PATH "Society embedded-GGUF iiLocalLLM package" FORCE)
    endif()
    foreach(entry IN ITEMS
            "iiLocalDiffusion|iiLocalDiffusion-apple"
            "iiDecision|iiDecision-onnx-free"
            "iiLocalLLM|iiLocalLLM-onnx-free"
            "iiMultimodalAgent|iiMultimodalAgent-onnx-free"
            "iiVoiceOver|iiVoiceOver-onnx-free"
            "iiSocietyContainer|iiSocietyContainer-model-cache"
            "iiSocietyHelper|iiSocietyHelper"
            "iiNetwork|iiNetwork-core-compatible"
            "iiAccountManagerPresentation|iiAccountManager-core-compatible"
            "iiWebServer|iiWebServer-core-compatible"
            "iiPhotoLibrary|iiPhotoLibrary-fileprovider"
            "LVRS|LVRS")
        string(REPLACE "|" ";" parts "${entry}")
        list(GET parts 0 package)
        list(GET parts 1 directory)
        set(variable "${package}_DIR")
        set(candidate "${root}/${directory}/lib/cmake/${package}")
        if(EXISTS "${candidate}/${package}Config.cmake" AND
                (NOT DEFINED ${variable} OR "${${variable}}" MATCHES "-NOTFOUND$"))
            set(${variable} "${candidate}" CACHE PATH "Society local ${package} package" FORCE)
        endif()
    endforeach()
    set(mlx_root "${root}/iiLocalDiffusion-apple")
    if(EXISTS "${mlx_root}/share/cmake/MLX/MLXConfig.cmake" AND
            (NOT DEFINED MLX_DIR OR "${MLX_DIR}" MATCHES "-NOTFOUND$"))
        set(MLX_DIR "${mlx_root}/share/cmake/MLX" CACHE PATH "Society local MLX package" FORCE)
    endif()
    if(EXISTS "${mlx_root}/lib/libmlx.dylib" AND
            (NOT DEFINED MLX_LIBRARY OR "${MLX_LIBRARY}" MATCHES "-NOTFOUND$"))
        set(MLX_LIBRARY "${mlx_root}/lib/libmlx.dylib" CACHE FILEPATH "Society local MLX library" FORCE)
    endif()
    get_filename_component(runtime_parent "${root}" DIRECTORY)
    set(local_runtime "${runtime_parent}/macos-mlx-runtime")
    if(NOT DEFINED SOCIETY_MLX_RUNTIME_DIR AND
            EXISTS "${local_runtime}/libmlx.dylib" AND EXISTS "${local_runtime}/mlx.metallib")
        set(SOCIETY_MLX_RUNTIME_DIR "${local_runtime}" CACHE PATH "Society local matching MLX runtime")
    endif()
endfunction()
