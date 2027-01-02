#include "AnlApplicationModel.h"

ANALYSE_FILE_BEGIN

juce::File Application::Accessor::getFactoryTemplateFile()
{
#if JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::SpecialLocationType::currentExecutableFile).getParentDirectory().getSiblingFile("Resources").getChildFile("Templates").getChildFile("FactoryTemplate.ptldoc");
#else
    return juce::File::getSpecialLocation(juce::File::SpecialLocationType::hostApplicationPath).getSiblingFile("Templates").getChildFile("FactoryTemplate.ptldoc");
#endif
}

std::unique_ptr<juce::XmlElement> Application::Accessor::parseXml(juce::XmlElement const& xml, int version)
{
    auto copy = std::make_unique<juce::XmlElement>(xml);
    if(version < 0x10300)
    {
        if(auto* child = copy->getChildByName("defaultTemplateFile"))
        {
            copy->removeChildElement(child, true);
        }
        XmlParser::toXml(*copy.get(), "defaultTemplateFile", juce::File{});
    }
    return copy;
}

void Application::Accessor::setRecentlyOpenedFilesList(std::vector<juce::File> const& value, NotificationType notification)
{
    auto const sanitize = [](std::vector<juce::File> const& files)
    {
        std::set<juce::File> duplicates;
        std::vector<juce::File> copy;
        for(auto const& file : files)
        {
            if(file.existsAsFile() && duplicates.insert(file).second)
            {
                copy.push_back(file);
            }
        }
        return copy;
    };
    Model::Accessor<Accessor, AttrContainer, AcsrContainer>::setAttr<AttrType::recentlyOpenedFilesList, std::vector<juce::File>>(sanitize(value), notification);
}

void Application::Accessor::setDesktopGlobalScaleFactor(float const& value, NotificationType notification)
{
    Model::Accessor<Accessor, AttrContainer, AcsrContainer>::setAttr<AttrType::desktopGlobalScaleFactor, float>(std::clamp(value, 1.0f, 2.0f), notification);
}

void Application::Accessor::setQuickExportDirectory(juce::File const& value, NotificationType notification)
{
    auto const directory = value.isDirectory() ? value : juce::File::getSpecialLocation(juce::File::SpecialLocationType::userDesktopDirectory);
    Model::Accessor<Accessor, AttrContainer, AcsrContainer>::setAttr<AttrType::quickExportDirectory, juce::File>(directory, notification);
}

class ApplicationModelTest
: public juce::UnitTest
{
public:
    ApplicationModelTest()
    : juce::UnitTest("Model", "Application")
    {
    }

    ~ApplicationModelTest() override = default;

    void runTest() override
    {
        using namespace Application;
        beginTest("Panels");
        Accessor source;
        source.setAttr<AttrType::pluginListPanelState>(DetachablePanel::State::visibleDetached, NotificationType::synchronous);
        source.setAttr<AttrType::pluginListWindowState>(juce::String("10 20 300 400"), NotificationType::synchronous);
        source.setAttr<AttrType::neuralyzerPanelState>(DetachablePanel::State::visibleAttached, NotificationType::synchronous);
        auto const xml = source.toXml("AppSettings");
        expect(xml != nullptr);
        if(xml != nullptr)
        {
            Accessor copy;
            expect(copy.getAttr<AttrType::pluginListPanelState>() == DetachablePanel::State::closedAttached);
            copy.fromXml(*xml, "AppSettings", NotificationType::synchronous);
            expect(copy.getAttr<AttrType::pluginListPanelState>() == DetachablePanel::State::visibleDetached);
            expectEquals(copy.getAttr<AttrType::pluginListWindowState>(), juce::String("10 20 300 400"));
            expect(copy.getAttr<AttrType::neuralyzerPanelState>() == DetachablePanel::State::visibleAttached);
        }
    }
};

static ApplicationModelTest applicationModelTest;

ANALYSE_FILE_END
