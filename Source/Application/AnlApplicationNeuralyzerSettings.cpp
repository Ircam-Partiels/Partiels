#include "AnlApplicationNeuralyzerSettings.h"
#include "AnlApplicationInstance.h"
#include "AnlApplicationNeuralyzerAgentLocal.h"
#include "AnlApplicationNeuralyzerAgentRemote.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

namespace
{
    static juce::String toDisplayString(juce::String const& modelId, bool multimodal)
    {
        static auto const visionChar = juce::String(juce::CharPointer_UTF8(" \xf0\x9f\x95\xb6\xef\xb8\x8f")); // 🕶️
        // The split suffix of the first file of a split model is not displayed
        auto const split = Application::Neuralyzer::EngineLocal::getModelSplit(modelId);
        auto const path = split.has_value() ? split->prefix : modelId;
        auto const names = path.fromLastOccurrenceOf("/", false, false).upToLastOccurrenceOf(".gguf", false, false).replace("-", " ").trim();
        auto words = juce::StringArray::fromTokens(names, " ", "");
        words.trim();
        words.removeEmptyStrings();
        return words.joinIntoString(" ") + (multimodal ? visionChar : "");
    }

    static juce::String getReasoningName(juce::String const& value)
    {
        std::vector<std::pair<char const*, juce::String>> const names{
            {Application::Neuralyzer::reasoningDisabled, juce::translate("None")},
            {Application::Neuralyzer::reasoningEnabled, juce::translate("Enabled")},
            {"minimal", juce::translate("Minimal")},
            {"low", juce::translate("Low")},
            {"medium", juce::translate("Medium")},
            {"high", juce::translate("High")},
            {"xhigh", juce::translate("Extra High")},
            {"max", juce::translate("Maximum")}};
        auto const it = std::find_if(names.cbegin(), names.cend(), [&](auto const& name)
                                     {
                                         return value == name.first;
                                     });
        return it != names.cend() ? it->second : value;
    }
} // namespace

Application::Neuralyzer::SettingsContent::SettingsContent(Accessor& accessor)
: mAccessor(accessor)
, mBackend(juce::translate("Backend"), juce::translate("The backend used to run the agent"), "", {juce::translate("None"), juce::translate("Local"), juce::translate("Remote")}, [&](size_t index)
           {
               auto const backend = magic_enum::enum_cast<AgentBackend>(static_cast<int>(index)).value_or(AgentBackend::local);
               mAccessor.setAttr<AttrType::agentBackend>(backend, NotificationType::synchronous);
           })
, mRemoteUrl(juce::translate("Server URL"), juce::translate("The URL of the remote server (scheme and host, e.g. http://localhost:1234)"), [&](juce::String text)
             {
                 auto modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
                 modelInfo.serverUrl = juce::URL(text);
                 mAccessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
             })
, mModel(juce::translate("Model"), juce::translate("The model used by the agent"), "", {}, nullptr)
, mShowAdvancedSettings(juce::translate("Show Advanced Settings"), juce::translate("Show the advanced settings of the agent"), [&](bool value)
                        {
                            mAccessor.setAttr<AttrType::showAdvancedSettings>(value, NotificationType::synchronous);
                        })
, mReasoning(juce::translate("Reasoning"), juce::translate("The reasoning of the model before answering (the levels supported by the model): the reasoning can improve the quality of the answers to complex requests and the use of the tools but takes more time"), "", {}, [&](size_t index)
             {
                 // The first item is the default reasoning of the model
                 auto modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
                 modelInfo.reasoning = index > 0_z && index <= mReasoningValues.size() ? std::make_optional(mReasoningValues.at(index - 1_z)) : std::optional<juce::String>{};
                 mAccessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
             })
, mContextSize(juce::translate("Context Size"), juce::translate("The context size"), "", {static_cast<double>(minContextSize), static_cast<double>(maxContextSize)}, 1.0, [&](double value)
               {
                   auto modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
                   auto effectiveState = mAccessor.getAttr<AttrType::effectiveState>();
                   modelInfo.contextSize = mContextSize.entry.isOptional() ? std::optional<int32_t>{} : std::make_optional(static_cast<int32_t>(value));
                   effectiveState.contextSize = modelInfo.contextSize;
                   mAccessor.setAttr<AttrType::effectiveState>(effectiveState, NotificationType::synchronous);
                   mAccessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
               })
, mBatchSize(juce::translate("Batch Size"), juce::translate("The batch size"), "", {static_cast<double>(minBatchSize), static_cast<double>(maxBatchSize)}, 1.0, [&](double value)
             {
                 auto modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
                 auto effectiveState = mAccessor.getAttr<AttrType::effectiveState>();
                 modelInfo.batchSize = mBatchSize.entry.isOptional() ? std::optional<int32_t>{} : std::make_optional(static_cast<int32_t>(value));
                 effectiveState.batchSize = modelInfo.batchSize;
                 mAccessor.setAttr<AttrType::effectiveState>(effectiveState, NotificationType::synchronous);
                 mAccessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
             })
