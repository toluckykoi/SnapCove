add_library(snapcove_clipboard STATIC
    include/snapcove/SnapCoveClipboardTypes.h
    include/snapcove/SnapCoveClipboardStorage.h
    include/snapcove/SnapCoveClipboardCapture.h
    include/snapcove/SnapCoveClipboardPaste.h
    include/snapcove/SnapCoveClipboardHotkeys.h
    include/snapcove/SnapCoveClipboardTransforms.h
    include/snapcove/SnapCoveClipboardScripts.h
    include/snapcove/SnapCoveClipboardService.h
    src/SnapCoveClipboardTypes.cpp
    src/SnapCoveClipboardStorage.cpp
    src/SnapCoveClipboardCapture.cpp
    src/SnapCoveClipboardPaste.cpp
    src/SnapCoveClipboardHotkeys.cpp
    src/SnapCoveClipboardTransforms.cpp
    src/SnapCoveClipboardScripts.cpp
    src/SnapCoveClipboardService.cpp)

target_include_directories(snapcove_clipboard
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_link_libraries(snapcove_clipboard
    PUBLIC
        snapcove_api
        snapcove_core
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Widgets
        Qt6::Sql)

if(WIN32)
    target_link_libraries(snapcove_clipboard PRIVATE user32 ole32 shell32)
elseif(UNIX)
    target_link_libraries(snapcove_clipboard PUBLIC snapcove_platform)
endif()

snapCoveConfigureTarget(snapcove_clipboard)
