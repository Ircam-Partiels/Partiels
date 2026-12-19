#include "AnlApplicationNeuralyzerModel.h"
#include <llama-cpp.h>

ANALYSE_FILE_BEGIN

Application::Neuralyzer::ModelInfo::ModelInfo(juce::File const& file)
: modelFile(file)
{
}

Application::Neuralyzer::ModelInfo::ModelInfo(juce::URL const& url)
: serverUrl(url)
{
}

bool Application::Neuralyzer::ModelInfo::operator==(ModelInfo const& rhs) const noexcept
{
    static auto const equals = [](std::optional<float> const& lhsf, std::optional<float> const& rhsf)
    {
        return lhsf.has_value() == rhsf.has_value() && (!lhsf.has_value() || std::abs(lhsf.value() - rhsf.value()) < std::numeric_limits<float>::epsilon());
    };

    return modelFile == rhs.modelFile &&
           serverUrl == rhs.serverUrl &&
           modelId == rhs.modelId &&
           contextSize == rhs.contextSize &&
           contextSizeLimit == rhs.contextSizeLimit &&
           batchSize == rhs.batchSize &&
           equals(minP, rhs.minP) &&
           equals(temperature, rhs.temperature) &&
           equals(topP, rhs.topP) &&
           topK == rhs.topK &&
           equals(presencePenalty, rhs.presencePenalty) &&
           equals(repetitionPenalty, rhs.repetitionPenalty) &&
           reasoning == rhs.reasoning &&
           reasoningLevels == rhs.reasoningLevels;
}

std::unique_ptr<juce::XmlElement> Application::Neuralyzer::Accessor::parseXml(juce::XmlElement const& xml, [[maybe_unused]] int version)
{
    // The reasoning was enabled by a global attribute: the reasoning of the model becomes disabled if it was disabled,
    // otherwise the default of the model
    auto copy = std::make_unique<juce::XmlElement>(xml);
    if(copy->hasAttribute("enableThinking"))
    {
        auto* modelInfo = copy->getChildByName("modelInfo");
        if(!copy->getBoolAttribute("enableThinking") && modelInfo != nullptr)
        {
            XmlParser::toXml(*modelInfo, "reasoning", std::optional<juce::String>(reasoningDisabled));
        }
        copy->removeAttribute("enableThinking");
    }
    return copy;
}

static std::atomic<bool> sBackendInitialized{false};

void Application::Neuralyzer::initializeEngine()
{
    static std::once_flag initFlag;
    std::call_once(initFlag, []()
                   {
                       MiscDebug("Application::Neuralyzer::AgentLocal", "Global Initialize...");
                       llama_log_set([](enum ggml_log_level, [[maybe_unused]] char const* text, void*)
                                     {
                                         MiscDebug("Application::Neuralyzer::AgentLocal::Init", juce::String::fromUTF8(text));
                                     },
                                     nullptr);
                       ggml_set_abort_callback([](char const* errorMessage)
                                               {
                                                   // The process is about to abort: keep the error message in a file that
                                                   // persists between sessions so that the user is notified on the next launch.
                                                   auto const abortFile = getAbortFile();
                                                   abortFile.getParentDirectory().createDirectory();
                                                   abortFile.replaceWithText(juce::String::fromUTF8(errorMessage));
                                                   MiscDebug("Application::Neuralyzer::AgentLocal", "GGML abort: " + juce::String::fromUTF8(errorMessage));
                                               });
                       llama_backend_init();
                       sBackendInitialized.store(true);
                       MiscDebug("Application::Neuralyzer::AgentLocal", "Global Initialized");
                   });
}

void Application::Neuralyzer::releaseEngine()
{
    static std::once_flag releaseFlag;
    std::call_once(releaseFlag, []()
                   {
                       if(!sBackendInitialized.load())
                       {
                           return;
                       }
                       MiscDebug("Application::Neuralyzer::AgentLocal", "Global Release...");
                       ggml_set_abort_callback(nullptr);
                       llama_backend_free();
                       llama_log_set(nullptr, nullptr);
                       MiscDebug("Application::Neuralyzer::AgentLocal", "Global Released");
                   });
    getTempDirectory().deleteRecursively();
}

juce::File Application::Neuralyzer::resolveDirectory(juce::File const& root)
{
#if JUCE_MAC
    return root.getChildFile("Application Support").getChildFile("Ircam").getChildFile("Partiels").getChildFile("Neuralyzer");
#else
    return root.getChildFile("Ircam").getChildFile("Partiels").getChildFile("Neuralyzer");
#endif
}

juce::File Application::Neuralyzer::getSessionFile(juce::File const& documentFile)
{
    auto const root = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    auto const directory = resolveDirectory(root).getChildFile("Sessions");
    auto const hash = juce::String::toHexString(static_cast<juce::int64>(documentFile.getFullPathName().hashCode64()));
    return directory.getChildFile(hash + ".messages.json");
}

juce::File Application::Neuralyzer::getCacheDirectory()
{
    auto const root = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    return resolveDirectory(root).getChildFile("Caches");
}