, mMinP(juce::translate("Min. Probability"), juce::translate("Minimum probability for sampling"), "", {0.0, 1.0}, 0.01, [&](double value)
        {
            auto modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
            auto effectiveState = mAccessor.getAttr<AttrType::effectiveState>();
            modelInfo.minP = mMinP.entry.isOptional() ? std::optional<float>{} : std::make_optional(static_cast<float>(value));
            effectiveState.minP = modelInfo.minP;
            mAccessor.setAttr<AttrType::effectiveState>(effectiveState, NotificationType::synchronous);
            mAccessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
        })
, mTemperature(juce::translate("Temperature"), juce::translate("Temperature for sampling"), "", {0.0, 2.0}, 0.01, [&](double value)
               {
                   auto modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
                   auto effectiveState = mAccessor.getAttr<AttrType::effectiveState>();
                   modelInfo.temperature = mTemperature.entry.isOptional() ? std::optional<float>{} : std::make_optional(static_cast<float>(value));
                   effectiveState.temperature = modelInfo.temperature;
                   mAccessor.setAttr<AttrType::effectiveState>(effectiveState, NotificationType::synchronous);
                   mAccessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
               })
, mTopP(juce::translate("Top P"), juce::translate("Top-p (nucleus) sampling probability"), "", {0.0, 1.0}, 0.01, [&](double value)
        {
            auto modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
            auto effectiveState = mAccessor.getAttr<AttrType::effectiveState>();
            modelInfo.topP = mTopP.entry.isOptional() ? std::optional<float>{} : std::make_optional(static_cast<float>(value));
            effectiveState.topP = modelInfo.topP;
            mAccessor.setAttr<AttrType::effectiveState>(effectiveState, NotificationType::synchronous);
            mAccessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
        })
, mTopK(juce::translate("Top K"), juce::translate("Top-k sampling (number of top tokens to consider)"), "", {static_cast<double>(minTopK), static_cast<double>(maxTopK)}, 1.0, [&](double value)
        {
            auto modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
            auto effectiveState = mAccessor.getAttr<AttrType::effectiveState>();
            modelInfo.topK = mTopK.entry.isOptional() ? std::optional<int32_t>{} : std::make_optional(static_cast<int32_t>(value));
            effectiveState.topK = modelInfo.topK;
            mAccessor.setAttr<AttrType::effectiveState>(effectiveState, NotificationType::synchronous);
            mAccessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
        })
, mPresencePenalty(juce::translate("Presence Penalty"), juce::translate("Penalty for token presence in previous text"), "", {-2.0, 2.0}, 0.01, [&](double value)
                   {
                       auto modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
                       auto effectiveState = mAccessor.getAttr<AttrType::effectiveState>();
                       modelInfo.presencePenalty = mPresencePenalty.entry.isOptional() ? std::optional<float>{} : std::make_optional(static_cast<float>(value));
                       effectiveState.presencePenalty = modelInfo.presencePenalty;
                       mAccessor.setAttr<AttrType::effectiveState>(effectiveState, NotificationType::synchronous);
                       mAccessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
                   })
, mRepetitionPenalty(juce::translate("Repetition Penalty"), juce::translate("Penalty for repeating tokens"), "", {1.0, 2.0}, 0.01, [&](double value)
                     {
                         auto modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
                         auto effectiveState = mAccessor.getAttr<AttrType::effectiveState>();
                         modelInfo.repetitionPenalty = mRepetitionPenalty.entry.isOptional() ? std::optional<float>{} : std::make_optional(static_cast<float>(value));
                         effectiveState.repetitionPenalty = modelInfo.repetitionPenalty;
                         mAccessor.setAttr<AttrType::effectiveState>(effectiveState, NotificationType::synchronous);
                         mAccessor.setAttr<AttrType::modelInfo>(modelInfo, NotificationType::synchronous);
                     })
, mNeuralyzerDirectory(juce::translate("Agent Directory"), juce::translate("Reveal the directory where agent data is stored"), []()
                       {
                           auto const root = juce::File::getSpecialLocation(juce::File::SpecialLocationType::userApplicationDataDirectory);
                           resolveDirectory(root).revealToUser();
                       })
, mContextDirectory(juce::translate("Context Directory"), juce::translate("Reveal the directory of the Markdown files (.md) added to the documentation searched by the agent and the MCP server (the files are indexed at startup)"), []()
                    {
                        auto const directory = Rag::getContextDirectory();
                        [[maybe_unused]] auto const result = directory.createDirectory();
                        MiscWeakAssert(result.wasOk());
                        directory.revealToUser();
                    })
