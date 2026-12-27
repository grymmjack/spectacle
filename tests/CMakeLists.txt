include_directories(${PROJECT_SOURCE_DIR}/src)

SET(FILENAME_TEST_SRCS
    FilenameTest.cpp
    ../src/ShortcutActions.cpp
    ../src/ExportManager.cpp
    ../src/Platforms/ImagePlatform.cpp
    ../src/Platforms/VideoPlatform.cpp
)

ecm_qt_declare_logging_category(FILENAME_TEST_SRCS
    HEADER spectacle_debug.h
    IDENTIFIER SPECTACLE_LOG
    CATEGORY_NAME spectacle
    DESCRIPTION "spectacle (general)"
    EXPORT SPECTACLE
)

kconfig_add_kcfg_files(FILENAME_TEST_SRCS GENERATE_MOC ${PROJECT_SOURCE_DIR}/src/Gui/SettingsDialog/settings.kcfgc)

ecm_add_test(
    ${FILENAME_TEST_SRCS}
    TEST_NAME "filename_test"
    LINK_LIBRARIES  Qt::Test
        Qt::PrintSupport Qt::Qml KF6::I18n KF6::ConfigCore KF6::GlobalAccel KF6::KIOCore KF6::WindowSystem KF6::XmlGui KF6::GuiAddons KF6::PrisonScanner
)

ecm_add_test(
    ScrollStitcherTest.cpp
    ../src/ScrollStitcher.cpp
    TEST_NAME "scroll_stitcher_test"
    LINK_LIBRARIES Qt::Test Qt::Gui ${OpenCV_LIBRARIES}
)
target_compile_options(scroll_stitcher_test PRIVATE -fexceptions)
target_include_directories(scroll_stitcher_test PRIVATE ${OpenCV_INCLUDE_DIRS})

set(MAGNIFIER_TEST_SRCS
    MagnifierTest.cpp
    ../src/Geometry.cpp
    ../src/Gui/Annotations/AnnotationDocument.cpp
    ../src/Gui/Annotations/AnnotationTool.cpp
    ../src/Gui/Annotations/EffectUtils.cpp
    ../src/Gui/Annotations/History.cpp
    ../src/Gui/Annotations/QmlPainterPath.cpp
    ../src/Gui/Annotations/Traits.cpp
    ../src/Platforms/VideoPlatform.cpp
)
ecm_qt_declare_logging_category(MAGNIFIER_TEST_SRCS
    HEADER spectacle_debug.h
    IDENTIFIER SPECTACLE_LOG
    CATEGORY_NAME spectacle
)
kconfig_add_kcfg_files(MAGNIFIER_TEST_SRCS GENERATE_MOC ${PROJECT_SOURCE_DIR}/src/Gui/SettingsDialog/settings.kcfgc)
ecm_add_test(
    ${MAGNIFIER_TEST_SRCS}
    TEST_NAME "magnifier_test"
    LINK_LIBRARIES Qt::Test Qt::Quick Qt::GuiPrivate KF6::I18n KF6::ConfigGui KF6::WindowSystem KF6::GlobalAccel KF6::XmlGui ${OpenCV_LIBRARIES}
)
target_compile_options(magnifier_test PRIVATE -fexceptions)
target_include_directories(magnifier_test PRIVATE ${OpenCV_INCLUDE_DIRS}
    ${PROJECT_SOURCE_DIR}/src/Gui ${PROJECT_SOURCE_DIR}/src/Gui/Annotations ${PROJECT_SOURCE_DIR}/src/Platforms)
set_tests_properties(magnifier_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(
    TallPngWriterTest.cpp
    ../src/TallPngWriter.cpp
    TEST_NAME "tall_png_writer_test"
    LINK_LIBRARIES Qt::Test Qt::Gui ZLIB::ZLIB
)
