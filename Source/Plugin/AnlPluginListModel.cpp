#include "AnlPluginListModel.h"

ANALYSE_FILE_BEGIN

PluginList::Accessor::Accessor()
: Accessor(AttrContainer({// clang-format off
      {true}
    , {QuarantineMode::force}
    , {getDefaultSearchPath()}
    , {}
    , {false}
}))
// clang-format on
{
}

std::unique_ptr<juce::XmlElement> PluginList::Accessor::parseXml(juce::XmlElement const& xml, int version)
{
    auto copy = std::make_unique<juce::XmlElement>(xml);
    if(version <= 0x8)
    {
        XmlParser::toXml(*copy.get(), "useEnvVariable", true);
        XmlParser::toXml(*copy.get(), "searchPath", getDefaultSearchPath());
    }
    return copy;
}

std::vector<juce::File> PluginList::getDefaultSearchPath()
{
#if JUCE_WINDOWS
    return {juce::File::getSpecialLocation(juce::File::SpecialLocationType::globalApplicationsDirectory).getChildFile("Vamp Plugins"),
            juce::File::getSpecialLocation(juce::File::SpecialLocationType::windowsLocalAppData).getChildFile("Vamp Plugins")};
#elif JUCE_MAC
    return {juce::File("~/Library/Audio/Plug-Ins/Vamp"), juce::File("/Library/Audio/Plug-Ins/Vamp")};
#else
    return {juce::File("~/vamp"), juce::File("~/.vamp"), juce::File("/usr/local/lib/vamp"), juce::File("/usr/lib/vamp")};
#endif
}

std::vector<juce::File> PluginList::getPluginDirectories(Accessor const& accessor)
{
    std::vector<juce::File> directories;
    auto const addDirectory = [&](juce::File const& directory)
    {
        if(juce::File::isAbsolutePath(directory.getFullPathName()) && std::none_of(directories.cbegin(), directories.cend(), [&](juce::File const& existing)
                                                                                   {
                                                                                       return existing == directory;
                                                                                   }))
        {
            directories.push_back(directory);
        }
    };
    // The environment variable ($VAMP_PATH, or the default paths of the SDK if the variable is empty)
    // is modified by the application (see setEnvironment), the paths of the variable are kept
    // from the first call before the modification (even if the environment variable is not used yet)
    static auto const environmentDirectories = []()
    {
        auto dirs = std::vector<juce::File>{};
        for(auto const& path : Vamp::PluginHostAdapter::getPluginPath())
        {
            dirs.push_back(juce::File{juce::String{path}});
        }
        return dirs;
    }();
    if(accessor.getAttr<AttrType::useEnvVariable>())
    {
        for(auto const& directory : environmentDirectories)
        {
            addDirectory(directory);
        }
    }
    for(auto const& directory : accessor.getAttr<AttrType::searchPath>())
    {
        addDirectory(directory);
    }
    return directories;
}

juce::File PluginList::getPackagePluginDirectory()
{
#if JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::SpecialLocationType::currentExecutableFile).getParentDirectory().getSiblingFile("PlugIns");
#else
    return juce::File::getSpecialLocation(juce::File::SpecialLocationType::hostApplicationPath).getSiblingFile("PlugIns");
#endif
}

void PluginList::setEnvironment(Accessor const& accessor, bool usePluginPackageDirectory)
{
#if JUCE_MAC
    auto const quarantineMode = accessor.getAttr<AttrType::quarantineMode>();
    Vamp::HostExt::PluginLoader::setIgnoreQuanrantineLibs(quarantineMode == QuarantineMode::force || quarantineMode == QuarantineMode::ignore);
    // The libraries of the package are signed and notarized with the application, but macOS prevents
    // removing them from quarantine when the application is launched from a terminal
    Vamp::HostExt::PluginLoader::setQuarantineExemptDirectories({getPackagePluginDirectory().getFullPathName().toStdString()});
#endif

    std::set<juce::File> files;
    std::string value;
    auto addToValue = [&](juce::File const& file)
    {
#if JUCE_MAC || JUCE_LINUX
        auto constexpr separator = ":";
#elif JUCE_WINDOWS
        auto constexpr separator = ";";
#endif
        if(!juce::File::isAbsolutePath(file.getFullPathName()))
        {
            return;
        }
        auto const result = files.insert(file);
        if(result.second)
        {
            value += result.first->getFullPathName().toStdString() + separator;
        }
    };
    for(auto const& directory : getPluginDirectories(accessor))
    {
        addToValue(directory);
    }
    if(usePluginPackageDirectory)
    {
        addToValue(getPackagePluginDirectory());
    }
    if(value.empty())
    {
        value = ":";
    }

#if JUCE_MAC || JUCE_LINUX
    setenv("VAMP_PATH", value.c_str(), 1);
#elif JUCE_WINDOWS
    _putenv_s("VAMP_PATH", value.c_str());
#endif
}

void PluginList::setBlackListFile(juce::File const& blacklistFile)
{
    if(auto* instance = Vamp::HostExt::PluginLoader::getInstance())
    {
        instance->setBlackListFile(blacklistFile.getFullPathName().toStdString());
    }
}

juce::File PluginList::getBlackListFile()
{
    if(auto* instance = Vamp::HostExt::PluginLoader::getInstance())
    {
        return {juce::String(instance->getBlackListFile())};
    }
    return {};
}

#if JUCE_MAC
#include <sys/xattr.h>

std::vector<juce::File> PluginList::findLibrariesInQuarantine(Accessor const& accessor)
{
    auto isInQuarantine = [](juce::File const& file)
    {
        auto const path = file.getFullPathName();
        auto valLength = getxattr(path.getCharPointer(), "com.apple.quarantine", nullptr, 0, 0, 0);
        if(valLength > 0)
        {
            std::string value(static_cast<size_t>(valLength + 1), '\0');
            valLength = getxattr(path.getCharPointer(), "com.apple.quarantine", value.data(), static_cast<size_t>(valLength), 0, 0);
            if(valLength > 0)
            {
                return value.substr(0_z, 4_z) != "00c1";
            }
        }
        return false;
    };

    std::vector<juce::File> files;
    auto const directories = accessor.getAttr<AttrType::searchPath>();
    for(auto const& directory : directories)
    {
        if(directory.exists())
        {
            auto const libs = directory.findChildFiles(juce::File::TypesOfFileToFind::findFiles, true, "*.dylib");
            for(auto const& lib : libs)
            {
                if(isInQuarantine(lib))
                {
                    files.push_back(lib);
                }
            }
        }
    }
    return files;
}

bool PluginList::removeLibrariesFromQuarantine(std::vector<juce::File> const& files)
{
    std::vector<std::string> names;
    for(auto const& file : files)
    {
        auto const path = file.getFullPathName();
        auto valLength = getxattr(path.getCharPointer(), "com.apple.quarantine", nullptr, 0_z, 0_z, 0);
        if(valLength > 0)
        {
            if(removexattr(path.getCharPointer(), "com.apple.quarantine", 0) == 0 || (file.setExecutePermission(true) && removexattr(path.getCharPointer(), "com.apple.quarantine", 0) == 0))
            {
                names.push_back(file.getFileNameWithoutExtension().toStdString());
            }
            else
            {
                std::cerr << "remove from quaratine failed: " << file.getFullPathName() << "\n";
            }
        }
    }
    return !names.empty();
}

#endif

ANALYSE_FILE_END