, mReloadContextButton(ScalableImage::fromSvg(AnlIconsData::Reload_svg, AnlIconsData::Reload_svgSize))
, mRagEngineDownload(juce::translate("Download RAG models"), juce::translate("Download the RAG embedding and reranker models automatically"), [&]()
                     {
                         mAccessor.setAttr<AttrType::ragModelsDownload>(DownloadChoice::accepted, NotificationType::synchronous);
                         Rag::downloadModelsIfNecessary();
                     })
, mMcpServer(juce::translate("MCP Server"), juce::translate("Allow the external applications (Claude, ChatGPT, GitHub Copilot, llama.cpp...) to access Partiels with the Model Context Protocol"), [&](bool state)
             {
                 mAccessor.setAttr<AttrType::mcpServer>(state, NotificationType::synchronous);
             })
, mMcpForClaudeApp(juce::translate("MCP for the Claude Desktop Application"), juce::translate("Open the Partiels extension in the Claude desktop application to install or uninstall it"), []()
                   {
                       auto const result = Mcp::Server::openClaudeExtension();
                       if(result.failed())
                       {
                           auto const options = juce::MessageBoxOptions()
                                                    .withIconType(juce::AlertWindow::WarningIcon)
                                                    .withTitle(juce::translate("Failed to open the Claude extension"))
                                                    .withMessage(result.getErrorMessage())
                                                    .withButton(juce::translate("Ok"), 0);
                           juce::AlertWindow::showAsync(options, nullptr);
                       }
                   })
, mMcpForCopilotApp(juce::translate("MCP for the GitHub Copilot"), juce::translate("MCP for the GitHub Copilot"), [&](bool state)
                    {
                        mAccessor.setAttr<AttrType::mcpForCopilotApp>(state, NotificationType::synchronous);
                    })
, mMcpForClaudeCode(juce::translate("MCP for Claude Code"), juce::translate("Register Partiels in the user configuration of Claude Code (FLPATH), shared by its command line and its extensions for the IDEs").replace("FLPATH", "~/.claude.json"), [&](bool state)
                    {
                        mAccessor.setAttr<AttrType::mcpForClaudeCode>(state, NotificationType::synchronous);
                    })
, mMcpForCodex(juce::translate("MCP for ChatGPT and Codex"), juce::translate("Register Partiels in the configuration of Codex (FLPATH), shared by the ChatGPT desktop application, the command line of Codex and its extensions for the IDEs").replace("FLPATH", "~/.codex/config.toml"), [&](bool state)
               {
                   mAccessor.setAttr<AttrType::mcpForCodex>(state, NotificationType::synchronous);
               })
, mMcpForLlamaCpp(juce::translate("MCP for the Llama.cpp Server"), juce::translate("MCP for the Llama.cpp Server (run llama-server with --mcp-servers-config \"FLPATH\")").replace("FLPATH", Mcp::Server::getLlamaCppConfigFile().getFullPathName()), [&](bool state)
                  {
                      mAccessor.setAttr<AttrType::mcpForLlamaCpp>(state, NotificationType::synchronous);
                  })
