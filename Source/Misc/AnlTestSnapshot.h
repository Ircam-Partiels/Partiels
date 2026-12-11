#pragma once

#include "AnlBase.h"

ANALYSE_FILE_BEGIN

namespace TestSnapshot
{
    //! @brief Gets the directory where the unit tests save the snapshots of the components
    //! @details The directory is defined by the environment variable PARTIELS_TEST_SNAPSHOT_DIRECTORY
    //! (a relative path is resolved from the current working directory).
    //! @return The directory or an invalid file if the environment variable is not defined
    juce::File getDirectory();

    //! @brief Saves a PNG snapshot of a component in the snapshot directory
    //! @details Nothing is saved if the snapshot directory is not defined, so the unit tests can
    //! call this function systematically and the snapshots are only saved on demand to be checked visually.
    //! @param component The component to capture with its children
    //! @param name The name of the image file (without extension)
    //! @param scale The scale factor of the image
    //! @return The result of the operation (ok if the snapshot directory is not defined)
    juce::Result save(juce::Component& component, juce::String const& name, float scale = 2.0f);

    //! @brief Finds the first viewport in the children of a component
    //! @details This can be used to scroll the content of a component before saving a snapshot.
    //! @param component The component whose children are searched recursively
    //! @return The viewport or nullptr if none is found
    juce::Viewport* findViewport(juce::Component& component);
} // namespace TestSnapshot

ANALYSE_FILE_END
