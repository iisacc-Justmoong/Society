# Forward the parent Apple SDK selection to ExternalProject child caches.
# ExternalProject substitutes LIST_SEPARATOR with a literal semicolon in each
# argument, preserving universal architecture lists as one cache value.
set(SOCIETY_NATIVE_APPLE_LIST_SEPARATOR "__SOCIETY_NATIVE_LIST_SEPARATOR__")

# Return only configure arguments; the caller owns the child projects and must
# use the separator above with ExternalProject_Add. Empty parent values are
# forwarded too, so reconfiguration clears an earlier child cache selection.
function(society_native_apple_platform_cache_args output)
    set(arguments)
    foreach(name IN ITEMS CMAKE_OSX_SYSROOT CMAKE_OSX_ARCHITECTURES CMAKE_OSX_DEPLOYMENT_TARGET)
        set(value "${${name}}")
        string(FIND "${value}" "${SOCIETY_NATIVE_APPLE_LIST_SEPARATOR}" collision)
        if(NOT collision EQUAL -1)
            message(FATAL_ERROR "Apple platform value contains the reserved list separator")
        endif()
        string(REPLACE ";" "${SOCIETY_NATIVE_APPLE_LIST_SEPARATOR}" value "${value}")
        list(APPEND arguments "-D${name}:STRING=${value}")
    endforeach()
    set(${output} "${arguments}" PARENT_SCOPE)
endfunction()