, mMcpDocumentationTools(juce::translate("MCP Documentation Tools"), juce::translate("Allow the external MCP clients to search and load the documentation with the tools search_docs and load_docs (the agent always has access to these tools)"), [&](bool state)
                         {
                             mAccessor.setAttr<AttrType::mcpDocumentationTools>(state, NotificationType::synchronous);
                         })
{
    addAndMakeVisible(mBackend);
    addAndMakeVisible(mBackendSeparator);
    mBackendSeparator.setSize(1, 1);

    addAndMakeVisible(mRemoteUrl);
    mModel.entry.setTextWhenNothingSelected(juce::translate("Select a model"));
    mModel.entry.setTextWhenNoChoicesAvailable(juce::translate("No model installed"));
    mModel.entry.onShowPopup = std::bind(&SettingsContent::showModelMenu, this);
    addAndMakeVisible(mModel);
    addAndMakeVisible(mShowAdvancedSettings);
    addAndMakeVisible(mReasoning);
    addAndMakeVisible(mContextSize);
    mContextSize.entry.setOptionalSupported(true, juce::translate("Default"));
    addAndMakeVisible(mBatchSize);
    mBatchSize.entry.setOptionalSupported(true, juce::translate("Default"));
    addAndMakeVisible(mMinP);
    mMinP.entry.setOptionalSupported(true, juce::translate("Default"));
    addAndMakeVisible(mTemperature);
    mTemperature.entry.setOptionalSupported(true, juce::translate("Default"));
    addAndMakeVisible(mTopP);
    mTopP.entry.setOptionalSupported(true, juce::translate("Default"));
    addAndMakeVisible(mTopK);
    mTopK.entry.setOptionalSupported(true, juce::translate("Default"));
    addAndMakeVisible(mPresencePenalty);
    mPresencePenalty.entry.setOptionalSupported(true, juce::translate("Default"));
    addAndMakeVisible(mRepetitionPenalty);
    mRepetitionPenalty.entry.setOptionalSupported(true, juce::translate("Default"));
    addAndMakeVisible(mNeuralyzerDirectory);
    addAndMakeVisible(mContextDirectory);
    mReloadContextButton.onClick = []()
    {
        Instance::get().getNeuralyzerAgent().updateRagIndex();
    };
    mReloadContextButton.setTooltip(juce::translate("Reload the documentation of the context directory"));
    mReloadContextButton.setPadding(3);
    mReloadContextButton.setWantsKeyboardFocus(false);
    addAndMakeVisible(mReloadContextButton);
    addAndMakeVisible(mRagEngineDownload);
    addAndMakeVisible(mMcpSeparator);
    mMcpSeparator.setSize(1, 1);
    addAndMakeVisible(mMcpServer);
    addAndMakeVisible(mMcpForClaudeApp);
    addAndMakeVisible(mMcpForCopilotApp);
    addAndMakeVisible(mMcpForClaudeCode);
    addAndMakeVisible(mMcpForCodex);
    addAndMakeVisible(mMcpForLlamaCpp);
    addAndMakeVisible(mMcpDocumentationTools);

    mListener.onAttrChanged = [this](Accessor const& acsr, AttrType attr)
    {
        switch(attr)
        {
            case AttrType::modelInfo:
            case AttrType::effectiveState:
            case AttrType::ragModelsDownload:
            case AttrType::localModelsDownload:
                break;
            case AttrType::agentBackend:
            case AttrType::showAdvancedSettings:
            {
                auto const backend = acsr.getAttr<AttrType::agentBackend>();
                // The sampling parameters are only supported by the local backend
                auto const showAdvancedSettings = backend != AgentBackend::none && acsr.getAttr<AttrType::showAdvancedSettings>();
                auto const showSamplingSettings = backend == AgentBackend::local && showAdvancedSettings;
                auto const index = magic_enum::enum_index(backend).value_or(0_z);
                mBackend.entry.setSelectedItemIndex(static_cast<int>(index), juce::NotificationType::dontSendNotification);
                mBackendSeparator.setVisible(backend != AgentBackend::none);
                mRemoteUrl.setVisible(backend == AgentBackend::remote);
                mModel.setVisible(backend != AgentBackend::none);
                mShowAdvancedSettings.entry.setToggleState(acsr.getAttr<AttrType::showAdvancedSettings>(), juce::NotificationType::dontSendNotification);
                mShowAdvancedSettings.setVisible(backend != AgentBackend::none);
                mReasoning.setVisible(showAdvancedSettings);
                mContextSize.setVisible(showSamplingSettings);
                mBatchSize.setVisible(showSamplingSettings);
                mMinP.setVisible(showSamplingSettings);
                mTemperature.setVisible(showSamplingSettings);
                mTopP.setVisible(showSamplingSettings);
                mTopK.setVisible(showSamplingSettings);
                mPresencePenalty.setVisible(showSamplingSettings);
                mRepetitionPenalty.setVisible(showSamplingSettings);
                mNeuralyzerDirectory.setVisible(backend == AgentBackend::local);
                resized();
                break;
            }
            case AttrType::mcpServer:
            {
                auto const state = acsr.getAttr<AttrType::mcpServer>();
                mMcpServer.entry.setToggleState(state, juce::NotificationType::dontSendNotification);
                // The clients can only access Partiels when the server is enabled
                mMcpForClaudeApp.setEnabled(state);
                mMcpForCopilotApp.setEnabled(state);
                mMcpForClaudeCode.setEnabled(state);
                mMcpForCodex.setEnabled(state);
                mMcpForLlamaCpp.setEnabled(state);
                mMcpDocumentationTools.setEnabled(state);
                break;
            }
            case AttrType::mcpForCopilotApp:
            {
                mMcpForCopilotApp.entry.setToggleState(acsr.getAttr<AttrType::mcpForCopilotApp>(), juce::NotificationType::dontSendNotification);
                break;
            }
            case AttrType::mcpForClaudeCode:
            {
                mMcpForClaudeCode.entry.setToggleState(acsr.getAttr<AttrType::mcpForClaudeCode>(), juce::NotificationType::dontSendNotification);
                break;
            }
            case AttrType::mcpForCodex:
            {
                mMcpForCodex.entry.setToggleState(acsr.getAttr<AttrType::mcpForCodex>(), juce::NotificationType::dontSendNotification);
                break;
            }
            case AttrType::mcpForLlamaCpp:
            {
                mMcpForLlamaCpp.entry.setToggleState(acsr.getAttr<AttrType::mcpForLlamaCpp>(), juce::NotificationType::dontSendNotification);
                break;
            }
            case AttrType::mcpDocumentationTools:
            {
                mMcpDocumentationTools.entry.setToggleState(acsr.getAttr<AttrType::mcpDocumentationTools>(), juce::NotificationType::dontSendNotification);
                break;
            }
        }

        auto const setEntryValue = [&](auto& entry, auto const& value, auto const& defaultValue)
        {
            if(value.has_value())
            {
                entry.setValue(static_cast<double>(value.value()), juce::NotificationType::dontSendNotification);
            }
            else if(defaultValue.has_value())
            {
                if constexpr(std::is_same_v<std::decay_t<decltype(defaultValue)>, std::optional<float>>)
                {
                    entry.setText(juce::translate("VALSTR (Default)").replace("VALSTR", juce::String(defaultValue.value(), 2)), juce::NotificationType::dontSendNotification);
                }
                else
                {
                    entry.setText(juce::translate("VALSTR (Default)").replace("VALSTR", juce::String(defaultValue.value())), juce::NotificationType::dontSendNotification);
                }
            }
            else
            {
                entry.setText(juce::translate("Default"), juce::NotificationType::dontSendNotification);
            }
        };
        auto const modelInfo = acsr.getAttr<AttrType::modelInfo>();
        auto const defaultState = acsr.getAttr<AttrType::effectiveState>();
        mRemoteUrl.entry.setText(modelInfo.serverUrl.toString(true), juce::NotificationType::dontSendNotification);
        auto const contextSizeLimit = std::max(defaultState.contextSizeLimit.value_or(maxContextSize), minContextSize);
        mContextSize.entry.setRange({static_cast<double>(minContextSize), static_cast<double>(contextSizeLimit)}, 1.0, juce::NotificationType::dontSendNotification);
        setEntryValue(mContextSize.entry, modelInfo.contextSize, defaultState.contextSize);
        setEntryValue(mBatchSize.entry, modelInfo.batchSize, defaultState.batchSize);
        setEntryValue(mMinP.entry, modelInfo.minP, defaultState.minP);
        setEntryValue(mTemperature.entry, modelInfo.temperature, defaultState.temperature);
        setEntryValue(mTopP.entry, modelInfo.topP, defaultState.topP);
        setEntryValue(mTopK.entry, modelInfo.topK, defaultState.topK);
        setEntryValue(mPresencePenalty.entry, modelInfo.presencePenalty, defaultState.presencePenalty);
        setEntryValue(mRepetitionPenalty.entry, modelInfo.repetitionPenalty, defaultState.repetitionPenalty);

        // The list only contains the reasoning values supported by the model (the selected value is kept until the
        // model reports its values) and the default value of the model if it is known
        mReasoningValues.clear();
        if(!defaultState.reasoningLevels.empty())
        {
            mReasoningValues.push_back(reasoningDisabled);
            mReasoningValues.insert(mReasoningValues.end(), defaultState.reasoningLevels.cbegin(), defaultState.reasoningLevels.cend());
        }
        if(modelInfo.reasoning.has_value() && std::find(mReasoningValues.cbegin(), mReasoningValues.cend(), modelInfo.reasoning.value()) == mReasoningValues.cend())
        {
            mReasoningValues.push_back(modelInfo.reasoning.value());
        }
        mReasoning.entry.clear(juce::NotificationType::dontSendNotification);
        auto const hasDefaultName = !modelInfo.reasoning.has_value() && defaultState.reasoning.has_value();
        mReasoning.entry.addItem(hasDefaultName ? juce::translate("VALSTR (Default)").replace("VALSTR", getReasoningName(defaultState.reasoning.value())) : juce::translate("Default"), 1);
        for(auto index = 0_z; index < mReasoningValues.size(); ++index)
        {
            mReasoning.entry.addItem(getReasoningName(mReasoningValues.at(index)), static_cast<int>(index) + 2);
        }
        auto const reasoningIt = modelInfo.reasoning.has_value() ? std::find(mReasoningValues.cbegin(), mReasoningValues.cend(), modelInfo.reasoning.value()) : mReasoningValues.cend();
        auto const reasoningIndex = reasoningIt != mReasoningValues.cend() ? std::distance(mReasoningValues.cbegin(), reasoningIt) + 1 : 0;
        mReasoning.entry.setSelectedItemIndex(static_cast<int>(reasoningIndex), juce::NotificationType::dontSendNotification);
        postCommandMessage(0);
    };

    setSize(300, 200);
    Instance::get().getNeuralyzerDownloaderManager().addChangeListener(this);
    mAccessor.addListener(mListener, NotificationType::synchronous);
}

