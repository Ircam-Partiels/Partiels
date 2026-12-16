# Signs the packages of Partiels created by CPack (see CPACK_POST_BUILD_SCRIPTS in CMakeLists.txt) when signing is
# enabled, and sets the custom icon of the disk image file on macOS
foreach(PACKAGE_FILE IN LISTS CPACK_PACKAGE_FILES)
    if(CPACK_GENERATOR STREQUAL "DragNDrop")
        if(CPACK_PARTIELS_CODESIGN_IDENTITY)
            execute_process(COMMAND codesign --sign "${CPACK_PARTIELS_CODESIGN_IDENTITY}" --timestamp "${PACKAGE_FILE}" COMMAND_ERROR_IS_FATAL ANY)
        endif()
        execute_process(COMMAND xcrun rez -append "${CPACK_PARTIELS_DMG_ICON_RESOURCE}" -o "${PACKAGE_FILE}" COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND xcrun SetFile -a C "${PACKAGE_FILE}" COMMAND_ERROR_IS_FATAL ANY)
    elseif(CPACK_PARTIELS_SIGNTOOL)
        execute_process(COMMAND "${CPACK_PARTIELS_SIGNTOOL}" sign /f "${CPACK_PARTIELS_CODESIGN_WINDOWS_KEYFILE}" /p "${CPACK_PARTIELS_CODESIGN_WINDOWS_KEYPASSWORD}" /fd SHA256 /td SHA256 /tr "${CPACK_PARTIELS_TIMESTAMP_SERVER_URL}" "${PACKAGE_FILE}" COMMAND_ERROR_IS_FATAL ANY)
        execute_process(COMMAND "${CPACK_PARTIELS_SIGNTOOL}" verify /pa "${PACKAGE_FILE}" COMMAND_ERROR_IS_FATAL ANY)
    endif()
endforeach()
