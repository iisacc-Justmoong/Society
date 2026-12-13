# The account overlay uses iiGUI's external NSView, UIView or HWND surface.
# Other platforms retain the isolated legacy view until they have a host.
function(society_native_account_enabled result)
    if(WIN32 OR APPLE)
        set(${result} TRUE PARENT_SCOPE)
    else()
        set(${result} FALSE PARENT_SCOPE)
    endif()
endfunction()

# The transition presenter hands an existing QML AccountViews object to the
# native overlay. Native-only applications compose their account view directly
# and do not have, or need, the legacy Quick component.
function(society_legacy_account_presenter_enabled result legacy_qml)
    society_native_account_enabled(_has_host)
    if(_has_host AND legacy_qml)
        set(${result} TRUE PARENT_SCOPE)
    else()
        set(${result} FALSE PARENT_SCOPE)
    endif()
endfunction()