void Application::Neuralyzer::SettingsContent::showModelMenu()
{
    juce::PopupMenu menu;
    auto const modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
    auto const backend = mAccessor.getAttr<AttrType::agentBackend>();
    if(backend == AgentBackend::remote)
    {
        auto const remoteModels = AgentRemote::getAvailableModels(modelInfo.serverUrl);
        for(auto const& remoteModel : remoteModels)
        {
            auto const isCurrent = remoteModel.first == modelInfo.modelId;
            menu.addItem(toDisplayString(remoteModel.first, remoteModel.second), true, isCurrent, [=, this]()
                         {
                             mAccessor.setAttr<AttrType::effectiveState>(ModelInfo{}, NotificationType::synchronous);
                             // The reasoning returns to the default of the model as the other parameters
                             auto currentModelInfo = mAccessor.getAttr<AttrType::modelInfo>();
                             currentModelInfo.modelId = remoteModel.first;
                             currentModelInfo.reasoning.reset();
                             mAccessor.setAttr<AttrType::modelInfo>(currentModelInfo, NotificationType::synchronous);
                         });
        }
    }
    else
    {
        auto localModels = AgentLocal::getAvailableModels();
        auto const currentModel = modelInfo.modelFile;
        auto const selectModel = [this](juce::File const& modelFile)
        {
            auto files = EngineLocal::getModelFiles(modelFile);
            files.push_back(AgentLocal::getProjectorForModel(modelFile));
            files.push_back(AgentLocal::getMtpForModel(modelFile));
            auto const size = std::accumulate(files.cbegin(), files.cend(), juce::int64{0}, [](juce::int64 sum, juce::File const& file)
                                              {
                                                  return sum + file.getSize();
                                              });
            juce::WeakReference<juce::Component> const weakReference(this);
            AgentLocal::confirmModelSize(AgentLocal::getModelName(modelFile), size, [=, this]()
                                         {
                                             if(weakReference.get() == nullptr)
                                             {
                                                 return;
                                             }
                                             mAccessor.setAttr<AttrType::effectiveState>(ModelInfo{}, NotificationType::synchronous);
                                             mAccessor.setAttr<AttrType::modelInfo>(ModelInfo(modelFile), NotificationType::synchronous);
                                         });
        };
        for(auto const& defaultModel : AgentLocal::getDefaultModelBundles())
        {
            auto const modelFile = defaultModel.modelFile;
            auto const bundleFiles = AgentLocal::getModelBundleFiles(defaultModel);
            auto const isNotDownloading = std::none_of(bundleFiles.cbegin(), bundleFiles.cend(), [](auto const& bundleFile)
                                                       {
                                                           return Instance::get().getNeuralyzerDownloaderManager().isDownloading(bundleFile.first);
                                                       });
            auto const localModelIt = localModels.find(defaultModel.modelFile);
            if(localModelIt == localModels.end())
            {
                static const auto downloadIndicator = juce::CharPointer_UTF8(" \xf0\x9f\x8c\x90"); // 🌐
                auto const displayName = toDisplayString(modelFile.getFileName(), !defaultModel.projectorUrl.isEmpty());
                menu.addItem(displayName + juce::String(downloadIndicator), isNotDownloading, false, [=]()
                             {
                                 AgentLocal::confirmModelSize(AgentLocal::getModelName(modelFile), defaultModel.size, [=]()
                                                              {
                                                                  auto& accessor = Instance::get().getApplicationAccessor().getAcsr<AcsrType::neuralyzer>();
                                                                  accessor.setAttr<AttrType::localModelsDownload>(DownloadChoice::accepted, NotificationType::synchronous);
                                                                  AgentLocal::downloadModelBundle(defaultModel, true);
                                                              });
                             });
            }
            else
            {
                auto const projectorFile = AgentLocal::getProjectorForModel(modelFile);
                auto const displayName = toDisplayString(modelFile.getFileName(), projectorFile.existsAsFile());
                menu.addItem(displayName, true, modelFile == currentModel, [=]()
                             {
                                 selectModel(modelFile);
                             });
                localModels.erase(localModelIt);

                // The download of the other files of a split model, of the multimodal projector or of the MTP model
                // might have failed
                auto const isMissing = std::any_of(bundleFiles.cbegin(), bundleFiles.cend(), [](auto const& bundleFile)
                                                   {
                                                       return !bundleFile.first.existsAsFile();
                                                   });
                if(isMissing)
                {
                    static const auto downloadIndicator = juce::CharPointer_UTF8(" \xf0\x9f\x8c\x90"); // 🌐
                    auto const name = juce::translate("Download the missing files of MDLNAME").replace("MDLNAME", AgentLocal::getModelName(modelFile));
                    menu.addItem(name + juce::String(downloadIndicator), isNotDownloading, false, [=, this]()
                                 {
                                     mAccessor.setAttr<AttrType::localModelsDownload>(DownloadChoice::accepted, NotificationType::synchronous);
                                     AgentLocal::downloadModelBundle(defaultModel, true);
                                 });
                }
            }
        }

        if(menu.getNumItems() > 0 && !localModels.empty())
        {
            menu.addSeparator();
        }
        for(auto const& modelFile : localModels)
        {
            auto const projectorFile = AgentLocal::getProjectorForModel(modelFile);
            auto const displayName = toDisplayString(modelFile.getFileName(), projectorFile.existsAsFile());
            menu.addItem(displayName, true, modelFile == currentModel, [=]()
                         {
                             selectModel(modelFile);
                         });
        }
    }
    auto& lf = getLookAndFeel();
    menu.setLookAndFeel(&lf);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(mModel.entry).withDeletionCheck(*this), [this](int)
                       {
                           mModel.entry.hidePopup();
                       });
}

