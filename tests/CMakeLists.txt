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

ecm_add_test(
    TallPngWriterTest.cpp
    ../src/TallPngWriter.cpp
    TEST_NAME "tall_png_writer_test"
    LINK_LIBRARIES Qt::Test Qt::Gui ZLIB::ZLIB
)
