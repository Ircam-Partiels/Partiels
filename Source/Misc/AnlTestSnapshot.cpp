#include "AnlTestSnapshot.h"

ANALYSE_FILE_BEGIN

juce::File TestSnapshot::getDirectory()
{
    auto const path = juce::SystemStats::getEnvironmentVariable("PARTIELS_TEST_SNAPSHOT_DIRECTORY", {});
    if(path.isEmpty())
    {
        return {};
    }
    return juce::File::getCurrentWorkingDirectory().getChildFile(path);
}

juce::Result TestSnapshot::save(juce::Component& component, juce::String const& name, float scale)
{
    auto const directory = getDirectory();
    if(directory == juce::File{})
    {
        return juce::Result::ok();
    }
    auto const result = directory.createDirectory();
    if(result.failed())
    {
        return result;
    }
    auto const file = directory.getChildFile(juce::File::createLegalFileName(name) + ".png");
    juce::FileOutputStream stream(file);
    if(!stream.openedOk())
    {
        return juce::Result::fail("Cannot open the file " + file.getFullPathName());
    }
    stream.setPosition(0);
    stream.truncate();
    auto const image = component.createComponentSnapshot(component.getLocalBounds(), true, scale);
    juce::PNGImageFormat format;
    if(!format.writeImageToStream(image, stream))
    {
        return juce::Result::fail("Cannot write the image to the file " + file.getFullPathName());
    }
    return juce::Result::ok();
}

juce::Viewport* TestSnapshot::findViewport(juce::Component& component)
{
    for(auto* child : component.getChildren())
    {
        if(auto* viewport = dynamic_cast<juce::Viewport*>(child))
        {
            return viewport;
        }
        if(auto* viewport = findViewport(*child))
        {
            return viewport;
        }
    }
    return nullptr;
}

ANALYSE_FILE_END