Application::Neuralyzer::SettingsContent::~SettingsContent()
{
    Instance::get().getNeuralyzerDownloaderManager().removeChangeListener(this);
    mAccessor.removeListener(mListener);
}

void Application::Neuralyzer::SettingsContent::resized()
{
    auto bounds = getLocalBounds().withHeight(std::numeric_limits<int>::max());
    auto const setBounds = [&](juce::Component& component)
    {
        if(component.isVisible())
        {
            component.setBounds(bounds.removeFromTop(component.getHeight()));
        }
    };
    setBounds(mBackend);
    setBounds(mBackendSeparator);
    setBounds(mRemoteUrl);
    setBounds(mModel);
    setBounds(mShowAdvancedSettings);
    setBounds(mReasoning);
    setBounds(mContextSize);
    setBounds(mBatchSize);
    setBounds(mMinP);
    setBounds(mTemperature);
    setBounds(mTopP);
    setBounds(mTopK);
    setBounds(mPresencePenalty);
    setBounds(mRepetitionPenalty);
    setBounds(mNeuralyzerDirectory);
    setBounds(mContextDirectory);
    {
        // The button is placed in the right margin of the property (above it) and is aligned with the toggle buttons of the properties
        auto contextBounds = mContextDirectory.getBounds();
        mReloadContextButton.setBounds(contextBounds.removeFromRight(contextBounds.getHeight()).reduced(2));
    }
    setBounds(mRagEngineDownload);
    for(auto const& view : mDownloadViews)
    {
        setBounds(*view.get());
    }
    setBounds(mMcpSeparator);
    setBounds(mMcpServer);
    setBounds(mMcpForClaudeApp);
    setBounds(mMcpForCopilotApp);
    setBounds(mMcpForClaudeCode);
    setBounds(mMcpForCodex);
    setBounds(mMcpForLlamaCpp);
    setBounds(mMcpDocumentationTools);
    setSize(bounds.getWidth(), bounds.getY() + 2);
}

