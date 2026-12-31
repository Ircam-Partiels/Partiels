#include "AnlApplicationNeuralyzerAgentLocal.h"
#include "AnlApplicationInstance.h"
#include <AnlResourceData.h>

// The audio formats decoded by the multimodal projectors of llama.cpp (mtmd)
static bool isMediaAudioFileForInjection(juce::File const& file)
{
    return file.hasFileExtension("wav;mp3;flac;riff");
}

static bool isMediaImageFileForInjection(juce::File const& file)
{
    return file.hasFileExtension("png;jpg;jpeg");
}

static bool isMediaTextFile(juce::File const& file)
{
    return file.hasFileExtension("txt;md;json;xml;csv;lab;cue");
}

ANALYSE_FILE_BEGIN

static common_chat_msg formatToolCall(common_chat_msg const& message, bool appendInstructions)
{
    auto const unquote = [](std::string const& str) -> std::string
    {
        return juce::String(str).replace(R"(\")", R"(")").toStdString();
    };

    static auto constexpr fmtErrorMsg = "\n\nWarning: The tool call had error. Be careful with further tool calls. Call one tool at a time and split complex tasks into smaller steps.";

    auto fmtMsg = message;
    fmtMsg.content.clear();
    fmtMsg.content += "Tool Call Result:\n";
    fmtMsg.content += "- ID: " + message.tool_call_id + "\n";
    fmtMsg.content += "- Name: " + message.tool_name + "\n";
    nlohmann::json parsed;
    try
    {
        parsed = nlohmann::json::parse(message.content);
    }
    catch(std::exception const& e)
    {
        fmtMsg.content += "- Status: ERROR\n";
        fmtMsg.content += "- Message:\nException during parsing: " + std::string(e.what());
        if(appendInstructions)
        {
            fmtMsg.content += fmtErrorMsg;
        }
        return fmtMsg;
    }
    catch(...)
    {
        fmtMsg.content += "- Status: ERROR\n";
        fmtMsg.content += "- Message:\nException during parsing: Unknown";
        if(appendInstructions)
        {
            fmtMsg.content += fmtErrorMsg;
        }
        return fmtMsg;
    }

    if(!parsed.is_object())
    {
        fmtMsg.content += "- Status: ERROR\n";
        fmtMsg.content += "- Message:\nInvalid response format: " + parsed.dump();
        if(appendInstructions)
        {
            fmtMsg.content += fmtErrorMsg;
        }
        return fmtMsg;
    }

    if(parsed.contains("error"))
    {
        fmtMsg.content += "- Status: ERROR\n";
        if(parsed.at("error").is_object())
        {
            auto const& error = parsed.at("error");
            if(error.contains("code") && error.at("code").is_number())
            {
                fmtMsg.content += "- Code: " + std::to_string(error.at("code").get<int>()) + "\n";
            }
            if(error.contains("message") && error.at("message").is_string())
            {
                fmtMsg.content += "- Message:\n" + unquote(error.at("message").get<std::string>()) + "\n";
            }
        }
        else
        {
            fmtMsg.content += "- Message:\n" + unquote(parsed.at("error").dump()) + "\n";
        }
        if(appendInstructions)
        {
            fmtMsg.content += fmtErrorMsg;
        }
        return fmtMsg;
    }

    // The content may be missing, empty or without text
    auto const text = [&]() -> std::string
    {
        auto const content = parsed.find("content");
        if(content == parsed.end() || !content->is_array() || content->empty() || !content->front().is_object())
        {
            return "(empty)";
        }
        auto const textIt = content->front().find("text");
        return textIt != content->front().end() && textIt->is_string() ? unquote(textIt->get<std::string>()) : "(empty)";
    }();
    if(parsed.value("isError", false))
    {
        fmtMsg.content += "- Status: FAILED\n";
        fmtMsg.content += "- Message:\n" + text + "\n";
        if(appendInstructions)
        {
            static auto constexpr failErrorMsg = "\n\nWarning: The tool call had error. Be careful with further tool calls. Call one tool at a time and split complex tasks into smaller steps. If necessary, ensure your response is accurate based on the current state of the document.";
            fmtMsg.content += failErrorMsg;
        }
    }
    else
    {
        fmtMsg.content += "- Status: SUCCESSFUL\n";
        fmtMsg.content += "- Result:\n" + text + "\n";
        if(appendInstructions)
        {
            static auto constexpr successMsg = "\n\nBased on these results, provide your final answer or call more tools if needed. If necessary, ensure your response is accurate based on the current state of the document.";
            fmtMsg.content += successMsg;
        }
    }
    return fmtMsg;
}

juce::File Application::Neuralyzer::AgentLocal::getDefaultModelDirectory()
{
    auto const root = juce::File::getSpecialLocation(juce::File::SpecialLocationType::userApplicationDataDirectory);
    return resolveDirectory(root).getChildFile("Models");
}

std::set<juce::File> Application::Neuralyzer::AgentLocal::getAvailableModels()
{
    std::set<juce::File> models;
    auto const addModelsFromDirectory = [&](juce::File const& root)
    {
        auto const listedModels = root.findChildFiles(juce::File::TypesOfFileToFind::findFiles, true, "*.gguf");
        for(auto const& model : listedModels)
        {
            // A split model is only loaded from its first file
            auto const fileName = model.getFileName();
            auto const split = EngineLocal::getModelSplit(fileName);
            if(!fileName.containsIgnoreCase("mmproj") && !fileName.containsIgnoreCase("mtp") && (!split.has_value() || split->index == 0))
            {
                models.insert(model);
            }
        }
    };

    // Partiels data directories
    auto const addModelsFromPartielsDirectory = [&](juce::File const& root)
    {
        auto const modelsDirectory = resolveDirectory(root).getChildFile("Models");
        for(auto const& repository : modelsDirectory.findChildFiles(juce::File::TypesOfFileToFind::findDirectories, false))
        {
            addModelsFromDirectory(repository);
        }
    };

    addModelsFromPartielsDirectory(juce::File::getSpecialLocation(juce::File::SpecialLocationType::userApplicationDataDirectory));
    addModelsFromPartielsDirectory(juce::File::getSpecialLocation(juce::File::SpecialLocationType::commonApplicationDataDirectory));

    // HuggingFace data directories
    auto const addModelsFromHFDirectory = [&](juce::File const& root)
    {
        for(auto const& repository : root.findChildFiles(juce::File::TypesOfFileToFind::findDirectories, false, "models--*"))
        {
            addModelsFromDirectory(repository.getChildFile("snapshots"));
        }
    };
    auto const home = juce::File::getSpecialLocation(juce::File::SpecialLocationType::userHomeDirectory);
    addModelsFromHFDirectory(home.getChildFile(".cache/huggingface/hub"));
    addModelsFromHFDirectory(home.getChildFile("huggingface/hub"));
    auto const hubCache = juce::SystemStats::getEnvironmentVariable("HF_HUB_CACHE", {});
    if(hubCache.isNotEmpty())
    {
        addModelsFromHFDirectory(juce::File(hubCache));
    }
    auto const hfHome = juce::SystemStats::getEnvironmentVariable("HF_HOME", {});
    if(hfHome.isNotEmpty())
    {
        addModelsFromHFDirectory(juce::File(hfHome).getChildFile("hub"));
    }
    return models;
}

juce::File Application::Neuralyzer::AgentLocal::getProjectorForModel(juce::File const& modelFile)
{
    auto const directory = modelFile.getParentDirectory();
    auto const candidates = directory.findChildFiles(juce::File::TypesOfFileToFind::findFiles, false, "*.gguf");
    std::set<juce::File> projectors;
    for(auto const& candidate : candidates)
    {
        if(candidate.getFileName().containsIgnoreCase("mmproj"))
        {
            projectors.insert(candidate);
        }
    }
    return projectors.empty() ? juce::File{} : *projectors.begin();
}

juce::File Application::Neuralyzer::AgentLocal::getMtpForModel(juce::File const& modelFile)
{
    auto const directory = modelFile.getParentDirectory();
    auto const candidates = directory.findChildFiles(juce::File::TypesOfFileToFind::findFiles, false, "*.gguf");
    std::set<juce::File> mtps;
    for(auto const& candidate : candidates)
    {
        auto const fileName = candidate.getFileName();
        if(fileName.containsIgnoreCase("mtp") && !fileName.containsIgnoreCase("mmproj"))
        {
            mtps.insert(candidate);
        }
    }
    return mtps.empty() ? juce::File{} : *mtps.begin();
}

