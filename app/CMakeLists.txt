option(CYIMAGELAB_TEST_CODE_MODE "Exercise Code Mode in the packaged MCP integration test" ON)
foreach(locale "" ".fr")
    configure_file("package/README${locale}.md.in" "${CMAKE_CURRENT_BINARY_DIR}/package/README${locale}.md" @ONLY)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/package/README${locale}.md" DESTINATION . COMPONENT CyImageLabApp)
endforeach()

if(CYIMAGELAB_WITH_ZXING)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/zxing/LICENSE" DESTINATION LICENCES RENAME ZXing-Apache-2.0.txt COMPONENT CyImageLabApp)
endif()

if(NOT WIN32)
    include("${CMAKE_CURRENT_SOURCE_DIR}/linux.cmake")
    return()
endif()

set(CYIMAGELAB_CYUI_SOURCE_DIR "" CACHE PATH "CyUI source checkout")
set(CYIMAGELAB_CYTOOLS_SOURCE_DIR "" CACHE PATH "CyToolsCore checkout containing the Windows wheel")
set(cytools_version "0.14.1+vision.2")
set(CYIMAGELAB_CYTOOLS_WHEEL
    "${CYIMAGELAB_CYTOOLS_SOURCE_DIR}/dist/cytools_core-${cytools_version}-py3-none-win_amd64.whl"
    CACHE FILEPATH "CyToolsCore Windows x64 wheel with native vision providers")
set(CYIMAGELAB_CYTOOLS_PYTHON "${CYIMAGELAB_CYTOOLS_SOURCE_DIR}/.venv/Scripts/python.exe"
    CACHE FILEPATH "Windows x64 CPython environment with the CyToolsCore runtime dependencies")
set(CYIMAGELAB_APP_IMGUI_DIR "${CYIMAGELAB_CYUI_SOURCE_DIR}/third_party/imgui"
    CACHE PATH "Dear ImGui sources with Win32 and Direct3D 11 backends")
if(NOT EXISTS "${CYIMAGELAB_APP_IMGUI_DIR}/backends/imgui_impl_dx11.cpp")
    message(FATAL_ERROR "Set CYIMAGELAB_CYUI_SOURCE_DIR to the CyUI checkout or supply CYIMAGELAB_APP_IMGUI_DIR.")
endif()
if(NOT EXISTS "${CYIMAGELAB_CYTOOLS_WHEEL}" OR NOT EXISTS "${CYIMAGELAB_CYTOOLS_PYTHON}")
    message(FATAL_ERROR "Provide the CyToolsCore ${cytools_version} wheel and build Python environment. See app/README.md.")
endif()

if(NOT TARGET CyImageLab::UI)
    add_subdirectory(../ui ui)
endif()
if(NOT TARGET CyUI::HexView)
    message(FATAL_ERROR "CyImageLab requires CyUI::HexView. Enable HexView in the host's CyUI build.")
endif()

get_filename_component(cymodelhub_local "${CMAKE_CURRENT_SOURCE_DIR}/../../../CyModelHub" ABSOLUTE)
if(NOT EXISTS "${cymodelhub_local}/CMakeLists.txt")
    set(cymodelhub_local "")
endif()
set(CYIMAGELAB_CYMODELHUB_SOURCE_DIR "${cymodelhub_local}" CACHE PATH "CyModelHub source checkout")
if(NOT TARGET CyModelHub::Client)
    function(cyimagelab_add_modelhub_client)
        set(CYMODELHUB_BUILD_SERVICE OFF)
        set(CYMODELHUB_BUILD_APP OFF)
        set(CYMODELHUB_BUILD_TESTS OFF)
        if(CYIMAGELAB_CYMODELHUB_SOURCE_DIR)
            add_subdirectory("${CYIMAGELAB_CYMODELHUB_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/modelhub" EXCLUDE_FROM_ALL)
        else()
            include(FetchContent)
            FetchContent_Declare(CyModelHub
                GIT_REPOSITORY https://github.com/MrMybal/CyModelHub.git
                GIT_TAG bda477b76f563fef6b02213fe630a87530399c9f)
            FetchContent_MakeAvailable(CyModelHub)
            set(CYIMAGELAB_CYMODELHUB_LICENSE "${cymodelhub_SOURCE_DIR}/LICENSE-MIT" PARENT_SCOPE)
        endif()
    endfunction()
    cyimagelab_add_modelhub_client()
