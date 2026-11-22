file(COPY "${ENGINE_DATA}/models/vision-catalog.json" DESTINATION "${APP_DATA}")
file(COPY "${ENGINE_DATA}/workers/local_models.py" "${ENGINE_DATA}/workers/catnet" "${ENGINE_DATA}/workers/region_models"
    DESTINATION "${APP_DATA}/workers" PATTERN "__pycache__" EXCLUDE)
file(COPY "${CYTOOLS_SOURCE}/tool.py" "${CYTOOLS_SOURCE}/CyTool.json" "${CYTOOLS_RUNTIME}"
    DESTINATION "${APP_DATA}/cytools")
get_filename_component(APP_BIN "${APP_DATA}" DIRECTORY)
file(COPY "${ENGINE_DATA}/Documentation" DESTINATION "${APP_BIN}")