std::vector<Application::Neuralyzer::AgentLocal::ModelBundle> Application::Neuralyzer::AgentLocal::getDefaultModelBundles()
{
    std::vector<ModelBundle> bundles;
    {
        // clang-format off
        bundles.push_back({
                                 juce::URL("https://huggingface.co/unsloth/Qwen3.5-4B-GGUF/resolve/main/Qwen3.5-4B-Q4_K_M.gguf")
                               , getDefaultModelDirectory().getChildFile("Qwen3.5-4B-Q4_K_M").getChildFile("Qwen3.5-4B-Q4_K_M.gguf")
                               , juce::URL("https://huggingface.co/unsloth/Qwen3.5-4B-GGUF/resolve/main/mmproj-BF16.gguf")
                               , getDefaultModelDirectory().getChildFile("Qwen3.5-4B-Q4_K_M").getChildFile("mmproj-BF16.gguf")
                               , juce::URL()
                               , juce::File()
                               , 3416507232
                           });
        // clang-format on
    }
    {
        // clang-format off
        bundles.push_back({
                                 juce::URL("https://huggingface.co/unsloth/Qwen3.5-9B-GGUF/resolve/main/Qwen3.5-9B-Q4_K_M.gguf")
                               , getDefaultModelDirectory().getChildFile("Qwen3.5-9B-Q4_K_M").getChildFile("Qwen3.5-9B-Q4_K_M.gguf")
                               , juce::URL("https://huggingface.co/unsloth/Qwen3.5-9B-GGUF/resolve/main/mmproj-BF16.gguf")
                               , getDefaultModelDirectory().getChildFile("Qwen3.5-9B-Q4_K_M").getChildFile("mmproj-BF16.gguf")
                               , juce::URL()
                               , juce::File()
                               , 6602227488
                           });
        // clang-format on
    }
    {
        // clang-format off
        bundles.push_back({
                              juce::URL("https://huggingface.co/unsloth/Qwen3.8-27B-GGUF/resolve/main/Qwen3.8-27B-UD-Q4_K_M.gguf")
                            , getDefaultModelDirectory().getChildFile("Qwen3.8-27B-UD-Q4_K_M").getChildFile("Qwen3.8-27B-UD-Q4_K_M.gguf")
                            , juce::URL("https://huggingface.co/unsloth/Qwen3.8-27B-GGUF/resolve/main/mmproj-BF16.gguf")
                            , getDefaultModelDirectory().getChildFile("Qwen3.8-27B-UD-Q4_K_M").getChildFile("mmproj-BF16.gguf")
                            , juce::URL("https://huggingface.co/unsloth/Qwen3.8-27B-GGUF/resolve/main/MTP/mtp-Qwen3.8-27B-Q4_0.gguf")
                            , getDefaultModelDirectory().getChildFile("Qwen3.8-27B-UD-Q4_K_M").getChildFile("mtp-Qwen3.8-27B-Q4_0.gguf")
                            , 18864996832
                        });
        // clang-format on
    }
    {
        // clang-format off
        bundles.push_back({
                              juce::URL("https://huggingface.co/ggml-org/Qwen4-35B-A3B-GGUF/resolve/main/Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf")
                            , getDefaultModelDirectory().getChildFile("Qwen4-35B-A3B-Q4_K_M").getChildFile("Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf")
                            , juce::URL("https://huggingface.co/ggml-org/Qwen4-35B-A3B-GGUF/resolve/main/mmproj-Qwen4-35B-A3B-Q8_0.gguf")
                            , getDefaultModelDirectory().getChildFile("Qwen4-35B-A3B-Q4_K_M").getChildFile("mmproj-Qwen4-35B-A3B-Q8_0.gguf")
                            , juce::URL("https://huggingface.co/ggml-org/Qwen4-35B-A3B-GGUF/resolve/main/mtp-Qwen4-35B-A3B-Q4_0.gguf")
                            , getDefaultModelDirectory().getChildFile("Qwen4-35B-A3B-Q4_K_M").getChildFile("mtp-Qwen4-35B-A3B-Q4_0.gguf")
                            , 34599221344
                        });
        // clang-format on
    }
    return bundles;
}

juce::String Application::Neuralyzer::AgentLocal::getModelName(juce::File const& modelFile)
{
    auto const split = EngineLocal::getModelSplit(modelFile.getFileName());
    return split.has_value() ? split->prefix : modelFile.getFileNameWithoutExtension();
}

std::vector<std::pair<juce::File, juce::URL>> Application::Neuralyzer::AgentLocal::getModelBundleFiles(ModelBundle const& bundle)
{
    std::vector<std::pair<juce::File, juce::URL>> files;
    // The other files of a split model have the same names locally and remotely
    for(auto const& modelFile : EngineLocal::getModelFiles(bundle.modelFile))
    {
        files.emplace_back(modelFile, modelFile == bundle.modelFile ? bundle.modelUrl : bundle.modelUrl.getParentURL().getChildURL(modelFile.getFileName()));
    }
    files.emplace_back(bundle.projectorFile, bundle.projectorUrl);
    if(bundle.mtpFile != juce::File())
    {
        files.emplace_back(bundle.mtpFile, bundle.mtpUrl);
    }
    return files;
}

void Application::Neuralyzer::AgentLocal::downloadModelBundle(ModelBundle const& bundle, bool warnIfFailed)
{
    // The errors are shared by the downloads of the files of the bundle so that the user is notified once all the
    // downloads end
    auto const errors = std::make_shared<juce::StringArray>();
    auto const callback = [=](Downloader::Process const& process)
    {
        if(!process.wasCancelled() && process.getResult().failed())
        {
            errors->add(process.getResult().getErrorMessage());
        }

        auto& downloader = Instance::get().getNeuralyzerDownloaderManager();
        for(auto const& bundleFile : getModelBundleFiles(bundle))
        {
            if(downloader.isDownloading(bundleFile.first))
            {
                return;
            }
        }

        if(!errors->isEmpty())
        {
            if(warnIfFailed)
            {
                auto const options = juce::MessageBoxOptions()
                                         .withIconType(juce::AlertWindow::AlertIconType::WarningIcon)
                                         .withTitle(juce::translate("Failed to download the model MDLNAME").replace("MDLNAME", getModelName(bundle.modelFile)))
                                         .withMessage(juce::translate("Some files of the model cannot be downloaded:\nERRSTR\n\nWould you like to retry the download? The download can also be restarted later from the model menu of the agent settings.").replace("ERRSTR", errors->joinIntoString("\n")))
                                         .withButton(juce::translate("Retry"), 1)
                                         .withButton(juce::translate("Close"), 0);
                juce::AlertWindow::showAsync(options, [=](int windowResult)
                                             {
                                                 if(windowResult == 1)
                                                 {
                                                     downloadModelBundle(bundle, warnIfFailed);
                                                 }
                                             });
            }
            return;
        }

        // Ensure both the model (all the files of a split model) and the projector are available (the download might
        // have been cancelled)
        auto const modelFiles = EngineLocal::getModelFiles(bundle.modelFile);
        auto const hasModel = std::all_of(modelFiles.cbegin(), modelFiles.cend(), [](auto const& file)
                                          {
                                              return file.existsAsFile();
                                          });
        if(!hasModel || !bundle.projectorFile.existsAsFile())
        {
            return;
        }

        auto const options = juce::MessageBoxOptions()
                                 .withIconType(juce::AlertWindow::AlertIconType::InfoIcon)
                                 .withTitle(juce::translate("Model Downloaded"))
                                 .withMessage(juce::translate("Model MDLNAME and its projector have been downloaded. Would you like to open the agent settings to select the model now?").replace("MDLNAME", getModelName(bundle.modelFile)))
                                 .withButton(juce::translate("Open"), 1)
                                 .withButton(juce::translate("Close"), 0);
        juce::AlertWindow::showAsync(options, [](int windowResult)
                                     {
                                         if(windowResult != 1)
                                         {
                                             return;
                                         }
                                         if(auto* window = Application::Instance::get().getWindow())
                                         {
                                             window->getInterface().showNeuralyzerSettingsPanel();
                                         }
                                     });
    };

    auto& downloader = Instance::get().getNeuralyzerDownloaderManager();
    for(auto const& bundleFile : getModelBundleFiles(bundle))
    {
        downloader.startIfNecessary(bundleFile.first, bundleFile.second, callback);
    }
}

