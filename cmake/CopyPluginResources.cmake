# Run after JUCE has linked/assembled the bundle, then sign the complete result.
file(MAKE_DIRECTORY "${DESTINATION}")
file(COPY "${SOURCE}/" DESTINATION "${DESTINATION}")
if(APPLE)
    # Local/ad-hoc signing permits development use. Release distribution still
    # needs the team's Developer ID signing and notarization credentials.
    file(GLOB libraries "${DESTINATION}/tools/*.dylib")
    foreach(binary IN LISTS libraries)
        execute_process(COMMAND /usr/bin/codesign --force --sign - "${binary}"
            COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
    foreach(name demucs-onnx drumsep-onnx)
        execute_process(COMMAND /usr/bin/codesign --force --sign - "${DESTINATION}/tools/${name}"
            COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
    if(BUNDLE)
        execute_process(COMMAND /usr/bin/codesign --force --deep --sign - "${BUNDLE}"
            COMMAND_ERROR_IS_FATAL ANY)
    endif()
endif()
