file(COPY "${ENGINE_DATA}/models/vision-catalog.json" DESTINATION "${APP_DATA}")
file(COPY "${ENGINE_DATA}/workers/local_models.py" "${ENGINE_DATA}/workers/catnet" "${ENGINE_DATA}/workers/region_models"
    DESTINATION "${APP_DATA}/workers" PATTERN "__pycache__" EXCLUDE)
file(COPY "${CYTOOLS_SOURCE}/tool.py" "${CYTOOLS_SOURCE}/CyTool.json" "${CYTOOLS_SOURCE}/AgentGuide.md"
    "${CYTOOLS_SOURCE}/MCP.md" "${CYTOOLS_SOURCE}/mcp.example.json" "${CYTOOLS_RUNTIME}"
    DESTINATION "${APP_DATA}/cytools")
# A build can switch between instrumented/non-instrumented or VM/no-VM wheels.
# Remove only these known generated files when absent from the selected runtime.
foreach(optional CyInsightLib.dll libCyInsightLib.so LICENCES/CyInsightLib-MIT.txt LICENCES/QuickJS-NG-MIT.txt)
    set(native_path "site-packages/cytools_core/native/${optional}")
    if(NOT EXISTS "${CYTOOLS_RUNTIME}/${native_path}")
        file(REMOVE "${APP_DATA}/cytools/runtime/${native_path}")
    endif()
endforeach()
file(GLOB copied_notices "${APP_DATA}/cytools/runtime/site-packages/cytools_core/native/LICENCES/*.txt")
foreach(notice IN LISTS copied_notices)
    get_filename_component(notice_name "${notice}" NAME)
    if(NOT EXISTS "${CYTOOLS_RUNTIME}/site-packages/cytools_core/native/LICENCES/${notice_name}")
        file(REMOVE "${notice}")
    endif()
endforeach()
get_filename_component(APP_BIN "${APP_DATA}" DIRECTORY)
file(COPY "${ENGINE_DATA}/Documentation" DESTINATION "${APP_BIN}")
