# The configuration of each CPack generator of Partiels (see CPACK_PROJECT_CONFIG_FILE in CMakeLists.txt): the components
# installed by the package and its installation prefix
if(CPACK_GENERATOR STREQUAL "DragNDrop")
    set(CPACK_COMPONENTS_ALL partiels documentation)
elseif(CPACK_GENERATOR STREQUAL "productbuild")
    set(CPACK_COMPONENTS_ALL partiels)
elseif(CPACK_GENERATOR STREQUAL "INNOSETUP" OR CPACK_GENERATOR STREQUAL "WIX")
    set(CPACK_COMPONENTS_ALL partiels documentation)
    # The components are hidden so that the installers don't show a page to select them
    set(CPACK_COMPONENT_PARTIELS_HIDDEN ON)
    set(CPACK_COMPONENT_DOCUMENTATION_HIDDEN ON)
    set(CPACK_WIX_UI_REF "WixUI_InstallDir")
    # Only the Inno Setup installer creates the desktop shortcut on demand
    if(CPACK_GENERATOR STREQUAL "INNOSETUP")
        set(CPACK_CREATE_DESKTOP_LINKS Partiels)
    endif()
elseif(CPACK_GENERATOR STREQUAL "TGZ")
    set(CPACK_COMPONENTS_ALL partiels documentation archive)
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
    set(CPACK_PACKAGING_INSTALL_PREFIX "/Partiels")
elseif(CPACK_GENERATOR STREQUAL "DEB")
    set(CPACK_COMPONENTS_ALL partiels documentation system)
    set(CPACK_PACKAGING_INSTALL_PREFIX "/opt/Partiels")
endif()