void Application::Neuralyzer::SettingsContent::changeListenerCallback([[maybe_unused]] juce::ChangeBroadcaster* source)
{
    postCommandMessage(0);
}

void Application::Neuralyzer::SettingsContent::handleCommandMessage([[maybe_unused]] int commandId)
{
    if(!isShowing())
    {
        return;
    }

    // Update the list of downloading models
    auto const processes = Instance::get().getNeuralyzerDownloaderManager().getProcesses();
    mDownloadViews.clear();
    mDownloadViews.reserve(processes.size());
    for(auto& process : processes)
    {
        auto view = std::make_unique<Neuralyzer::Downloader::View>(process);
        addAndMakeVisible(view.get());
        mDownloadViews.push_back(std::move(view));
    }

    // Update the model menu and selected model
    auto const backend = mAccessor.getAttr<AttrType::agentBackend>();
    auto const modelInfo = mAccessor.getAttr<AttrType::modelInfo>();
    switch(backend)
    {
        case AgentBackend::none:
            break;
        case AgentBackend::local:
        {
            auto const localModels = AgentLocal::getAvailableModels();
            auto const modelIt = localModels.find(modelInfo.modelFile);
            if(modelIt != localModels.cend() && modelIt->existsAsFile())
            {
                auto const associatedProjector = AgentLocal::getProjectorForModel(*modelIt);
                auto const displayName = toDisplayString(modelIt->getFileName(), associatedProjector.existsAsFile());
                mModel.entry.setText(displayName, juce::NotificationType::dontSendNotification);
            }
            else if(modelInfo.modelFile == juce::File{})
            {
                mModel.entry.setTextWhenNothingSelected(juce::translate("Select a model"));
                mModel.entry.setSelectedId(0, juce::NotificationType::dontSendNotification);
            }
            else if(!modelInfo.modelFile.existsAsFile())
            {
                mModel.entry.setTextWhenNothingSelected(juce::translate("Model cannot be found"));
                mModel.entry.setSelectedId(0, juce::NotificationType::dontSendNotification);
            }
            else
            {
                mModel.entry.setTextWhenNothingSelected(juce::translate("Select a model"));
                mModel.entry.setSelectedId(0, juce::NotificationType::dontSendNotification);
            }
            break;
        }
        case AgentBackend::remote:
        {
            auto const remoteModels = AgentRemote::getAvailableModels(modelInfo.serverUrl);
            auto const it = std::find_if(remoteModels.cbegin(), remoteModels.cend(), [&](auto const& remoteModel)
                                         {
                                             return remoteModel.first == modelInfo.modelId;
                                         });
            if(it != remoteModels.cend() && !modelInfo.modelId.isEmpty())
            {
                auto const displayName = toDisplayString(it->first, it->second);
                mModel.entry.setText(displayName, juce::NotificationType::dontSendNotification);
            }
            else if(modelInfo.modelId.isEmpty())
            {
                mModel.entry.setTextWhenNothingSelected(juce::translate("Select a model"));
                mModel.entry.setSelectedId(0, juce::NotificationType::dontSendNotification);
            }
            else if(!modelInfo.modelId.isEmpty())
            {
                mModel.entry.setTextWhenNothingSelected(juce::translate("Model cannot be found"));
                mModel.entry.setSelectedId(0, juce::NotificationType::dontSendNotification);
            }
            else
            {
                mModel.entry.setTextWhenNothingSelected(juce::translate("Select a model"));
                mModel.entry.setSelectedId(0, juce::NotificationType::dontSendNotification);
            }
            break;
        }
    }

    auto const embeddingModelFile = Rag::getEmbeddingModelFile();
    auto const hasEmbeddingModel = embeddingModelFile.existsAsFile() || std::any_of(processes.cbegin(), processes.cend(), [&](auto const& process)
                                                                                    {
                                                                                        return process.get().getOutputFile() == embeddingModelFile;
                                                                                    });
    auto const rerankerModelFile = Rag::getRerankerModelFile();
    auto const hasRerankerModel = rerankerModelFile.existsAsFile() || std::any_of(processes.cbegin(), processes.cend(), [&](auto const& process)
                                                                                  {
                                                                                      return process.get().getOutputFile() == rerankerModelFile;
                                                                                  });
    mRagEngineDownload.setVisible(!hasEmbeddingModel || !hasRerankerModel);
    // The documentation can only be indexed with the RAG models
    mReloadContextButton.setEnabled(embeddingModelFile.existsAsFile() && rerankerModelFile.existsAsFile());
    resized();
}