bool Application::Neuralyzer::AgentLocal::isModelTooLarge(juce::int64 modelSize, juce::int64 memorySize)
{
    // The memory required in addition to the files of the model by the context (at its minimum size), the application
    // and the system
    static auto constexpr additionalSize = static_cast<juce::int64>(3) * 1024 * 1024 * 1024;
    return memorySize > 0 && modelSize + additionalSize > memorySize;
}

void Application::Neuralyzer::AgentLocal::confirmModelSize(juce::String const& modelName, juce::int64 modelSize, std::function<void()> callback)
{
    auto const memorySize = static_cast<juce::int64>(juce::SystemStats::getMemorySizeInMegabytes()) * 1024 * 1024;
    auto gpuMemorySize = juce::int64{0};
#if !JUCE_MAC
    // The model is distributed between the memory of the discrete GPUs and the main memory (the integrated GPUs and Metal
    // on macOS use the main memory)
    for(auto i = 0_z; i < ggml_backend_dev_count(); ++i)
    {
        auto* device = ggml_backend_dev_get(i);
        if(ggml_backend_dev_type(device) == GGML_BACKEND_DEVICE_TYPE_GPU)
        {
            auto freeMemory = 0_z;
            auto totalMemory = 0_z;
            ggml_backend_dev_memory(device, &freeMemory, &totalMemory);
            gpuMemorySize += static_cast<juce::int64>(totalMemory);
        }
    }
#endif
    if(memorySize <= 0 || !isModelTooLarge(modelSize, memorySize + gpuMemorySize))
    {
        callback();
        return;
    }
    auto const memoryText = juce::File::descriptionOfSizeInBytes(memorySize) + (gpuMemorySize > 0 ? " + " + juce::File::descriptionOfSizeInBytes(gpuMemorySize) + " (GPU)" : juce::String{});
    auto const options = juce::MessageBoxOptions()
                             .withIconType(juce::AlertWindow::AlertIconType::WarningIcon)
                             .withTitle(juce::translate("Model too large for this computer?"))
                             .withMessage(juce::translate("The model MDLNAME (MDLSIZE) is too large for the memory of this computer (MEMSIZE). The agent may be extremely slow or fail to respond, and the computer may slow down. A smaller model is recommended.\n\nWould you like to continue anyway?").replace("MDLNAME", modelName).replace("MDLSIZE", juce::File::descriptionOfSizeInBytes(modelSize)).replace("MEMSIZE", memoryText))
                             .withButton(juce::translate("Continue"), 1)
                             .withButton(juce::translate("Cancel"), 0);
    juce::AlertWindow::showAsync(options, [=](int result)
                                 {
                                     if(result == 1)
                                     {
                                         callback();
                                     }
                                 });
}

void Application::Neuralyzer::AgentLocal::askToDownloadModelBundle()
{
    auto& accessor = Instance::get().getApplicationAccessor().getAcsr<Application::AcsrType::neuralyzer>();
    auto const bundles = getDefaultModelBundles();
    // The models downloaded by a previous version (before the user was asked) are kept
    auto const hasDefaultModel = std::any_of(bundles.cbegin(), bundles.cend(), [](auto const& bundle)
                                             {
                                                 return bundle.modelFile.existsAsFile();
                                             });
    if(accessor.getAttr<AttrType::localModelsDownload>() == DownloadChoice::undecided && hasDefaultModel)
    {
        accessor.setAttr<AttrType::localModelsDownload>(DownloadChoice::accepted, NotificationType::synchronous);
    }
    if(accessor.getAttr<AttrType::localModelsDownload>() != DownloadChoice::undecided || bundles.size() < 2_z)
    {
        return;
    }

    // The result 0 (remind me later) is also used when the window is closed with the escape key
    auto const options = juce::MessageBoxOptions()
                             .withIconType(juce::AlertWindow::AlertIconType::QuestionIcon)
                             .withTitle(juce::translate("Download a Local Model?"))
                             .withMessage(juce::translate("The local models are only used by the agent of the chat to run the inference on your computer with the local backend (no data is sent over the network). They are not necessary with the remote backend or for the MCP server.\n\n- Qwen3.5 4B (about 3.5 GB): for computers with very limited memory and computing power (faster but less accurate).\n- Qwen3.5 9B (about 7 GB): for computers with limited memory and computing power.\n- Qwen3.8 27B (about 19 GB): for powerful computers with a large amount of memory (32 GB recommended, preferably with a GPU).\n- Qwen4 35B A3B (about 35 GB): for powerful computers with a very large amount of memory (48 GB recommended, 36 GB at least with few other applications open), faster than Qwen3.8 27B.\n\nThe models can also be downloaded later from the model menu of the agent settings."))
                             .withButton(juce::translate("Download Qwen3.5 4B"), 2)
                             .withButton(juce::translate("Download Qwen3.5 9B"), 3)
                             .withButton(juce::translate("Download Qwen3.8 27B"), 4)
                             .withButton(juce::translate("Download Qwen4 35B A3B"), 5)
                             .withButton(juce::translate("Don't download"), 1)
                             .withButton(juce::translate("Remind me later"), 0);
    juce::AlertWindow::showAsync(options, [=](int result)
                                 {
                                     if(result >= 2 && static_cast<size_t>(result - 2) < bundles.size())
                                     {
                                         auto const& bundle = bundles.at(static_cast<size_t>(result - 2));
                                         confirmModelSize(getModelName(bundle.modelFile), bundle.size, [=]()
                                                          {
                                                              auto& acsr = Instance::get().getApplicationAccessor().getAcsr<Application::AcsrType::neuralyzer>();
                                                              acsr.setAttr<AttrType::localModelsDownload>(DownloadChoice::accepted, NotificationType::synchronous);
                                                              downloadModelBundle(bundle, true);
                                                          });
                                     }
                                     else if(result == 1)
                                     {
                                         auto& acsr = Instance::get().getApplicationAccessor().getAcsr<Application::AcsrType::neuralyzer>();
                                         acsr.setAttr<AttrType::localModelsDownload>(DownloadChoice::declined, NotificationType::synchronous);
                                     }
                                 });
}

Application::Neuralyzer::AgentLocal::AgentLocal(Mcp::Dispatcher& mcpDispatcher, Rag::Engine& ragEngine)
: mMcpDispatcher(mcpDispatcher)
, mRagEngine(ragEngine)
{
    mMcpMethods.readFilesFn = std::bind(&AgentLocal::readFiles, this, std::placeholders::_1);
    mMcpMethods.searchDocsFn = [this](std::string const& query, size_t maxNumResources)
    {
        return mRagEngine.searchDocs(query, maxNumResources);
    };
    mMcpMethods.loadDocsFn = [this](std::vector<std::string> const& ids)
    {
        return mRagEngine.loadDocs(ids);
    };
    mMcpMethods.elicitFn = [this](std::string const& message, std::vector<std::string> const& options)
    {
        Mcp::DynamicToolMethods::elicit_fn_t callback;
        {
            std::unique_lock<std::mutex> lock(mNotifyMutex);
            callback = mElicitCallback;
        }
        return callback != nullptr ? callback(message, options) : std::optional<std::string>{};
    };
    mTools = mMcpDispatcher.getToolList(mMcpMethods);
}

void Application::Neuralyzer::AgentLocal::setNotifyCallback(std::function<void()> callback)
{
    std::unique_lock<std::mutex> lock(mNotifyMutex);
    mNotifyCallback = std::move(callback);
}

void Application::Neuralyzer::AgentLocal::setElicitCallback(Mcp::DynamicToolMethods::elicit_fn_t callback)
{
    std::unique_lock<std::mutex> lock(mNotifyMutex);
    mElicitCallback = std::move(callback);
}

void Application::Neuralyzer::AgentLocal::notifyStateChanged()
{
    std::function<void()> callback;
    {
        std::unique_lock<std::mutex> lock(mNotifyMutex);
        callback = mNotifyCallback;
    }
    if(callback)
    {
        callback();
    }
}

Application::Neuralyzer::Mcp::Dispatcher& Application::Neuralyzer::AgentLocal::getMcpDispatcher()
{
    return mMcpDispatcher;
}

std::vector<common_chat_msg> Application::Neuralyzer::AgentLocal::getHistory() const
{
    std::unique_lock<std::mutex> sessionLock(mMessagesMutex);
    return mMessages;
}

