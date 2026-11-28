cmake_minimum_required(VERSION 3.21)
project(CyImageLab VERSION 0.2.1 LANGUAGES CXX)

configure_file(cmake/version.hpp.in "${CMAKE_CURRENT_BINARY_DIR}/include/cyimagelab/version.hpp" @ONLY)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(CYIMAGELAB_BUILD_TESTS "Build CyImageLab tests" ${PROJECT_IS_TOP_LEVEL})
option(CYIMAGELAB_WITH_ZXING "Build the ZXing-C++ barcode analyzer" OFF)
option(CYIMAGELAB_WITH_ONNX "Build the dynamic ONNX Runtime adapter" OFF)
option(CYIMAGELAB_WITH_CURL "Build the dynamic libcurl model downloader" OFF)
option(CYIMAGELAB_WITH_JPEG "Build original JPEG coefficient support" OFF)
option(CYIMAGELAB_WITH_OPENCV "Build SIFT-based registration and clone analysis" OFF)
option(CYIMAGELAB_WITH_LIBRAW "Build the dynamic LibRaw sensor adapter" OFF)
option(CYIMAGELAB_WITH_LIBHEIF "Build the dynamic libheif item adapter" OFF)
option(CYIMAGELAB_WITH_VULKAN "Build the Vulkan compute backend for HLSL and GLSL" OFF)
option(CYIMAGELAB_BUILD_APP "Build the standalone CyImageLab desktop application" OFF)

add_library(cyimagelab STATIC
    src/advanced_forensics.cpp
    src/barcode.cpp
    src/curl_fetch.cpp
    src/embedded.cpp
    src/engine.cpp
    src/forensics.cpp
    src/geometric_forensics.cpp
    src/gpu.cpp
    src/heif_images.cpp
    src/image.cpp
    src/jpeg_forensics.cpp
    src/models.cpp
    src/native_tools.cpp
    src/onnx_image.cpp
    src/onnx_runtime.cpp
    src/perceptual_hash.cpp
    src/pixels.cpp
    src/plugins.cpp
    src/raw_sensor.cpp
    src/report.cpp
    src/sensor_consistency.cpp
    src/structure.cpp
    src/tools.cpp
    src/vision.cpp
    src/vulkan_gpu.cpp
    third_party/threatexchange/pdq/cpp/downscaling/downscaling.cpp
    third_party/threatexchange/pdq/cpp/hashing/pdqhashing.cpp
    third_party/threatexchange/pdq/cpp/hashing/torben.cpp
)
add_library(CyImageLab::CyImageLab ALIAS cyimagelab)
if(MSVC)
    set_source_files_properties(
        third_party/threatexchange/pdq/cpp/downscaling/downscaling.cpp
        third_party/threatexchange/pdq/cpp/hashing/pdqhashing.cpp
        PROPERTIES COMPILE_OPTIONS "/wd4244;/wd4305")