void Application::Neuralyzer::SettingsContent::visibilityChanged()
{
    postCommandMessage(0);
}

Application::Neuralyzer::SettingsPanel::SettingsPanel(Accessor& accessor)
: mContent(accessor)
{
    setContent(juce::translate("Agent Settings"), &mContent);
}

Application::Neuralyzer::SettingsPanel::~SettingsPanel()
{
    setContent("", nullptr);
}

void Application::Neuralyzer::SettingsPanel::visibilityChanged()
{
    mContent.visibilityChanged();
}

class ModelDisplayNameTest
: public juce::UnitTest
{
public:
    ModelDisplayNameTest()
    : juce::UnitTest("Neuralyzer Model Display Name", "Application")
    {
    }

    ~ModelDisplayNameTest() override = default;

    void runTest() override
    {
        beginTest("Local Models");
        {
            expectEquals(toDisplayString("Qwen3.5-4B-Q4_K_M.gguf", false), juce::String("Qwen3.5 4B Q4_K_M"));
            expectEquals(toDisplayString("Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf", false), juce::String("Qwen4 35B A3B Q4_K_M"));
            auto const file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf");
            expectEquals(toDisplayString(file.getFileName(), false), juce::String("Qwen4 35B A3B Q4_K_M"));
        }

        beginTest("Remote Models");
        {
            expectEquals(toDisplayString("unsloth/Qwen3.5-9B-GGUF", false), juce::String("Qwen3.5 9B GGUF"));
        }
    }
};

static ModelDisplayNameTest modelDisplayNameTest;

ANALYSE_FILE_END