juce::Result Application::Neuralyzer::AgentLocal::initializeModel(ModelInfo const& info)
{
    MiscDebug("Application::Neuralyzer::AgentLocal", "Initialize...");
    mEngine.reset();
    {
        std::unique_lock<std::mutex> lock(mMessagesMutex);
        mMessages.clear();
    }
    notifyStateChanged();
    auto const hasModel = info.modelFile.existsAsFile();
    auto const result = mEngine.initialize(info, hasModel ? getProjectorForModel(info.modelFile) : juce::File{}, hasModel ? getMtpForModel(info.modelFile) : juce::File{});
    if(result.wasOk())
    {
        // Without enough space for the system prompt, all the queries would fail even after resetting the history
        common_chat_msg message;
        message.role = "system";
        message.content = mMcpDispatcher.getInstructions(mMcpMethods);
        auto const systemPromptSize = mEngine.getSystemPromptSize({message}, mTools);
        auto const contextCapacity = mEngine.getContextCapacity();
        if(systemPromptSize >= contextCapacity)
        {
            mEngine.reset();
            notifyStateChanged();
            return juce::Result::fail(juce::translate("The context of the model (CTXSIZE tokens) is too small for the instructions of the agent (NUMTOKENS tokens). Select another model in the agent settings.").replace("CTXSIZE", juce::String(contextCapacity)).replace("NUMTOKENS", juce::String(systemPromptSize)));
        }
    }
    notifyStateChanged();
    return result;
}

bool Application::Neuralyzer::AgentLocal::canUpdateModel(ModelInfo const& info) const
{
    return info.modelFile.existsAsFile() && mEngine.canUpdate(info, getProjectorForModel(info.modelFile), getMtpForModel(info.modelFile));
}

juce::Result Application::Neuralyzer::AgentLocal::updateModel(ModelInfo const& info)
{
    MiscWeakAssert(canUpdateModel(info));
    if(!canUpdateModel(info))
    {
        return initializeModel(info);
    }
    mEngine.update(info);
    notifyStateChanged();
    return juce::Result::ok();
}

juce::Result Application::Neuralyzer::AgentLocal::resetModel()
{
    mEngine.reset();
    {
        std::unique_lock<std::mutex> lock(mMessagesMutex);
        mMessages.clear();
    }
    notifyStateChanged();
    return juce::Result::ok();
}

common_chat_msg Application::Neuralyzer::AgentLocal::performInference()
{
    return mEngine.generate(getHistory(), mTools, [this]()
                            {
                                notifyStateChanged();
                            },
                            [this](std::string const& response)
                            {
                                std::unique_lock<std::mutex> lock(mTemporaryMutex);
                                mTempResponse = response;
                            });
}

juce::Result Application::Neuralyzer::AgentLocal::sendQuery(juce::String const& prompt)
{
    {
        std::unique_lock<std::mutex> temporaryLock(mTemporaryMutex);
        mTempResponse.clear();
    }

    if(!mEngine.isInitialized())
    {
        MiscDebug("Application::Neuralyzer::AgentLocal", "Not initialized");
        return juce::Result::fail(juce::translate("The model is not initialized."));
    }

    // Summarize the conversation if there is less than 20% of the context available and if the history (without the
    // system prompt that cannot be summarized) occupies a significant part of the context, otherwise the summary would
    // not free enough space and the user has to reset the history when the context is full
    auto const ctxCapacity = mEngine.getContextCapacity();
    // The history may contain messages that are not evaluated yet and the context memory may contain media
    auto const ctxUsed = std::max(mEngine.getContextSize(), mEngine.getPromptSize(getHistory(), mTools));
    if(static_cast<double>(ctxUsed) / static_cast<double>(ctxCapacity) > 0.8)
    {
        auto const systemPromptSize = mEngine.getSystemPromptSize(getHistory(), mTools);
        auto const historySize = ctxUsed > systemPromptSize ? ctxUsed - systemPromptSize : 0_z;
        MiscDebug("Application::Neuralyzer::AgentLocal", "Context usage above 80% with a history of " + juce::String(historySize) + " tokens");
        if(historySize > ctxCapacity / 4_z)
        {
            // The summary is optional: if it fails (the history is restored), the query is sent anyway and the user is
            // invited to reset the history if the context is full
            auto const summarizeResult = summarizeSession();
            if(summarizeResult.failed())
            {
                if(mShouldQuit.load())
                {
                    return summarizeResult;
                }
                MiscDebug("Application::Neuralyzer::AgentLocal", "The query is sent without summary - " + summarizeResult.getErrorMessage());
            }
        }
    }

    common_chat_msg message;
    message.role = "user";
    message.content = prompt.toStdString();

    // Keep the history to restore it if the query fails: the restore point follows the completed tool calls so the
    // history stays consistent with the modifications of the document (the context memory follows the history with
    // the next inference)
    auto restorePoint = getHistory();
    auto const restoreHistory = [&]()
    {
        {
            std::unique_lock<std::mutex> sessionLock(mMessagesMutex);
            mMessages = restorePoint;
        }
        notifyStateChanged();
    };

    {
        std::unique_lock<std::mutex> sessionLock(mMessagesMutex);
        mMessages.push_back(std::move(message));
    }
    notifyStateChanged();

    static auto constexpr maxIterations = 25_z; // Prevent infinite loops
    static auto constexpr maxEmptyResponses = 3_z;
    auto numEmptyResponses = 0_z;
    for(auto iteration = 0_z; iteration < maxIterations; ++iteration)
    {
        if(mShouldQuit.load())
        {
            return juce::Result::fail(juce::translate("Operation aborted"));
        }

        common_chat_msg response;
        try
        {
            response = performInference();
        }
        catch(juce::String const& e)
        {
            restoreHistory();
            MiscDebug("Application::Neuralyzer::AgentLocal", "Inference failed - " + e);
            return juce::Result::fail(e);
        }
        catch(std::exception const& e)
        {
            restoreHistory();
            MiscDebug("Application::Neuralyzer::AgentLocal", "Inference failed - " + juce::String(e.what()));
            return juce::Result::fail(juce::String::fromUTF8(e.what()));
        }
        catch(...)
        {
            restoreHistory();
            MiscDebug("Application::Neuralyzer::AgentLocal", "Inference failed - Unknown error");
            return juce::Result::fail(juce::translate("Unknown error"));
        }

        if(mShouldQuit.load())
        {
            restoreHistory();
            return juce::Result::fail(juce::translate("Operation aborted"));
        }

        // The model sometimes ends its response immediately or after its reasoning: the response is generated again (the
        // sampling is random)
        if(response.content.empty() && response.tool_calls.empty())
        {
            if(++numEmptyResponses < maxEmptyResponses)
            {
                MiscDebug("Application::Neuralyzer::AgentLocal", "No model response: retry");
                continue;
            }
            restoreHistory();
            MiscDebug("Application::Neuralyzer::AgentLocal", "Inference failed - No model response");
            return juce::Result::fail(juce::translate("No model response"));
        }

        numEmptyResponses = 0_z;
        auto const toolCalls = response.tool_calls;
        {
            std::unique_lock<std::mutex> sessionLock(mMessagesMutex);
            mMessages.push_back(std::move(response));
        }
        notifyStateChanged();

        // Without tool calls, the response is the final answer
        if(toolCalls.empty())
        {
            return juce::Result::ok();
        }

        auto const numPreviousMessages = getHistory().size();
        for(auto const& toolCall : toolCalls)
        {
            auto toolMessage = formatToolCall(mMcpDispatcher.callTool(mMcpMethods, toolCall), false);
            auto messages = getHistory();
            messages.push_back(toolMessage);
            auto promptSize = mEngine.getPromptSize(messages, mTools);
            // If there is less than 20% of the context available, the results of the previous tool calls (already used by
            // the model) are removed. The tool calls and their status are kept so the model doesn't repeat the actions
            // (a summary in the middle of the query would lose them).
            if(static_cast<double>(promptSize) / static_cast<double>(ctxCapacity) > 0.8)
            {
                static auto constexpr resultTag = "- Result:\n";
                static auto constexpr removedResult = "(The result has been removed to free up space in the context.)\n";
                for(auto i = 0_z; i < std::min(numPreviousMessages, messages.size()); ++i)
                {
                    auto& content = messages.at(i).content;
                    auto const position = messages.at(i).role == "tool" ? content.find(resultTag) : std::string::npos;
                    if(position != std::string::npos)
                    {
                        content = content.substr(0_z, position) + resultTag + removedResult;
                    }
                }
                promptSize = mEngine.getPromptSize(messages, mTools);
            }
            // A result that doesn't fit in the context is replaced by an error, otherwise this query and the next ones
            // would fail. A part of the context is kept for the response or the summary.
            if(promptSize > ctxCapacity - ctxCapacity / 8_z)
            {
                MiscDebug("Application::Neuralyzer::AgentLocal", "Tool result too long: " + juce::String(promptSize) + "/" + juce::String(ctxCapacity) + " tokens");
                messages.back().content = "Tool Call Result:\n- ID: " + toolMessage.tool_call_id + "\n- Name: " + toolMessage.tool_name + "\n- Status: ERROR\n- Message:\nThe tool has been executed but its result is too long for the available context. Do not repeat the same call: request less data (such as fewer elements or a shorter time range) or inform the user.";
            }
            std::unique_lock<std::mutex> sessionLock(mMessagesMutex);
            mMessages = std::move(messages);
        }
        restorePoint = getHistory();
    }
    if(mShouldQuit.load())
    {
        return juce::Result::fail(juce::translate("Operation aborted"));
    }
    return juce::Result::fail(juce::translate("Maximum number of iterations reached"));
}