endif()
if(CYIMAGELAB_CYMODELHUB_SOURCE_DIR)
    set(CYIMAGELAB_CYMODELHUB_LICENSE "${CYIMAGELAB_CYMODELHUB_SOURCE_DIR}/LICENSE-MIT")
endif()
if(EXISTS "${CYIMAGELAB_CYMODELHUB_LICENSE}")
    install(FILES "${CYIMAGELAB_CYMODELHUB_LICENSE}"
        DESTINATION LICENCES RENAME CyModelHub-Client-MIT.txt COMPONENT CyImageLabApp)
endif()

add_library(cyimagelab_app_services STATIC src/services.cpp src/model_hub.cpp src/windows_images.cpp src/manual.cpp)
target_include_directories(cyimagelab_app_services SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/json")
target_link_libraries(cyimagelab_app_services PUBLIC CyImageLab::CyImageLab
    PRIVATE CyModelHub::Client windowscodecs ole32 crypt32 bcrypt)
add_library(cyimagelab_app_vision STATIC src/vision_bridge.cpp)
target_link_libraries(cyimagelab_app_vision PUBLIC cyimagelab_app_services PRIVATE CyImageLab::UI)

add_executable(cyimagelab_app WIN32 src/main.cpp src/desktop.cpp src/platform.cpp src/installer.cpp src/case_file.cpp src/html_report.cpp src/setup_assistant.cpp src/overview.cpp src/filters.cpp src/shader_lab.cpp src/processing_lab.cpp src/settings.cpp src/toolbox.cpp src/structure_view.cpp
    "${CYIMAGELAB_APP_IMGUI_DIR}/backends/imgui_impl_win32.cpp"
    "${CYIMAGELAB_APP_IMGUI_DIR}/backends/imgui_impl_dx11.cpp")
set_target_properties(cyimagelab_app PROPERTIES OUTPUT_NAME CyImageLab)
target_include_directories(cyimagelab_app SYSTEM PRIVATE "${CYIMAGELAB_APP_IMGUI_DIR}/backends")
target_link_libraries(cyimagelab_app PRIVATE cyimagelab_app_vision CyImageLab::UI CyUI::HexView d3d11 dxgi comdlg32 shell32 shlwapi ole32)

add_executable(cyimagelab_mcp src/mcp.cpp)
set_target_properties(cyimagelab_mcp PROPERTIES OUTPUT_NAME CyImageLabMCP)
target_link_libraries(cyimagelab_mcp PRIVATE cyimagelab_app_services)

add_executable(cyimagelab_worker src/worker.cpp)
set_target_properties(cyimagelab_worker PROPERTIES OUTPUT_NAME CyImageLabWorker)
target_link_libraries(cyimagelab_worker PRIVATE cyimagelab_app_services)

enable_language(RC)
foreach(target cyimagelab_app cyimagelab_mcp cyimagelab_worker)
    get_target_property(resource_name ${target} OUTPUT_NAME)
    set(CYIMAGELAB_RESOURCE_FILENAME "${resource_name}.exe")
    configure_file(version.rc.in "${CMAKE_CURRENT_BINARY_DIR}/${resource_name}.rc" @ONLY)
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${resource_name}.rc")
endforeach()

foreach(target cyimagelab_app cyimagelab_mcp cyimagelab_worker cyimagelab_app_services cyimagelab_app_vision)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive-)
    endif()
endforeach()
if(MINGW)
    target_link_options(cyimagelab_app PRIVATE -municode)
    target_link_options(cyimagelab_mcp PRIVATE -municode)
    target_link_options(cyimagelab_worker PRIVATE -municode)
endif()