endif()
set_target_properties(cyimagelab PROPERTIES
    EXPORT_NAME CyImageLab
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON
)
target_compile_features(cyimagelab PUBLIC cxx_std_20)
target_include_directories(cyimagelab
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_include_directories(cyimagelab SYSTEM PRIVATE third_party/stb third_party/picosha2 third_party/json
    third_party/threatexchange)
if(WIN32)
    target_link_libraries(cyimagelab PRIVATE winhttp)
endif()
if(CYIMAGELAB_WITH_JPEG)
    enable_language(C)
    find_package(JPEG REQUIRED)
    target_sources(cyimagelab PRIVATE src/jpeg_bridge.c)
    target_link_libraries(cyimagelab PRIVATE JPEG::JPEG)
    target_compile_definitions(cyimagelab PRIVATE CYIMAGELAB_WITH_JPEG)
endif()
if(CYIMAGELAB_WITH_OPENCV)
    find_package(OpenCV 4.4 CONFIG REQUIRED COMPONENTS core imgproc features2d calib3d)
    target_link_libraries(cyimagelab PRIVATE opencv_core opencv_imgproc opencv_features2d opencv_calib3d)
    target_compile_definitions(cyimagelab PRIVATE CYIMAGELAB_WITH_OPENCV)
endif()
if(CYIMAGELAB_WITH_ZXING)
    find_package(Threads REQUIRED)
    find_package(ZXing 3 CONFIG REQUIRED)
    target_link_libraries(cyimagelab PRIVATE ZXing::ZXing)
    target_compile_definitions(cyimagelab PRIVATE CYIMAGELAB_WITH_ZXING)
endif()
if(CYIMAGELAB_WITH_ONNX)
    find_path(CYIMAGELAB_ONNX_INCLUDE_DIR onnxruntime_c_api.h
        PATH_SUFFIXES onnxruntime onnxruntime/core/session REQUIRED)
    target_include_directories(cyimagelab SYSTEM PRIVATE "${CYIMAGELAB_ONNX_INCLUDE_DIR}")
    target_compile_definitions(cyimagelab PRIVATE CYIMAGELAB_WITH_ONNX)
endif()
if(CYIMAGELAB_WITH_CURL)
    find_path(CYIMAGELAB_CURL_INCLUDE_DIR curl/curl.h REQUIRED)
    target_include_directories(cyimagelab SYSTEM PRIVATE "${CYIMAGELAB_CURL_INCLUDE_DIR}")
    target_compile_definitions(cyimagelab PRIVATE CYIMAGELAB_WITH_CURL)
endif()
if(CYIMAGELAB_WITH_LIBRAW)
    find_path(CYIMAGELAB_LIBRAW_INCLUDE_DIR libraw/libraw.h REQUIRED)
    target_include_directories(cyimagelab SYSTEM PRIVATE "${CYIMAGELAB_LIBRAW_INCLUDE_DIR}")
    target_compile_definitions(cyimagelab PRIVATE CYIMAGELAB_WITH_LIBRAW)
endif()
if(CYIMAGELAB_WITH_LIBHEIF)
    find_path(CYIMAGELAB_LIBHEIF_INCLUDE_DIR libheif/heif.h REQUIRED)
    target_include_directories(cyimagelab SYSTEM PRIVATE "${CYIMAGELAB_LIBHEIF_INCLUDE_DIR}")
    target_compile_definitions(cyimagelab PRIVATE CYIMAGELAB_WITH_LIBHEIF)
endif()
if(CYIMAGELAB_WITH_VULKAN)
    find_package(Vulkan REQUIRED)
    target_link_libraries(cyimagelab PRIVATE Vulkan::Vulkan)
    target_compile_definitions(cyimagelab PRIVATE CYIMAGELAB_WITH_VULKAN)
    if(WIN32 AND MSVC)
        target_link_libraries(cyimagelab PRIVATE delayimp)
        target_link_options(cyimagelab INTERFACE /DELAYLOAD:vulkan-1.dll)
    endif()
endif()
if(CMAKE_DL_LIBS)
    target_link_libraries(cyimagelab PRIVATE ${CMAKE_DL_LIBS})
endif()
if(MSVC)
    target_compile_options(cyimagelab PRIVATE /W4 /utf-8 $<$<COMPILE_LANGUAGE:CXX>:/permissive->)
else()
    target_compile_options(cyimagelab PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(CYIMAGELAB_BUILD_TESTS)
    enable_testing()
    add_executable(cyimagelab_tests tests/core.cpp)
    target_link_libraries(cyimagelab_tests PRIVATE CyImageLab::CyImageLab)
    target_compile_definitions(cyimagelab_tests PRIVATE
        $<$<BOOL:${CYIMAGELAB_WITH_JPEG}>:CYIMAGELAB_TEST_JPEG>
        $<$<BOOL:${CYIMAGELAB_WITH_OPENCV}>:CYIMAGELAB_TEST_OPENCV>)
    add_test(NAME cyimagelab.core COMMAND cyimagelab_tests)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        if(CYIMAGELAB_WITH_CURL)
            target_compile_definitions(cyimagelab_tests PRIVATE CYIMAGELAB_TEST_CURL)
        endif()
        add_executable(cyimagelab_process_tests tests/posix_process.cpp)
        target_link_libraries(cyimagelab_process_tests PRIVATE CyImageLab::CyImageLab)
        add_test(NAME cyimagelab.process COMMAND cyimagelab_process_tests)
        set_tests_properties(cyimagelab.process PROPERTIES TIMEOUT 10)
    endif()

    add_library(cyimagelab_test_plugin MODULE tests/plugin_fixture.cpp)
    target_include_directories(cyimagelab_test_plugin PRIVATE include)
    target_compile_features(cyimagelab_test_plugin PRIVATE cxx_std_20)
    target_compile_definitions(cyimagelab_test_plugin PRIVATE CYIL_BUILD_PLUGIN)
    add_executable(cyimagelab_extension_tests tests/extensions.cpp)
    target_link_libraries(cyimagelab_extension_tests PRIVATE CyImageLab::CyImageLab)
    add_test(NAME cyimagelab.plugins COMMAND cyimagelab_extension_tests plugin "$<TARGET_FILE:cyimagelab_test_plugin>")

    set(CYIMAGELAB_TEST_GLSLANG "" CACHE FILEPATH "glslang executable for on-device Vulkan tests")
    if(CYIMAGELAB_WITH_VULKAN AND CYIMAGELAB_TEST_GLSLANG AND WIN32)
        add_test(NAME cyimagelab.vulkan COMMAND cyimagelab_extension_tests gpu "${CYIMAGELAB_TEST_GLSLANG}")
        set_tests_properties(cyimagelab.vulkan PROPERTIES TIMEOUT 90)
    endif()
endif()

set(cyimagelab_cmake_dir "${CMAKE_INSTALL_LIBDIR}/cmake/CyImageLab")
configure_package_config_file(cmake/CyImageLabConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/CyImageLabConfig.cmake"
    INSTALL_DESTINATION "${cyimagelab_cmake_dir}"
)
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/CyImageLabConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY ExactVersion
)
install(TARGETS cyimagelab EXPORT CyImageLabTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(DIRECTORY include/ DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/include/cyimagelab/version.hpp" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/cyimagelab")
install(EXPORT CyImageLabTargets NAMESPACE CyImageLab:: DESTINATION "${cyimagelab_cmake_dir}")
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/CyImageLabConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/CyImageLabConfigVersion.cmake"
    DESTINATION "${cyimagelab_cmake_dir}"
)
install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION "${CMAKE_INSTALL_DATADIR}/CyImageLab")
install(FILES workers/local_models.py DESTINATION "${CMAKE_INSTALL_DATADIR}/CyImageLab/workers")
install(DIRECTORY workers/catnet workers/region_models DESTINATION "${CMAKE_INSTALL_DATADIR}/CyImageLab/workers"
    PATTERN "__pycache__" EXCLUDE)
install(FILES models/vision-catalog.json DESTINATION "${CMAKE_INSTALL_DATADIR}/CyImageLab/models")
install(FILES third_party/stb/LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/CyImageLab/licenses" RENAME stb.txt)
install(FILES third_party/picosha2/LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/CyImageLab/licenses" RENAME PicoSHA2.txt)
install(FILES third_party/json/LICENSE.MIT DESTINATION "${CMAKE_INSTALL_DATADIR}/CyImageLab/licenses" RENAME nlohmann-json.txt)
install(FILES third_party/threatexchange/LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/CyImageLab/licenses" RENAME PDQ.txt)

if(CYIMAGELAB_BUILD_APP)
    add_subdirectory(app)
endif()