juce::Result Application::Neuralyzer::AgentLocal::addMedia(juce::File const& file)
{
    if(file == juce::File{} || !file.existsAsFile())
    {
        MiscDebug("Application::Neuralyzer::AgentLocal", "The media file does not exist: " + file.getFullPathName());
        return juce::Result::fail(juce::translate("The media file does not exist: FLNAME.").replace("FLNAME", file.getFullPathName()));
    }
    if(!mEngine.isInitialized())
    {
        return juce::Result::fail(juce::translate("The model is not initialized."));
    }
    if(!mEngine.supportsMedia())
    {
        MiscDebug("Application::Neuralyzer::AgentLocal", "The current model does not expose a multimodal context.");
        return juce::Result::fail(juce::translate("The current model does not support media input."));
    }
    // The file is checked now for an immediate feedback, but the media is evaluated with the next inference
    auto const result = mEngine.checkMedia(file);
    if(result.failed())
    {
        return result;
    }
    {
        std::unique_lock<std::mutex> lock(mMessagesMutex);
        mMessages.push_back(EngineLocal::createMediaMessage(file));
    }
    notifyStateChanged();
    return juce::Result::ok();
}

nlohmann::json Application::Neuralyzer::AgentLocal::readFiles(std::vector<std::string> const& filePaths)
{
    nlohmann::json response;
    response["isError"] = false;
    response["content"] = nlohmann::json::array();

    std::string message = "File loading results:\n";
    for(auto const& filePath : filePaths)
    {
        message += "\n--------\n";
        message += "Path: '" + filePath + "'\n";
        message += "Result: ";
        // The path is checked before creating the file, which requires an absolute path
        if(!juce::File::isAbsolutePath(juce::String::fromUTF8(filePath.c_str())))
        {
            message += "The path is not absolute.\n";
            response["isError"] = true;
            continue;
        }
        juce::File const file(filePath);
        if(!file.existsAsFile())
        {
            message += "The file does not exist.";
            response["isError"] = true;
        }
        else if(!file.hasReadAccess())
        {
            message += "The file does not have read access.";
            response["isError"] = true;
        }
        else if(isMediaAudioFileForInjection(file))
        {
            auto const result = addMedia(file);
            if(result.failed())
            {
                message += "The audio file cannot be injected into the context: " + result.getErrorMessage().toStdString();
                response["isError"] = true;
            }
            else
            {
                message += "The audio file has been injected into the context.";
            }
        }
        else if(isMediaImageFileForInjection(file))
        {
            auto const result = addMedia(file);
            if(result.failed())
            {
                message += "The image file cannot be injected into the context: " + result.getErrorMessage().toStdString();
                response["isError"] = true;
            }
            else
            {
                message += "The image file has been injected into the context.";
            }
        }
        else if(isMediaTextFile(file))
        {
            static auto constexpr maxChars = 32000;
            auto const text = file.loadFileAsString();
            auto const truncated = text.length() > maxChars;
            if(truncated)
            {
                message += "The truncated text file content (up to 32000 chars) is:\n";
                message += text.substring(0, maxChars).toStdString() + "\n...";
            }
            else
            {
                message += "The text file content is:\n";
                message += text.toStdString();
            }
        }
        else
        {
            message += "The file '" + filePath + "' is not supported.";
            response["isError"] = true;
        }
        message += "\n";
    }

    nlohmann::json content;
    content["type"] = "text";
    content["text"] = message;
    response["content"].push_back(content);
    return response;
}

juce::Result Application::Neuralyzer::AgentLocal::startSession()
{
    if(!mEngine.isInitialized())
    {
        return juce::Result::fail(juce::translate("The model is not initialized."));
    }

    mEngine.clearContext();

    common_chat_msg message;
    message.role = "system";
    message.content = mMcpDispatcher.getInstructions(mMcpMethods);
    {
        std::unique_lock<std::mutex> sessionLock(mMessagesMutex);
        mMessages = {std::move(message)};
    }
    {
        std::unique_lock<std::mutex> temporaryLock(mTemporaryMutex);
        mTempResponse.clear();
    }
    notifyStateChanged();

    // The system prompt is evaluated (or restored from the cache) so the first query only evaluates the user message
    auto const result = mEngine.prepareSystemPrompt(getHistory(), mTools);
    if(result.failed())
    {
        MiscDebug("Application::Neuralyzer::AgentLocal", "System prompt not prepared - " + result.getErrorMessage());
    }
    notifyStateChanged();
    return juce::Result::ok();
}

juce::Result Application::Neuralyzer::AgentLocal::loadSession(juce::File const& sessionFile)
{
    if(!mEngine.isInitialized())
    {
        return juce::Result::fail(juce::translate("The model is not initialized."));
    }
    if(sessionFile == juce::File{})
    {
        return juce::Result::fail(juce::translate("No session file provided."));
    }
    if(sessionFile.getSize() <= 0)
    {
        return juce::Result::fail(juce::translate("The session file is empty."));
    }

    std::vector<common_chat_msg> messages;
    std::string version;
    int contextVersion = 0;
    try
    {
        auto const root = nlohmann::json::parse(sessionFile.loadFileAsString().toStdString());
        if(!root.contains("messages") || !root.at("messages").is_array())
        {
            return juce::Result::fail(juce::translate("Invalid message state file format"));
        }

        messages = common_chat_msgs_parse_oaicompat(common_json::parse(root.at("messages").dump()));
        version = root.value("version", std::string{});
        contextVersion = root.value("contextVersion", 0);
    }
    catch(std::exception const& e)
    {
        return juce::Result::fail(juce::translate("Failed to load session: ") + juce::String(e.what()));
    }
    // Use the latest instructions (the system message is restored if missing)
    if(messages.empty() || messages.front().role != "system")
    {
        common_chat_msg message;
        message.role = "system";
        messages.insert(messages.begin(), std::move(message));
    }
    messages.front().content = mMcpDispatcher.getInstructions(mMcpMethods);

    {
        std::unique_lock<std::mutex> lock(mMessagesMutex);
        mMessages = std::move(messages);
    }

    mEngine.clearContext();
    // The state of the context memory is only restored if it matches the instructions and the format of the engine,
    // otherwise the system prompt is evaluated (or restored from the cache) so only the conversation is evaluated
    auto const contextFile = sessionFile.withFileExtension(".ctx");
    auto const contextRestored = [&]()
    {
        if(version != mMcpDispatcher.getUuid() || contextVersion != EngineLocal::getStateVersion() || contextFile.getSize() <= 0)
        {
            return false;
        }
        auto const result = mEngine.loadState(contextFile);
        if(result.failed())
        {
            MiscDebug("Application::Neuralyzer::AgentLocal", "Context state not restored - " + result.getErrorMessage());
        }
        return result.wasOk();
    }();
    if(!contextRestored)
    {
        auto const result = mEngine.prepareSystemPrompt(getHistory(), mTools);
        if(result.failed())
        {
            MiscDebug("Application::Neuralyzer::AgentLocal", "System prompt not prepared - " + result.getErrorMessage());
        }
    }
    notifyStateChanged();
    MiscDebug("Application::Neuralyzer::AgentLocal", "Session loaded " + sessionFile.getFullPathName());
    return juce::Result::ok();
}