juce::File Application::Neuralyzer::getTempDirectory()
{
    return juce::File::getSpecialLocation(juce::File::SpecialLocationType::tempDirectory).getChildFile("Neuralyzer");
}

juce::File Application::Neuralyzer::getDownloadTempDirectory()
{
    return getTempDirectory().getChildFile("Downloads");
}

juce::File Application::Neuralyzer::getAbortFile()
{
    return getTempDirectory().getChildFile("Abort.txt");
}

juce::File Application::Neuralyzer::getTempHistoryFile()
{
    return getTempDirectory().getChildFile("CurrentHistory.md");
}

juce::File Application::Neuralyzer::getTempExportDirectory()
{
    return getTempDirectory().getChildFile("Export");
}

juce::File Application::Neuralyzer::getTempSessionFile(juce::String const& name)
{
    auto const hash = juce::String::toHexString(static_cast<juce::int64>(name.hashCode64()));
    return getTempDirectory().getChildFile("Sessions").getChildFile(hash + ".messages.json");
}

template <>
void XmlParser::toXml<Application::Neuralyzer::ModelInfo>(juce::XmlElement& xml, juce::Identifier const& attributeName, Application::Neuralyzer::ModelInfo const& value)
{
    auto child = std::make_unique<juce::XmlElement>(attributeName);
    toXml(*child, "modelFile", value.modelFile);
    toXml(*child, "serverUrl", value.serverUrl);
    toXml(*child, "modelId", value.modelId);
    toXml(*child, "contextSize", value.contextSize);
    toXml(*child, "batchSize", value.batchSize);
    toXml(*child, "minP", value.minP);
    toXml(*child, "temperature", value.temperature);
    toXml(*child, "topP", value.topP);
    toXml(*child, "topK", value.topK);
    toXml(*child, "presencePenalty", value.presencePenalty);
    toXml(*child, "repetitionPenalty", value.repetitionPenalty);
    toXml(*child, "reasoning", value.reasoning);
    xml.addChildElement(child.release());
}

template <>
auto XmlParser::fromXml<Application::Neuralyzer::ModelInfo>(juce::XmlElement const& xml, juce::Identifier const& attributeName, Application::Neuralyzer::ModelInfo const& defaultValue)
    -> Application::Neuralyzer::ModelInfo
{
    auto const* child = xml.getChildByName(attributeName);
    MiscWeakAssert(child != nullptr);
    if(child == nullptr)
    {
        return defaultValue;
    }
    Application::Neuralyzer::ModelInfo value;
    value.modelFile = fromXml(*child, "modelFile", defaultValue.modelFile);
    value.serverUrl = fromXml(*child, "serverUrl", defaultValue.serverUrl);
    value.modelId = fromXml(*child, "modelId", defaultValue.modelId);
    value.contextSize = fromXml(*child, "contextSize", defaultValue.contextSize);
    value.batchSize = fromXml(*child, "batchSize", defaultValue.batchSize);
    value.minP = fromXml(*child, "minP", defaultValue.minP);
    value.temperature = fromXml(*child, "temperature", defaultValue.temperature);
    value.topP = fromXml(*child, "topP", defaultValue.topP);
    value.topK = fromXml(*child, "topK", defaultValue.topK);
    value.presencePenalty = fromXml(*child, "presencePenalty", defaultValue.presencePenalty);
    value.repetitionPenalty = fromXml(*child, "repetitionPenalty", defaultValue.repetitionPenalty);
    value.reasoning = fromXml(*child, "reasoning", defaultValue.reasoning);
    return value;
}

class NeuralyzerModelTest
: public juce::UnitTest
{
public:
    NeuralyzerModelTest()
    : juce::UnitTest("Neuralyzer Model", "Application")
    {
    }

    ~NeuralyzerModelTest() override = default;

    void runTest() override
    {
        using Application::Neuralyzer::Accessor;
        using Application::Neuralyzer::AttrType;
        beginTest("Reasoning");
        {
            Accessor accessor;
            auto modelInfo = accessor.getAttr<AttrType::modelInfo>();
            modelInfo.reasoning = juce::String("xhigh");
            accessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
            auto const xml = accessor.toXml("neuralyzer");
            Accessor copy;
            copy.fromXml(*xml, "neuralyzer", NotificationType::synchronous);
            expect(copy.getAttr<AttrType::modelInfo>().reasoning == juce::String("xhigh"));
        }

        // The reasoning was enabled by a global attribute in the previous versions
        beginTest("Reasoning Migration");
        {
            auto const migrate = [](juce::String const& enableThinking)
            {
                auto xml = Accessor().toXml("neuralyzer");
                if(enableThinking.isNotEmpty())
                {
                    xml->setAttribute("enableThinking", enableThinking);
                }
                Accessor accessor;
                accessor.fromXml(*xml, "neuralyzer", NotificationType::synchronous);
                return accessor.getAttr<AttrType::modelInfo>().reasoning;
            };
            expect(migrate("0") == juce::String(Application::Neuralyzer::reasoningDisabled));
            expect(!migrate("1").has_value());
            expect(!migrate({}).has_value());
        }
    }
};

static NeuralyzerModelTest neuralyzerModelTest;

ANALYSE_FILE_END
