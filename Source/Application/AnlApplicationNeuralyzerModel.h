#pragma once

#include "../Misc/AnlMisc.h"

ANALYSE_FILE_BEGIN

namespace Application
{
    namespace Neuralyzer
    {
        // The system prompt (the instructions and the tools) uses about 14000 tokens and must use less than 75% of the
        // context, otherwise the conversation can never be summarized (see AgentLocal::sendQuery())
        static auto constexpr minContextSize = 24576;
        static auto constexpr maxContextSize = 1048576;
        static auto constexpr minBatchSize = 256;
        static auto constexpr maxBatchSize = 16384;
        static auto constexpr minTopK = 0;
        static auto constexpr maxTopK = 200;

        // clang-format off
        enum class AgentBackend
        {
              none
            , local
            , remote
        };

        //! @brief The choice of the user about the download of models
        enum class DownloadChoice
        {
              undecided //!< The user is asked again at the next startup
            , declined  //!< The models are not downloaded
            , accepted  //!< The models are downloaded
        };
        // clang-format on

        //! @brief The reasoning value that disables the reasoning of the model
        static auto constexpr reasoningDisabled = "none";
        //! @brief The reasoning value that enables the reasoning of a model that does not support reasoning levels
        static auto constexpr reasoningEnabled = "on";

        struct ModelInfo
        {
            juce::File modelFile;
            juce::URL serverUrl{"http://localhost:1234"};
            juce::String modelId;
            std::optional<int32_t> contextSize;
            std::optional<int32_t> contextSizeLimit; // The largest context size that fits in memory (reported by the agent)
            std::optional<int32_t> batchSize;
            std::optional<float> minP;
            std::optional<float> temperature;
            std::optional<float> topP;
            std::optional<int32_t> topK;
            std::optional<float> presencePenalty;
            std::optional<float> repetitionPenalty;
            std::optional<juce::String> reasoning;     // The reasoning disabled, enabled or a reasoning level of the model (the default of the model if not defined)
            std::vector<juce::String> reasoningLevels; // The reasoning values supported by the model besides the disabled one (reported by the agent)

            ModelInfo() = default;
            explicit ModelInfo(juce::File const& file);
            explicit ModelInfo(juce::URL const& url);

            bool operator==(ModelInfo const& rhs) const noexcept;

            inline bool operator!=(ModelInfo const& rhs) const noexcept
            {
                return !(*this == rhs);
            }

            inline bool isValid() const
            {
                return modelFile.existsAsFile() || (serverUrl.isWellFormed() && modelId.isNotEmpty());
            }
        };

        // clang-format off
        enum class AttrType : size_t
        {
              agentBackend
            , modelInfo
            , effectiveState
            , mcpServer
            , mcpForCopilotApp
            , mcpForClaudeCode
            , mcpForCodex
            , mcpForLlamaCpp
            , mcpDocumentationTools
            , showAdvancedSettings
            , ragModelsDownload
            , localModelsDownload
        };
        
        using AttrContainer = Model::Container
        < Model::Attr<AttrType::agentBackend, AgentBackend, Model::Flag::basic>
        , Model::Attr<AttrType::modelInfo, ModelInfo, Model::Flag::basic>
        , Model::Attr<AttrType::effectiveState, ModelInfo, Model::Flag::notifying>
        , Model::Attr<AttrType::mcpServer, bool, Model::Flag::basic>
        , Model::Attr<AttrType::mcpForCopilotApp, bool, Model::Flag::basic>
        , Model::Attr<AttrType::mcpForClaudeCode, bool, Model::Flag::basic>
        , Model::Attr<AttrType::mcpForCodex, bool, Model::Flag::basic>
        , Model::Attr<AttrType::mcpForLlamaCpp, bool, Model::Flag::basic>
        , Model::Attr<AttrType::mcpDocumentationTools, bool, Model::Flag::basic>
        , Model::Attr<AttrType::showAdvancedSettings, bool, Model::Flag::basic>
        , Model::Attr<AttrType::ragModelsDownload, DownloadChoice, Model::Flag::basic>
        , Model::Attr<AttrType::localModelsDownload, DownloadChoice, Model::Flag::basic>
        >;
        // clang-format on

        class Accessor
        : public Model::Accessor<Accessor, AttrContainer>
        {
        public:
            using Model::Accessor<Accessor, AttrContainer>::Accessor;
            // clang-format off
            Accessor()
            : Accessor(AttrContainer({
                                          {AgentBackend::none}
                                        , {ModelInfo{}}
                                        , {ModelInfo{}}
                                        , {true}
                                        , {false}
                                        , {false}
                                        , {false}
                                        , {false}
                                        , {true}
                                        , {false}
                                        , {DownloadChoice::undecided}
                                        , {DownloadChoice::undecided}
                                    }))
            {
            }
            // clang-format on

            //! @brief Converts the settings of the previous versions.
            std::unique_ptr<juce::XmlElement> parseXml(juce::XmlElement const& xml, int version) override;
        };

        void initializeEngine();
        void releaseEngine();

        juce::File resolveDirectory(juce::File const& root);
        juce::File getSessionFile(juce::File const& documentFile);
        juce::File getCacheDirectory();
        juce::File getTempDirectory();
        juce::File getDownloadTempDirectory();
        juce::File getAbortFile();
        juce::File getTempHistoryFile();
        juce::File getTempExportDirectory();
        juce::File getTempSessionFile(juce::String const& name);
    } // namespace Neuralyzer
} // namespace Application

namespace XmlParser
{
    template <>
    void toXml<Application::Neuralyzer::ModelInfo>(juce::XmlElement& xml, juce::Identifier const& attributeName, Application::Neuralyzer::ModelInfo const& value);

    template <>
    auto fromXml<Application::Neuralyzer::ModelInfo>(juce::XmlElement const& xml, juce::Identifier const& attributeName, Application::Neuralyzer::ModelInfo const& defaultValue)
        -> Application::Neuralyzer::ModelInfo;
} // namespace XmlParser

ANALYSE_FILE_END