juce::Result Application::Neuralyzer::AgentLocal::saveSession(juce::File const& sessionFile)
{
    if(!mEngine.isInitialized())
    {
        return juce::Result::fail(juce::translate("The model is not initialized."));
    }
    if(sessionFile == juce::File{})
    {
        return juce::Result::fail(juce::translate("No session file provided."));
    }
    if(!sessionFile.getParentDirectory().createDirectory())
    {
        return juce::Result::fail(juce::translate("Failed to create directory: FLNAME").replace("FLNAME", sessionFile.getParentDirectory().getFullPathName()));
    }

    auto const messages = getHistory();
    try
    {
        nlohmann::json root;
        root["version"] = mMcpDispatcher.getUuid();
        root["contextVersion"] = EngineLocal::getStateVersion();
        for(auto const& message : messages)
        {
            root["messages"].push_back(nlohmann::json::parse(message.to_json_oaicompat().dump()));
        }

        if(!sessionFile.replaceWithText(juce::String(root.dump(2))))
        {
            return juce::Result::fail(juce::translate("Failed to write session file"));
        }
        MiscDebug("Application::Neuralyzer::AgentLocal", "Session saved with " + juce::String(messages.size()) + " messages");
    }
    catch(std::exception const& e)
    {
        return juce::Result::fail(juce::translate("Failed to save session: ") + juce::String(e.what()));
    }
    return mEngine.saveState(sessionFile.withFileExtension(".ctx"));
}

juce::Result Application::Neuralyzer::AgentLocal::summarizeSession()
{
    if(!mEngine.isInitialized())
    {
        return juce::Result::fail(juce::translate("The model is not initialized."));
    }
    auto const ctxCapacity = mEngine.getContextCapacity();
    auto const ctxUsed = std::max(mEngine.getContextSize(), mEngine.getPromptSize(getHistory(), mTools));
    auto const ctxAvailable = ctxCapacity > ctxUsed ? ctxCapacity - ctxUsed : 0_z;
    auto const summaryPrompt = juce::String("Summarize our conversation in a concise way that preserves important details and context. This summary will replace the earlier messages in the context to free up space, so it should capture key points, decisions made, and any relevant information. The summary should be brief (MAXNUMTOKENS tokens max) but informative, allowing us to continue our discussion without losing important context.").replace("MAXNUMTOKENS", juce::String(ctxAvailable / 2_z));

    common_chat_msg message;
    message.role = "user";
    message.content = summaryPrompt.toStdString();

    // The previous history is restored if the summary fails (the context memory follows the history with the next
    // inference)
    auto const previousMessages = getHistory();
    {
        std::unique_lock<std::mutex> sessionLock(mMessagesMutex);
        mMessages.push_back(message);
    }
    auto const restoreHistory = [&](juce::String const& error)
    {
        {
            std::unique_lock<std::mutex> sessionLock(mMessagesMutex);
            mMessages = previousMessages;
        }
        notifyStateChanged();
        MiscDebug("Application::Neuralyzer::AgentLocal", "Summary failed - " + error);
        return juce::Result::fail(error);
    };

    common_chat_msg response;
    try
    {
        response = performInference();
    }
    catch(juce::String const& e)
    {
        return restoreHistory(e);
    }
    catch(std::exception const& e)
    {
        return restoreHistory(juce::String::fromUTF8(e.what()));
    }
    catch(...)
    {
        return restoreHistory(juce::translate("Unknown error"));
    }

    if(mShouldQuit.load())
    {
        return restoreHistory(juce::translate("Operation aborted"));
    }

    // Only the text of the summary is kept (the tool calls cannot be answered)
    if(response.content.empty())
    {
        return restoreHistory(juce::translate("No model response"));
    }
    common_chat_msg summary;
    summary.role = "assistant";
    summary.content = response.content;

    // The history is replaced by the system message, the summary request and the summary (a template may require a
    // user message before an assistant message)
    MiscWeakAssert(!previousMessages.empty() && previousMessages.front().role == "system");
    {
        std::unique_lock<std::mutex> sessionLock(mMessagesMutex);
        mMessages = {previousMessages.front(), std::move(message), std::move(summary)};
    }
    {
        std::unique_lock<std::mutex> temporaryLock(mTemporaryMutex);
        mTempResponse.clear();
    }
    notifyStateChanged();
    return juce::Result::ok();
}

float Application::Neuralyzer::AgentLocal::getContextCapacityUsage() const
{
    return mEngine.getContextUsage();
}

juce::String Application::Neuralyzer::AgentLocal::getTemporaryResponse() const
{
    std::unique_lock<std::mutex> lock(mTemporaryMutex);
    return juce::String(mTempResponse);
}

void Application::Neuralyzer::AgentLocal::setShouldQuit(bool state)
{
    mShouldQuit.store(state);
}

bool Application::Neuralyzer::AgentLocal::shouldQuit() const
{
    return mShouldQuit.load();
}

Application::Neuralyzer::ModelInfo Application::Neuralyzer::AgentLocal::getModelInfo() const
{
    return mEngine.getModelInfo();
}

class ToolCallFormatTest
: public juce::UnitTest
{
public:
    ToolCallFormatTest()
    : juce::UnitTest("Neuralyzer", "Application")
    {
    }

    ~ToolCallFormatTest() override = default;

    void runTest() override
    {
        beginTest("Tool Call Format");
        {
            auto const formatContent = [](std::string const& content)
            {
                common_chat_msg message;
                message.role = "tool";
                message.tool_name = "my_method";
                message.content = content;
                return formatToolCall(message, false).content;
            };
            expect(formatContent(R"({"content":[{"type":"text","text":"result"}]})").find("Status: SUCCESSFUL\n- Result:\nresult") != std::string::npos);
            expect(formatContent(R"({"content":[{"type":"text","text":"failure"}],"isError":true})").find("Status: FAILED\n- Message:\nfailure") != std::string::npos);
            expect(formatContent(R"({"content":[]})").find("(empty)") != std::string::npos);
            expect(formatContent(R"({"isError":false})").find("(empty)") != std::string::npos);
            expect(formatContent(R"({"content":[{"type":"image"}]})").find("(empty)") != std::string::npos);
            expect(formatContent(R"({"content":["text"]})").find("(empty)") != std::string::npos);
            expect(formatContent(R"({"content":{"text":"text"}})").find("(empty)") != std::string::npos);
            expect(formatContent(R"(["content"])").find("Status: ERROR") != std::string::npos);
            expect(formatContent(R"({"error":{"code":-1,"message":"error"}})").find("Status: ERROR\n- Code: -1\n- Message:\nerror") != std::string::npos);
            expect(formatContent("not json").find("Status: ERROR") != std::string::npos);
        }
    }
};

static ToolCallFormatTest toolCallFormatTest;

class ModelBundleTest
: public juce::UnitTest
{
public:
    ModelBundleTest()
    : juce::UnitTest("Neuralyzer Model Bundle", "Application")
    {
    }

    ~ModelBundleTest() override = default;

    void runTest() override
    {
        using AgentLocal = Application::Neuralyzer::AgentLocal;
        auto const bundles = AgentLocal::getDefaultModelBundles();

        beginTest("Model Names");
        {
            for(auto const& bundle : bundles)
            {
                auto const modelName = AgentLocal::getModelName(bundle.modelFile);
                expect(modelName.isNotEmpty() && !modelName.containsIgnoreCase(".gguf") && !modelName.containsIgnoreCase("-of-"), modelName);
            }
        }

        beginTest("Model Sizes");
        {
            static auto constexpr gigabyte = static_cast<juce::int64>(1024) * 1024 * 1024;
            for(auto const& bundle : bundles)
            {
                auto const modelName = AgentLocal::getModelName(bundle.modelFile);
                expect(bundle.size > 0, modelName);
                expect(AgentLocal::isModelTooLarge(bundle.size, bundle.size), modelName);
                expect(!AgentLocal::isModelTooLarge(bundle.size, 48 * gigabyte), modelName);
                // The memory size is unknown
                expect(!AgentLocal::isModelTooLarge(bundle.size, 0), modelName);
            }
            expectEquals(static_cast<int>(bundles.size()), 4);
            if(bundles.size() == 4_z)
            {
                expect(!AgentLocal::isModelTooLarge(bundles[0].size, 8 * gigabyte));
                expect(AgentLocal::isModelTooLarge(bundles[1].size, 8 * gigabyte));
                expect(!AgentLocal::isModelTooLarge(bundles[1].size, 16 * gigabyte));
                expect(AgentLocal::isModelTooLarge(bundles[2].size, 16 * gigabyte));
                expect(!AgentLocal::isModelTooLarge(bundles[2].size, 32 * gigabyte));
                expect(AgentLocal::isModelTooLarge(bundles[3].size, 32 * gigabyte));
                expect(!AgentLocal::isModelTooLarge(bundles[3].size, 36 * gigabyte));
            }
        }

        beginTest("Single File Model");
        {
            expect(!bundles.empty());
            if(!bundles.empty())
            {
                auto const& bundle = bundles.front();
                auto const files = AgentLocal::getModelBundleFiles(bundle);
                expectEquals(static_cast<int>(files.size()), 2);
                if(files.size() == 2_z)
                {
                    expect(files[0].first == bundle.modelFile && files[0].second == bundle.modelUrl);
                    expect(files[1].first == bundle.projectorFile && files[1].second == bundle.projectorUrl);
                }
            }
        }

        beginTest("Split Model");
        {
            auto const it = std::find_if(bundles.cbegin(), bundles.cend(), [](auto const& bundle)
                                         {
                                             return Application::Neuralyzer::EngineLocal::getModelSplit(bundle.modelFile.getFileName()).has_value();
                                         });
            expect(it != bundles.cend());
            if(it != bundles.cend())
            {
                auto const files = AgentLocal::getModelBundleFiles(*it);
                expectEquals(static_cast<int>(files.size()), 5);
                if(files.size() == 5_z)
                {
                    expect(files[0].first == it->modelFile && files[0].second == it->modelUrl);
                    for(auto index = 1_z; index < 3_z; ++index)
                    {
                        auto const& file = files[index].first;
                        expect(file.getParentDirectory() == it->modelFile.getParentDirectory(), file.getFullPathName());
                        expectEquals(files[index].second.toString(false), it->modelUrl.getParentURL().toString(false) + "/" + file.getFileName());
                    }
                    expect(files[3].first == it->projectorFile && files[3].second == it->projectorUrl);
                    expect(files[4].first == it->mtpFile && files[4].second == it->mtpUrl);
                }
            }
        }
    }
};