if(CYIMAGELAB_BUILD_TESTS)
    add_executable(cyimagelab_app_tests tests/integration.cpp src/case_file.cpp src/html_report.cpp src/filters.cpp src/shader_lab.cpp src/processing_lab.cpp src/structure_view.cpp)
    target_link_libraries(cyimagelab_app_tests PRIVATE cyimagelab_app_vision CyImageLab::UI CyUI::HexView CyModelHub::Client crypt32)
    target_compile_definitions(cyimagelab_app_tests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MINGW)
        target_link_options(cyimagelab_app_tests PRIVATE -municode)
    endif()
    add_test(NAME cyimagelab.app COMMAND cyimagelab_app_tests "$<TARGET_FILE:cyimagelab_app>")
    set_tests_properties(cyimagelab.app PROPERTIES TIMEOUT 30)
    if(CYIMAGELAB_TEST_GLSLANG)
        add_test(NAME cyimagelab.app.shader COMMAND cyimagelab_app_tests --shader "${CYIMAGELAB_TEST_GLSLANG}")
        set_tests_properties(cyimagelab.app.shader PROPERTIES TIMEOUT 120)
    endif()
    add_test(NAME cyimagelab.app.vision COMMAND "${CYIMAGELAB_CYTOOLS_PYTHON}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/vision_fixture.py" "$<TARGET_FILE:cyimagelab_app_tests>")
    add_test(NAME cyimagelab.app.mcp COMMAND "${CYIMAGELAB_CYTOOLS_PYTHON}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/mcp_fixture.py" "$<TARGET_FILE:cyimagelab_mcp>"
        $<$<NOT:$<BOOL:${CYIMAGELAB_TEST_CODE_MODE}>>:--without-code-mode>)
    add_test(NAME cyimagelab.app.native COMMAND "${CYIMAGELAB_CYTOOLS_PYTHON}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/native_host_fixture.py"
        "$<TARGET_FILE_DIR:cyimagelab_mcp>/CyImageLab-data/cytools")
    set_tests_properties(cyimagelab.app.native PROPERTIES TIMEOUT 45)
    set_tests_properties(cyimagelab.app.vision cyimagelab.app.mcp PROPERTIES TIMEOUT 90)
    set(CYIMAGELAB_TEST_CYMODELHUB_SERVICE "" CACHE FILEPATH "CyModelHub service executable for the isolated integration test")
    if(CYIMAGELAB_TEST_CYMODELHUB_SERVICE)
        add_test(NAME cyimagelab.app.modelhub COMMAND "${CYIMAGELAB_CYTOOLS_PYTHON}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/model_hub_fixture.py"
            "$<TARGET_FILE:cyimagelab_app_tests>" "${CYIMAGELAB_TEST_CYMODELHUB_SERVICE}")
        set_tests_properties(cyimagelab.app.modelhub PROPERTIES TIMEOUT 90)
    endif()
endif()

