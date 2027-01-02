project(tests)
include(ECMMarkAsTest)
include(ECMMarkNonGuiExecutable)

set(TEST_SOURCES
    FileSystem_test.cpp
    GZip_test.cpp
    GradleSpecifier_test.cpp
    MojangVersionFormat_test.cpp
    Library_test.cpp
    ResourceFolderModel_test.cpp
    ResourcePackParse_test.cpp
    TexturePackParse_test.cpp
    DataPackParse_test.cpp
    ShaderPackParse_test.cpp
    WorldSaveParse_test.cpp
    ParseUtils_test.cpp
    Task_test.cpp
    INIFile_test.cpp
    JavaVersion_test.cpp
    Packwiz_test.cpp
    Index_test.cpp
    Version_test.cpp
    ModrinthUrl_test.cpp
    MetaComponentParse_test.cpp
    CatPack_test.cpp
    XmlLogs_test.cpp
    Commandline_test.cpp
    OfflineAccount_test.cpp
    SharedPack_test.cpp
    SharedPackArchive_test.cpp
    SharedPackProfile_test.cpp
    GitHubPackService_test.cpp
    LanShare_test.cpp
)

# NOTE(@getchoo): Very funny way of aliasing the Qt generated `main` test functions to respective filenames
# This is required for any test file passed to `create_test_sourcelist()`
foreach(src ${TEST_SOURCES})
    cmake_path(GET src STEM funcName)
    set_source_files_properties(${src} PROPERTIES COMPILE_DEFINITIONS main=${funcName})
    list(APPEND TEST_NAMES ${funcName})
endforeach()

create_test_sourcelist(DRIVER_SOURCES LauncherTests.cpp ${TEST_SOURCES})
add_executable(LauncherTests ${DRIVER_SOURCES})
target_link_libraries(LauncherTests PRIVATE Launcher_logic Qt${QT_VERSION_MAJOR}::Test)

# Add back some stuff ECMAddTests would (https://api.kde.org/ecm/module/ECMAddTests.html)
ecm_mark_as_test(LauncherTests)
# NOTE(@getchoo): This is only for parity with our previous configurations, which all had no GUI
# In the future this might change....and I don't know how to handle it right now. Have fun!
ecm_mark_nongui_executable(LauncherTests)
# "The tests will be build with -DQT_FORCE_ASSERTS to enable assertions in the test executable even for release builds"
target_compile_definitions(LauncherTests PRIVATE QT_FORCE_ASSERTS)

foreach(test ${TEST_NAMES})
    string(REPLACE "_test" "" display_name ${test})
    add_test(NAME ${display_name} COMMAND LauncherTests ${test})
endforeach()

add_executable(MotionSchedulingTests MotionScheduling_test.cpp)
target_link_libraries(MotionSchedulingTests PRIVATE Launcher_logic Qt${QT_VERSION_MAJOR}::Test Qt${QT_VERSION_MAJOR}::Widgets)
target_compile_definitions(MotionSchedulingTests PRIVATE QT_FORCE_ASSERTS)
ecm_mark_as_test(MotionSchedulingTests)
add_test(NAME MotionScheduling COMMAND MotionSchedulingTests)
set_tests_properties(MotionScheduling PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(MotionPerformanceProbe MotionPerformanceProbe.cpp)
target_link_libraries(MotionPerformanceProbe PRIVATE Launcher_logic Qt${QT_VERSION_MAJOR}::Widgets)

add_executable(PackSharingUiTests PackSharingUi_test.cpp)
target_link_libraries(PackSharingUiTests PRIVATE Launcher_logic Qt${QT_VERSION_MAJOR}::Test Qt${QT_VERSION_MAJOR}::Widgets)
target_compile_definitions(PackSharingUiTests PRIVATE QT_FORCE_ASSERTS)
add_test(NAME PackSharingUi COMMAND PackSharingUiTests)
set_tests_properties(PackSharingUi PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
add_executable(SharedPackIntegrationProbe SharedPackIntegrationProbe.cpp)
target_link_libraries(SharedPackIntegrationProbe PRIVATE Launcher_logic Qt${QT_VERSION_MAJOR}::Core)

#[[
# TODO(@getchoo): Use this when we can use CMake 4.4 as our minimum version....one day
discover_tests(
    COMMAND LauncherTests
    DISCOVERY_ARGS -N
    DISCOVERY_MATCH "^(.+)$"
    TEST_NAME "\\1"
    TEST_ARGS "\\1"
)
]]#