static ModelBundleTest modelBundleTest;

// Runs a multi-turn conversation with a local model to check the reuse of the context memory.
// The test is only enabled if the environment variable PARTIELS_NEURALYZER_TEST_MODEL is set
// with the path of a model file (the multimodal projector of the model is used if available).
class AgentLocalTest
: public juce::UnitTest
{
public:
    AgentLocalTest()
    : juce::UnitTest("Neuralyzer Agent Local", "Application")
    {
    }

    ~AgentLocalTest() override = default;

    void runTest() override
    {
        auto const modelPath = juce::SystemStats::getEnvironmentVariable("PARTIELS_NEURALYZER_TEST_MODEL", {});
        if(modelPath.isEmpty())
        {
            return;
        }

        beginTest("Initialization");
        Application::Neuralyzer::Mcp::Dispatcher dispatcher(Application::Instance::get());
        Application::Neuralyzer::Rag::Engine engine;
        Application::Neuralyzer::AgentLocal agent(dispatcher, engine);
        Application::Neuralyzer::ModelInfo info;
        info.modelFile = juce::File(modelPath);
        info.contextSize = 32768;
        // The reasoning is enabled at the default level of the model (or enabled if the model does not support levels)
        info.reasoning = Application::Neuralyzer::reasoningEnabled;
        auto const initResult = agent.initializeModel(info);
        expect(initResult.wasOk(), initResult.getErrorMessage());
        if(initResult.failed())
        {
            return;
        }
        expect(agent.startSession().wasOk());

        // The system prompt is evaluated by the first session (or restored if it has been cached by a previous run)
        // and restored from the cache by the next sessions
        beginTest("System Prompt Cache");
        {
            auto const contextUsage = agent.getContextCapacityUsage();
            expect(contextUsage > 0.0f);
            expect(!Application::Neuralyzer::getCacheDirectory().findChildFiles(juce::File::TypesOfFileToFind::findFiles, false, "*.ctx").isEmpty());
            auto const start = juce::Time::getMillisecondCounterHiRes();
            expect(agent.startSession().wasOk());
            logMessage("Session started in " + juce::String((juce::Time::getMillisecondCounterHiRes() - start) / 1000.0, 2) + "s");
            expectWithinAbsoluteError(agent.getContextCapacityUsage(), contextUsage, 0.0001f);
        }

        auto const ask = [&](juce::String const& prompt, juce::String const& expected)
        {
            auto const start = juce::Time::getMillisecondCounterHiRes();
            auto const result = agent.sendQuery(prompt + " Answer briefly and do not use tools.");
            auto const duration = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0;
            auto const history = agent.getHistory();
            auto const answer = history.empty() ? juce::String{} : juce::String::fromUTF8(history.back().content.c_str());
            logMessage(prompt + " -> " + answer + " (" + juce::String(duration, 2) + "s, context usage " + juce::String(agent.getContextCapacityUsage(), 3) + ")");
            expect(result.wasOk(), result.getErrorMessage());
            expect(expected.isEmpty() || answer.containsIgnoreCase(expected), answer);
        };

        beginTest("Multi-turn");
        // The model may refuse to answer about personal information (the instructions restrict the agent to Partiels),
        // so the questions are about the document
        ask("The Partiels document I am working on is named Zorglub and it contains 47 tracks.", {});
        ask("What is the name of the Partiels document I am working on?", "Zorglub");
        ask("How many tracks would the document contain if I added 3 tracks?", "50");

        beginTest("Session");
        auto const sessionFile = juce::File::createTempFile("ptldoc");
        expect(agent.saveSession(sessionFile).wasOk());
        expect(agent.loadSession(sessionFile).wasOk());
        ask("How many tracks does the document contain?", "47");
        sessionFile.deleteFile();
        Application::Neuralyzer::EngineLocal::deleteState(sessionFile.withFileExtension(".ctx"));

        // The sampling parameters are updated without reloading the model so the history and the context memory are kept
        beginTest("Update");
        {
            auto const numMessages = agent.getHistory().size();
            auto const contextUsage = agent.getContextCapacityUsage();
            auto updatedInfo = info;
            updatedInfo.temperature = 0.5f;
            expect(agent.canUpdateModel(updatedInfo));
            expect(agent.updateModel(updatedInfo).wasOk());
            expectEquals(agent.getHistory().size(), numMessages);
            expectWithinAbsoluteError(agent.getContextCapacityUsage(), contextUsage, 0.0001f);
            expectWithinAbsoluteError(agent.getModelInfo().temperature.value_or(0.0f), 0.5f, 0.0001f);
            updatedInfo.reasoning = Application::Neuralyzer::reasoningDisabled;
            expect(agent.canUpdateModel(updatedInfo));
            expect(agent.updateModel(updatedInfo).wasOk());
            expect(agent.getModelInfo().reasoning == juce::String(Application::Neuralyzer::reasoningDisabled));
            // The next queries use the reasoning
            updatedInfo.reasoning = info.reasoning;
            expect(agent.updateModel(updatedInfo).wasOk());
            updatedInfo.contextSize = info.contextSize.value_or(Application::Neuralyzer::minContextSize) / 2;
            expect(!agent.canUpdateModel(updatedInfo));
            ask("What is the name of the Partiels document I am working on?", "Zorglub");
        }

        // The media files of the history are reloaded with each query so the file must exist until the end of the test
        juce::TemporaryFile imageFile(".png");
        if(Application::Neuralyzer::AgentLocal::getProjectorForModel(info.modelFile) != juce::File{})
        {
            beginTest("Media");
            // The logo is rendered on a white background so that the black text remains readable
            auto const logo = ScalableImage::fromSvg(AnlResourceData::CPLOGOIRCAMnoir_svg, AnlResourceData::CPLOGOIRCAMnoir_svgSize).getImage(780, 171);
            juce::Image image(juce::Image::RGB, logo.getWidth(), logo.getHeight(), true);
            {
                juce::Graphics g(image);
                g.fillAll(juce::Colours::white);
                g.drawImageAt(logo, 0, 0);
            }
            {
                juce::FileOutputStream stream(imageFile.getFile());
                expect(stream.openedOk() && juce::PNGImageFormat().writeImageToStream(image, stream));
            }
            expect(agent.addMedia(imageFile.getFile()).wasOk());
            ask("Which institute is named in the image I just gave you?", "IRCAM");
            ask("What is the name of the Partiels document I am working on?", "Zorglub");
            ask("What colors were in the image?", {});
        }

        // The template renders the tool call from the parsed message, so the next prompt can diverge from the generated
        // tokens in the context memory: the context memory is rolled back (with the checkpoint for the hybrid models).
        // The tool reads a file because the tools of the document cannot be used without the application window.
        beginTest("Tool Call");
        {
            juce::TemporaryFile textFile(".txt");
            expect(textFile.getFile().replaceWithText("The secret code of the studio is FANTASIO-1946."));
            auto const path = textFile.getFile().getFullPathName();
            auto const result = agent.sendQuery("Call the tool read_files once to read the file " + path + ", then tell me the secret code written in the file.");
            auto const history = agent.getHistory();
            logMessage("Tool call -> " + (history.empty() ? juce::String{} : juce::String::fromUTF8(history.back().content.c_str())) + " (context usage " + juce::String(agent.getContextCapacityUsage(), 3) + ")");
            expect(result.wasOk(), result.getErrorMessage());
            auto const hasToolCall = std::any_of(history.cbegin(), history.cend(), [](auto const& message)
                                                 {
                                                     return std::any_of(message.tool_calls.cbegin(), message.tool_calls.cend(), [](auto const& toolCall)
                                                                        {
                                                                            return toolCall.name == "read_files";
                                                                        });
                                                 });
            auto const hasToolResult = std::any_of(history.cbegin(), history.cend(), [](auto const& message)
                                                   {
                                                       return message.role == "tool" && message.tool_name == "read_files";
                                                   });
            expect(hasToolCall && hasToolResult);
            expect(!history.empty() && juce::String(history.back().content).contains("FANTASIO-1946"));
            ask("What was the secret code of the studio?", "FANTASIO-1946");
        }

        // The query is aborted during the generation and sent again: the context memory contains the partial response
        // after the end of the history, so the context memory is rolled back before the generation prompt (with the
        // checkpoint for the hybrid models)
        beginTest("Abort");
        {
            // The response must be long enough to abort the query during the generation
            auto const prompt = juce::String("Write a detailed paragraph of about 200 words that describes the studio and that includes its secret code. Do not use tools.");
            auto const numMessages = agent.getHistory().size();
            // The temporary response of the previous query is only cleared when the query starts
            auto const previousResponse = agent.getTemporaryResponse();
            std::atomic<bool> running{true};
            std::thread stopper([&]()
                                {
                                    while(running.load())
                                    {
                                        // The response must exceed the bounded rollback of the recurrent states
                                        auto const response = agent.getTemporaryResponse();
                                        if(response != previousResponse && response.length() > 300)
                                        {
                                            agent.setShouldQuit(true);
                                            return;
                                        }
                                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                                    }
                                });
            auto const abortResult = agent.sendQuery(prompt);
            running.store(false);
            stopper.join();
            agent.setShouldQuit(false);
            expect(abortResult.failed(), "The query has not been aborted");
            expectEquals(agent.getHistory().size(), numMessages);

            auto const result = agent.sendQuery(prompt);
            auto const history = agent.getHistory();
            auto const answer = history.empty() ? juce::String{} : juce::String::fromUTF8(history.back().content.c_str());
            logMessage("After abort -> " + answer + " (context usage " + juce::String(agent.getContextCapacityUsage(), 3) + ")");
            expect(result.wasOk(), result.getErrorMessage());
            expect(answer.contains("FANTASIO-1946"), answer);
        }

        // A media file of the history has been deleted: the media is replaced by a text and the conversation continues
        if(Application::Neuralyzer::AgentLocal::getProjectorForModel(info.modelFile) != juce::File{})
        {
            beginTest("Missing Media");
            expect(imageFile.getFile().deleteFile());
            ask("What is the name of the Partiels document I am working on?", "Zorglub");
        }

        auto const createInventory = [](int numItems)
        {
            juce::String inventory = "Here is the inventory of my studio:";
            for(auto i = 1; i <= numItems; ++i)
            {
                inventory << " item " << i << " is a box of " << (i * 7) % 100 << " cables;";
            }
            return inventory;
        };

        // The history occupies a significant part of the context so the second query summarizes the session
        beginTest("Summary");
        // The context leaves about 2000 tokens for the summary (the model does not always respect its maximum length,
        // some models copy a part of the inventory) and the model does not reason to keep the test short
        info.contextSize = Application::Neuralyzer::minContextSize;
        info.reasoning = Application::Neuralyzer::reasoningDisabled;
        expect(agent.initializeModel(info).wasOk());
        expect(agent.startSession().wasOk());
        ask("The Partiels document I am working on is named Zorglub. " + createInventory(660) + " Just acknowledge.", {});
        expect(agent.getContextCapacityUsage() > 0.8f, juce::String(agent.getContextCapacityUsage()));
        // The content of the summary depends on the model so the answer is only logged
        ask("What is the name of the Partiels document I am working on?", {});
        auto history = agent.getHistory();
        expect(history.size() == 5_z && juce::String(history.at(1_z).content).startsWith("Summarize our conversation"), juce::String(history.size()));
        if(history.size() == 5_z)
        {
            logMessage("Summary: " + juce::String::fromUTF8(history.at(2_z).content.c_str()));
        }

        // The result of the tool exceeds the context: it is replaced by an error so the query and the next ones succeed
        beginTest("Tool Result Too Large");
        {
            expect(agent.startSession().wasOk());
            juce::String numbers;
            for(auto i = 0; i < 8000; ++i)
            {
                numbers << (i * 7919) % 100000 << " ";
            }
            juce::TemporaryFile textFile(".txt");
            expect(textFile.getFile().replaceWithText(numbers));
            auto const result = agent.sendQuery("Call the tool read_files once to read the file " + textFile.getFile().getFullPathName() + ", then tell me if the file could be read.");
            expect(result.wasOk(), result.getErrorMessage());
            auto const messages = agent.getHistory();
            expect(std::any_of(messages.cbegin(), messages.cend(), [](auto const& message)
                               {
                                   return message.role == "tool" && juce::String(message.content).contains("too long");
                               }));
            expect(agent.getContextCapacityUsage() < 0.9f, juce::String(agent.getContextCapacityUsage()));
            ask("Did you read a file?", {});
        }

        // The result of the first tool call is removed to free up space for the result of the second one
        beginTest("Tool Results Removed");
        {
            expect(agent.startSession().wasOk());
            juce::String numbers;
            for(auto i = 0; i < 750; ++i)
            {
                numbers << (i * 7919) % 100000 << " ";
            }
            for(auto const* code : {"FANTASIO-1946", "SPIP-1938"})
            {
                juce::TemporaryFile textFile(".txt");
                expect(textFile.getFile().replaceWithText("The secret code is " + juce::String(code) + ". " + numbers));
                auto const result = agent.sendQuery("Call the tool read_files once to read the file " + textFile.getFile().getFullPathName() + ", then tell me the secret code written in this file.");
                expect(result.wasOk(), result.getErrorMessage());
                auto const messages = agent.getHistory();
                logMessage("Tool results -> " + juce::String(messages.size()) + " messages (context usage " + juce::String(agent.getContextCapacityUsage(), 3) + ")");
                expect(!messages.empty() && juce::String(messages.back().content).contains(code));
            }
            auto const messages = agent.getHistory();
            auto const numRemoved = std::count_if(messages.cbegin(), messages.cend(), [](auto const& message)
                                                  {
                                                      return message.role == "tool" && juce::String(message.content).contains("has been removed");
                                                  });
            expectEquals(static_cast<int>(numRemoved), 1);
        }

        // The history is too short to be summarized and the query exceeds the context so the user is invited to reset
        // the history
        beginTest("Context Full");
        expect(agent.initializeModel(info).wasOk());
        expect(agent.startSession().wasOk());
        ask("The Partiels document I am working on is named Zorglub.", {});
        // The session can only be summarized if the system prompt uses less than 75% of the context
        expect(agent.getContextCapacityUsage() < 0.75f, juce::String(agent.getContextCapacityUsage()));
        // The model may refuse to answer without reasoning so the answer is only logged
        ask("What is the name of the Partiels document I am working on?", {});
        history = agent.getHistory();
        expect(history.size() == 5_z && juce::String(history.at(1_z).content).startsWith("The Partiels document"), juce::String(history.size()));
        auto const result = agent.sendQuery(createInventory(1500));
        logMessage("Context full: " + result.getErrorMessage());
        expect(result.failed() && result.getErrorMessage() == Application::Neuralyzer::EngineLocal::getContextFullMessage(), result.getErrorMessage());
        expect(agent.getHistory().size() == 5_z, juce::String(agent.getHistory().size()));
    }
};

static AgentLocalTest agentLocalTest;

ANALYSE_FILE_END