set(engine_data "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(cytools_stage "${CMAKE_CURRENT_BINARY_DIR}/cytools/${cytools_version}")
set(cytools_runtime "${cytools_stage}/runtime")
set(cytools_source "${CMAKE_CURRENT_SOURCE_DIR}/cytools")
set(cytools_redist)
if(MSVC)
    function(cyimagelab_collect_windows_runtime)
        set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
        include(InstallRequiredSystemLibraries)
        set(cytools_redist "${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS}" PARENT_SCOPE)
    endfunction()
    cyimagelab_collect_windows_runtime()
endif()
add_custom_command(OUTPUT "${cytools_stage}/runtime.stamp"
    COMMAND "${CYIMAGELAB_CYTOOLS_PYTHON}" -I "${cytools_source}/stage_runtime.py"
        "${CYIMAGELAB_CYTOOLS_WHEEL}" "${cytools_runtime}" "${cytools_version}" ${cytools_redist}
    COMMAND "${CMAKE_COMMAND}" -E touch "${cytools_stage}/runtime.stamp"
    DEPENDS "${cytools_source}/stage_runtime.py" "${CYIMAGELAB_CYTOOLS_WHEEL}" "${CYIMAGELAB_CYTOOLS_PYTHON}"
        ${cytools_redist}
    VERBATIM)
add_custom_target(cyimagelab_app_data
    COMMAND "${CMAKE_COMMAND}" "-DENGINE_DATA=${engine_data}"
        "-DAPP_DATA=$<TARGET_FILE_DIR:cyimagelab_app>/CyImageLab-data"
        "-DCYTOOLS_SOURCE=${cytools_source}" "-DCYTOOLS_RUNTIME=${cytools_runtime}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/copy_data.cmake"
    DEPENDS "${cytools_stage}/runtime.stamp"
    VERBATIM)
add_dependencies(cyimagelab_app cyimagelab_app_data cyimagelab_worker)
add_dependencies(cyimagelab_mcp cyimagelab_app_data cyimagelab_worker)
if(TARGET cyimagelab_app_tests)
    add_dependencies(cyimagelab_app_tests cyimagelab_app cyimagelab_mcp)
endif()

install(TARGETS cyimagelab_app cyimagelab_mcp cyimagelab_worker
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT CyImageLabApp)
install(DIRECTORY "${engine_data}/Documentation"
    DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT CyImageLabApp)
set(cytools_install "${CMAKE_INSTALL_BINDIR}/CyImageLab-data/cytools")
install(FILES "${cytools_source}/CyTool.json" "${cytools_source}/tool.py"
    "${cytools_source}/AgentGuide.md" "${cytools_source}/MCP.md" "${cytools_source}/mcp.example.json"
    DESTINATION "${cytools_install}" COMPONENT CyImageLabApp)
install(DIRECTORY "${cytools_runtime}" DESTINATION "${cytools_install}" COMPONENT CyImageLabApp)
install(DIRECTORY "${cytools_runtime}/site-packages/cytools_core/native/LICENCES/"
    DESTINATION LICENCES/CyToolsCore COMPONENT CyImageLabApp)
install(FILES "${cytools_runtime}/site-packages/cytools_core-${cytools_version}.dist-info/licenses/LICENSE"
    DESTINATION LICENCES RENAME CyToolsCore-MIT.txt COMPONENT CyImageLabApp)
install(FILES "${cytools_runtime}/LICENSE.txt" DESTINATION LICENCES RENAME CPython.txt COMPONENT CyImageLabApp)
install(FILES "${engine_data}/models/vision-catalog.json" DESTINATION "${CMAKE_INSTALL_BINDIR}/CyImageLab-data"
    COMPONENT CyImageLabApp)
install(FILES "${engine_data}/workers/local_models.py" DESTINATION "${CMAKE_INSTALL_BINDIR}/CyImageLab-data/workers"
    COMPONENT CyImageLabApp)
install(DIRECTORY "${engine_data}/workers/catnet" "${engine_data}/workers/region_models"
    DESTINATION "${CMAKE_INSTALL_BINDIR}/CyImageLab-data/workers" COMPONENT CyImageLabApp
    PATTERN "__pycache__" EXCLUDE)
set(app_share "${CMAKE_INSTALL_DATADIR}/CyImageLab")
install(FILES "${engine_data}/LICENSE" "${engine_data}/THIRD_PARTY_NOTICES.md" README.md config.example.json
    DESTINATION "${app_share}" COMPONENT CyImageLabApp)
install(FILES "${cytools_source}/build_vision_core.py" "${cytools_source}/cytoolscore-vision.patch"
    DESTINATION "${app_share}/cytools-source" COMPONENT CyImageLabApp)
install(FILES "${engine_data}/third_party/stb/LICENSE"
    DESTINATION "${app_share}/licenses" RENAME stb.txt COMPONENT CyImageLabApp)
install(FILES "${engine_data}/third_party/picosha2/LICENSE"
    DESTINATION "${app_share}/licenses" RENAME PicoSHA2.txt COMPONENT CyImageLabApp)
install(FILES "${engine_data}/third_party/json/LICENSE.MIT"
    DESTINATION "${app_share}/licenses" RENAME nlohmann-json.txt COMPONENT CyImageLabApp)
install(FILES "${engine_data}/third_party/threatexchange/LICENSE"
    DESTINATION "${app_share}/licenses" RENAME PDQ.txt COMPONENT CyImageLabApp)
if(EXISTS "${CYIMAGELAB_CYUI_SOURCE_DIR}/LICENSE")
    install(FILES "${CYIMAGELAB_CYUI_SOURCE_DIR}/LICENSE"
        DESTINATION "${app_share}/licenses" RENAME CyUI.txt COMPONENT CyImageLabApp)
    install(FILES "${CYIMAGELAB_CYUI_SOURCE_DIR}/third_party/jetbrains-mono/OFL.txt"
        DESTINATION "${app_share}/licenses" RENAME JetBrains-Mono-OFL.txt COMPONENT CyImageLabApp)
endif()
install(FILES "${CYIMAGELAB_APP_IMGUI_DIR}/LICENSE.txt"
    DESTINATION "${app_share}/licenses" RENAME Dear-ImGui.txt COMPONENT CyImageLabApp)
