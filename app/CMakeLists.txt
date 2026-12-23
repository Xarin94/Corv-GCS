qt_add_executable(corv-gcs WIN32 MACOSX_BUNDLE main.cpp TestDriver.h TestDriver.cpp DebugServer.h DebugServer.cpp)

# macOS: an application bundle, what macdeployqt and the DMG need (the CI's
# "Package (macOS)" step); its data root is the per-user folder (DataRoot)
if(APPLE)
    set(CORV_ICNS ${CMAKE_SOURCE_DIR}/packaging/macos/corv-gcs.icns)
    target_sources(corv-gcs PRIVATE ${CORV_ICNS})
    set_source_files_properties(${CORV_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(corv-gcs PROPERTIES
        MACOSX_BUNDLE_GUI_IDENTIFIER ${CORV_APP_ID}
        MACOSX_BUNDLE_BUNDLE_NAME "${CORV_APP_NAME}"
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_ICON_FILE corv-gcs.icns)
endif()

# UI font families (IBM Plex Sans, IBM Plex Mono, B612, fallbacks) and app icons
file(GLOB CORV_FONTS ${CMAKE_SOURCE_DIR}/resources/fonts/*)
file(GLOB CORV_ICONS ${CMAKE_SOURCE_DIR}/resources/icons/*.png)
# SITL default parameters and frame models (sitl-defaults of the Electron version)
file(GLOB CORV_SITL ${CMAKE_SOURCE_DIR}/resources/sitl-defaults/*)
# Vehicle models of the 3D view (models/ next to the installation still wins)
file(GLOB CORV_MODELS ${CMAKE_SOURCE_DIR}/resources/models/*.glb)
# The dictionaries of the interface (Language): a JSON per language, English text -> translation
file(GLOB CORV_I18N ${CMAKE_SOURCE_DIR}/resources/i18n/*.json)
qt_add_resources(corv-gcs "corv_assets"
    PREFIX "/"
    BASE ${CMAKE_SOURCE_DIR}/resources
    FILES ${CORV_FONTS} ${CORV_ICONS} ${CORV_SITL} ${CORV_MODELS} ${CORV_I18N})

target_link_libraries(corv-gcs PRIVATE corv_ui corv_uiplugin corv_gpu corv_gpuplugin Qt6::Quick Qt6::QuickControls2 Qt6::Svg Qt6::Network)

if(WIN32)
    target_sources(corv-gcs PRIVATE ${CMAKE_SOURCE_DIR}/packaging/windows/corv-gcs.rc)
endif()

# ncnn.dll next to the executable (people and vehicles), when the build has it
if(WIN32 AND NCNN_ROOT AND EXISTS "${NCNN_ROOT}/bin/ncnn.dll")
    add_custom_command(TARGET corv-gcs POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${NCNN_ROOT}/bin/ncnn.dll" $<TARGET_FILE_DIR:corv-gcs>)
endif()
# SDL3.dll next to the executable (joystick input), when the build has it
if(TARGET SDL3::SDL3)
    add_custom_command(TARGET corv-gcs POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:corv-gcs>)
endif()

if(ANDROID)
    # The package sources: manifest and icon of packaging/android, and the bundled LTE
    # cells as assets (read as assets:/celldb, LteController). Copied at configure time:
    # a change to packaging/android wants a new cmake run.
    set(CORV_ANDROID_PKG ${CMAKE_CURRENT_BINARY_DIR}/android-package)
    file(REMOVE_RECURSE ${CORV_ANDROID_PKG})
    file(COPY ${CMAKE_SOURCE_DIR}/packaging/android/ DESTINATION ${CORV_ANDROID_PKG})
    file(COPY ${CMAKE_SOURCE_DIR}/resources/celldb DESTINATION ${CORV_ANDROID_PKG}/assets)
    file(COPY ${CMAKE_SOURCE_DIR}/LICENSE DESTINATION ${CORV_ANDROID_PKG}/assets)   # with THIRD-PARTY-NOTICES.txt
    math(EXPR CORV_VERSION_CODE "${PROJECT_VERSION_MAJOR} * 10000 + ${PROJECT_VERSION_MINOR} * 100 + ${PROJECT_VERSION_PATCH}")
    set_target_properties(corv-gcs PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR ${CORV_ANDROID_PKG}
        QT_ANDROID_PACKAGE_NAME ${CORV_APP_ID}
        QT_ANDROID_APP_NAME "${CORV_APP_NAME}"
        QT_ANDROID_VERSION_NAME ${CORV_VERSION_FULL}
        QT_ANDROID_VERSION_CODE ${CORV_VERSION_CODE}
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_TARGET_SDK_VERSION 36)
    # TLS for every https download (Qt loads them by name) and the cellular link's crypto
    if(EXISTS "${CORV_OPENSSL_ANDROID}/lib/libssl_3.so")
        set_property(TARGET corv-gcs APPEND PROPERTY QT_ANDROID_EXTRA_LIBS
            "${CORV_OPENSSL_ANDROID}/lib/libcrypto_3.so" "${CORV_OPENSSL_ANDROID}/lib/libssl_3.so")
    else()
        message(WARNING "No OpenSSL for Android (tools/build-openssl-android.sh): no https, no cellular link")
    endif()
else()
    # The LTE cells shipped with the application (cell database, CellDb): celldb/ next to
    # the executable, 10 MB that are mapped from disk when needed rather than compiled in
    add_custom_command(TARGET corv-gcs POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/resources/celldb $<TARGET_FILE_DIR:corv-gcs>/celldb
        COMMENT "Copying the bundled LTE cells")
endif()
