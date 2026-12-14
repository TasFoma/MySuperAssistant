qt_policy(SET QTP0002 NEW)

add_library(msa_mobile_support STATIC
    include/msa/mobile/MobileRuntime.h
    src/MobileRuntime.cpp
)
target_compile_features(msa_mobile_support PUBLIC cxx_std_20)
target_include_directories(msa_mobile_support PUBLIC include)
target_link_libraries(msa_mobile_support PUBLIC msa_client_support msa_ui_mobile)
msa_apply_warnings(msa_mobile_support)

qt_add_executable(msa_mobile
    src/main.cpp
)

target_compile_features(msa_mobile PRIVATE cxx_std_20)
target_link_libraries(msa_mobile PRIVATE msa_mobile_support msa_ui_mobileplugin msa_ui_commonplugin Qt6::Gui)
set_property(TARGET msa_mobile APPEND PROPERTY QT_QML_IMPORT_PATH
    "${PROJECT_BINARY_DIR}/src/ui/common"
    "${PROJECT_BINARY_DIR}/src/ui/mobile"
)
msa_apply_warnings(msa_mobile)

if(ANDROID)
    option(MSA_ANDROID_TEST_PACKAGE "Build an isolated Android package for sport UX acceptance" OFF)
    set(MSA_ANDROID_PACKAGE_ID "org.qtproject.example.msa_mobile")
    set(MSA_ANDROID_APP_LABEL "msa_mobile")
    if(MSA_ANDROID_TEST_PACKAGE)
        set(MSA_ANDROID_PACKAGE_ID "org.mysuperassistant.sportux.qa")
        set(MSA_ANDROID_APP_LABEL "MySuperAssistant Sport QA")
    endif()
    configure_file(AndroidManifest.xml
        "${CMAKE_CURRENT_BINARY_DIR}/android-package/AndroidManifest.xml" @ONLY)
    configure_file("${PROJECT_SOURCE_DIR}/src/infra/platform/android/src/org/mysuperassistant/PlannerAlarmReceiver.java"
        "${CMAKE_CURRENT_BINARY_DIR}/android-package/src/org/mysuperassistant/PlannerAlarmReceiver.java" COPYONLY)
    set_target_properties(msa_mobile PROPERTIES
        QT_ANDROID_PACKAGE_NAME "${MSA_ANDROID_PACKAGE_ID}"
        QT_ANDROID_APP_NAME "${MSA_ANDROID_APP_LABEL}"
    )
    set_property(TARGET msa_mobile PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR
        "${CMAKE_CURRENT_BINARY_DIR}/android-package")
endif()
