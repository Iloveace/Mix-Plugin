# Called after the separator and plugin targets exist.
set(JUICE_RESOURCE_STAGE "${CMAKE_BINARY_DIR}/resources/$<CONFIG>/MixPluginResources")
set(JUICE_MODEL_STAGE "${CMAKE_BINARY_DIR}/models")
add_custom_target(juice-models
    COMMAND "${CMAKE_COMMAND}" "-DDESTINATION=${JUICE_MODEL_STAGE}"
        "-DLOCAL_MODELS=${CMAKE_SOURCE_DIR}/StemHandler/models"
        -P "${CMAKE_CURRENT_LIST_DIR}/PrepareModels.cmake"
    COMMENT "Prepare verified separation models (cached after the first build)"
    VERBATIM)

get_target_property(stem_runtime_files demucs-onnx JUICE_RUNTIME_FILES)
if(MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    include(InstallRequiredSystemLibraries)
    list(APPEND stem_runtime_files ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS})
endif()

add_custom_target(juice-resources
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${JUICE_RESOURCE_STAGE}/tools"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:demucs-onnx>" "$<TARGET_FILE:drumsep-onnx>" "${JUICE_RESOURCE_STAGE}/tools"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${JUICE_MODEL_STAGE}" "${JUICE_RESOURCE_STAGE}/models"
    DEPENDS demucs-onnx drumsep-onnx juice-models
    VERBATIM)
foreach(runtime IN LISTS stem_runtime_files)
    add_custom_command(TARGET juice-resources POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${runtime}" "${JUICE_RESOURCE_STAGE}/tools"
        VERBATIM)
endforeach()
add_custom_command(TARGET juice-resources POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${JUICE_RESOURCE_STAGE}/licenses"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_SOURCE_DIR}/StemHandler/models/README.md"
        "${CMAKE_SOURCE_DIR}/third_party/demucs-onnx/LICENSE"
        "${JUICE_RESOURCE_STAGE}/licenses" VERBATIM)

# Bundle-relative resources: moving a complete plugin never breaks model paths.
function(juice_bundle_resources target)
    add_dependencies(${target} juice-resources)
    if(APPLE AND NOT target STREQUAL "TrackTests")
        set(bundle "$<TARGET_BUNDLE_DIR:${target}>")
        set(destination "${bundle}/Contents/Resources/MixPluginResources")
    elseif(target STREQUAL "Juice_VST3")
        get_target_property(bundle ${target} JUCE_PLUGIN_ARTEFACT_FILE)
        set(destination "${bundle}/Contents/Resources/MixPluginResources")
    else()
        set(bundle "")
        set(destination "$<TARGET_FILE_DIR:${target}>/MixPluginResources")
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}"
            "-DSOURCE=${JUICE_RESOURCE_STAGE}" "-DDESTINATION=${destination}"
            "-DBUNDLE=${bundle}" "-DAPPLE=${APPLE}"
            -P "${CMAKE_SOURCE_DIR}/cmake/CopyPluginResources.cmake"
        VERBATIM)
endfunction()

foreach(format IN LISTS PLUGIN_FORMATS)
    juice_bundle_resources(Juice_${format})
    get_target_property(artifact Juice_${format} JUCE_PLUGIN_ARTEFACT_FILE)
    if(format STREQUAL "Standalone" AND NOT APPLE)
        install(PROGRAMS "${artifact}" DESTINATION Standalone COMPONENT Runtime)
        install(DIRECTORY "${JUICE_RESOURCE_STAGE}" DESTINATION Standalone COMPONENT Runtime)
    else()
        install(DIRECTORY "${artifact}" DESTINATION "${format}" COMPONENT Runtime USE_SOURCE_PERMISSIONS)
    endif()
endforeach()

# A portable archive contains complete plugin bundles and the standalone app.
# Users copy the VST3/AU bundle to their DAW's plugin folder; no model setup.
set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME Juice)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_COMPONENTS_ALL Runtime)
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
include(CPack)
