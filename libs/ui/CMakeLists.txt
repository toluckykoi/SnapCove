add_library(snapcove_ui STATIC
    include/snapcove/SnapCoveSelectionController.h
    include/snapcove/SnapCoveSelectionHistory.h
    include/snapcove/SnapCoveNavigationCursor.h
    include/snapcove/SnapCoveShotHistoryKeys.h
    include/snapcove/SnapCoveOverlayWindow.h
    include/snapcove/SnapCoveOverlayManager.h
    include/snapcove/SnapCoveOverlayService.h
    include/snapcove/SnapCoveSafeForeground.h
    include/snapcove/SnapCoveOutputService.h
    include/snapcove/SnapCoveCopyFile.h
    include/snapcove/SnapCoveAsyncCopy.h
    include/snapcove/SnapCoveSettingsDialog.h
    include/snapcove/SnapCoveSettingsHost.h
    include/snapcove/SnapCoveHistoryDialog.h
    include/snapcove/SnapCoveQuickPasteWindow.h
    include/snapcove/SnapCovePreviewHtml.h
    include/snapcove/SnapCoveClipEditorDialog.h
    include/snapcove/SnapCoveFirstRunDialog.h
    include/snapcove/SnapCoveThemeService.h
    include/snapcove/SnapCoveUiTheme.h
    include/snapcove/SnapCoveUiDiagnostics.h
    include/snapcove/SnapCoveToolTip.h
    include/snapcove/SnapCovePopupLayer.h
    include/snapcove/SnapCovePopupComboBox.h
    include/snapcove/SnapCoveAnnotationScene.h
    include/snapcove/SnapCoveAnnotationCommands.h
    include/snapcove/SnapCoveAnnotationView.h
    include/snapcove/SnapCoveAnnotationDocument.h
    include/snapcove/SnapCoveAnnotationIcons.h
    include/snapcove/SnapCoveAnnotationToolBar.h
    include/snapcove/SnapCoveActionsBarGeometry.h
    include/snapcove/SnapCoveAnnotationPropertyPanel.h
    include/snapcove/SnapCoveEditorWindow.h
    include/snapcove/SnapCoveEditorService.h
    include/snapcove/SnapCoveInlineHost.h
    include/snapcove/SnapCoveLongShotMatcher.h
    include/snapcove/SnapCoveLongShotStitcher.h
    include/snapcove/SnapCoveLongShotEncoder.h
    include/snapcove/SnapCoveLongShotWindow.h
    include/snapcove/SnapCoveLongShotPreview.h
    include/snapcove/SnapCoveLongShotService.h
    include/snapcove/SnapCoveLongShotTrim.h
    include/snapcove/SnapCoveRecordWindow.h
    include/snapcove/SnapCoveRecordExportDialog.h
    include/snapcove/SnapCoveRecordService.h
    src/SnapCoveSelectionController.cpp
    src/SnapCoveSelectionHistory.cpp
    src/SnapCoveNavigationCursor.cpp
    src/SnapCoveShotHistoryKeys.cpp
    src/SnapCoveOverlayWindow.cpp
    src/SnapCoveOverlayManager.cpp
    src/SnapCoveOverlayService.cpp
    src/SnapCoveSafeForeground.cpp
    src/SnapCoveOutputService.cpp
    src/SnapCoveCopyFile.cpp
    src/SnapCoveAsyncCopy.cpp
    src/SnapCoveSettingsDialog.cpp
    src/SnapCoveSettingsHost.cpp
    src/SnapCoveHistoryDialog.cpp
    src/SnapCoveQuickPasteWindow.cpp
    src/SnapCovePreviewHtml.cpp
    src/SnapCoveClipEditorDialog.cpp
    src/SnapCoveFirstRunDialog.cpp
    src/SnapCoveThemeService.cpp
    src/SnapCoveUiDiagnostics.cpp
    src/SnapCoveToolTip.cpp
    src/SnapCovePopupLayer.cpp
    src/SnapCovePopupComboBox.cpp
    src/SnapCoveAnnotationScene.cpp
    src/SnapCoveAnnotationCommands.cpp
    src/SnapCoveAnnotationView.cpp
    src/SnapCoveAnnotationDocument.cpp
    src/SnapCoveAnnotationIcons.cpp
    src/SnapCoveAnnotationToolBar.cpp
    src/SnapCoveActionsBarGeometry.cpp
    src/SnapCoveAnnotationPropertyPanel.cpp
    src/SnapCoveEditorWindow.cpp
    src/SnapCoveEditorService.cpp
    src/SnapCoveInlineHost.cpp
    src/SnapCoveLongShotMatcher.cpp
    src/SnapCoveLongShotStitcher.cpp
    src/SnapCoveLongShotEncoder.cpp
    src/SnapCoveLongShotWindow.cpp
    src/SnapCoveLongShotPreview.cpp
    src/SnapCoveLongShotService.cpp
    src/SnapCoveLongShotTrim.cpp
    src/SnapCoveRecordWindow.cpp
    src/SnapCoveRecordExportDialog.cpp
    src/SnapCoveRecordService.cpp)

target_include_directories(snapcove_ui
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_link_libraries(snapcove_ui
    PUBLIC
        snapcove_api
        snapcove_core
        snapcove_clipboard
        snapcove_platform
        snapcove_record
        snapcove_translate
        Qt6::Core
        Qt6::Concurrent
        Qt6::Gui
        Qt6::Widgets)

if(WIN32)
    target_link_libraries(snapcove_ui PRIVATE user32)
endif()

if(SNAPCOVE_OPENCV_FOUND)
    target_compile_definitions(snapcove_ui PRIVATE SNAPCOVE_HAVE_OPENCV)
    target_include_directories(snapcove_ui PRIVATE ${OpenCV_INCLUDE_DIRS})
    target_link_libraries(snapcove_ui PRIVATE ${OpenCV_LIBS})
endif()

find_package(Qt6BundledLibpng REQUIRED)
find_package(Qt6BundledLibjpeg REQUIRED)
find_package(Qt6PngPrivate REQUIRED)
find_package(Qt6JpegPrivate REQUIRED)
target_link_libraries(snapcove_ui
    PRIVATE
        Qt6::BundledLibpng
        Qt6::BundledLibjpeg
        Qt6::PngPrivate
        Qt6::JpegPrivate)

snapCoveConfigureTarget(snapcove_ui)
