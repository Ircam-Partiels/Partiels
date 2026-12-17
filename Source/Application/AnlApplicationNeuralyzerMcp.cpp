#include "AnlApplicationNeuralyzerMcp.h"
#include "AnlApplicationInstance.h"
#include "AnlApplicationNeuralyzerMcpConfig.h"
#include <AnlNeuralyzerData.h>
#include <AnlResourceData.h>

ANALYSE_FILE_BEGIN

Application::Neuralyzer::Mcp::Connection::Connection(Dispatcher& dispatcher, DynamicToolMethods methods, std::atomic<bool> const& documentationToolsEnabled)
// The messages are received on the thread of the connection so the message thread is only used to access the document
: juce::InterprocessConnection(false)
, mDispatcher(dispatcher)
, mMethods(std::move(methods))
, mMethodsWithoutDocumentation(mMethods)
, mDocumentationToolsEnabled(documentationToolsEnabled)
{
    mMethodsWithoutDocumentation.searchDocsFn = nullptr;
    mMethodsWithoutDocumentation.loadDocsFn = nullptr;
}

Application::Neuralyzer::Mcp::Connection::~Connection()
{
    disconnect();
}

void Application::Neuralyzer::Mcp::Connection::connectionMade()
{
    MiscDebug("Application::Neuralyzer::Mcp::Connection", "MCP client connected");
}

void Application::Neuralyzer::Mcp::Connection::connectionLost()
{
    MiscDebug("Application::Neuralyzer::Mcp::Connection", "MCP client disconnected");
}

void Application::Neuralyzer::Mcp::Connection::messageReceived(juce::MemoryBlock const& message)
{
    auto const send = [this](nlohmann::json const& response)
    {
        auto const text = response.dump();
        MiscDebug("Application::Neuralyzer::Mcp::Connection", "MCP client answers message: " + text);
        sendMessage(juce::MemoryBlock(text.c_str(), text.size()));
    };

    auto const text = message.toString().toStdString();
    MiscDebug("Application::Neuralyzer::Mcp::Connection", "MCP client received message: " + text);
    nlohmann::json request;
    try
    {
        request = nlohmann::json::parse(text);
    }
    catch(std::exception const& e)
    {
        send(createErrorResponse(nullptr, ErrorCode::parseError, std::string("Parse error: ") + e.what()));
        return;
    }
    if(!request.is_object())
    {
        send(createErrorResponse(nullptr, ErrorCode::invalidRequest, "The request must be an object."));
        return;
    }

    // The notifications (without identifier) don't expect any response
    auto const hasId = request.contains("id");
    auto const id = hasId ? request.at("id") : nlohmann::json{};
    try
    {
        // The documentation tools are removed from the list and can't be called when they are disabled
        auto const& methods = mDocumentationToolsEnabled.load() ? mMethods : mMethodsWithoutDocumentation;
        auto const result = mDispatcher.callMethod(request, methods);
        if(hasId)
        {
            send(createResultResponse(id, result));
        }
    }
    catch(ProtocolError const& e)
    {
        if(hasId)
        {
            send(createErrorResponse(id, e.getCode(), e.what()));
        }
    }
    catch(std::exception const& e)
    {
        if(hasId)
        {
            send(createErrorResponse(id, ErrorCode::internalError, e.what()));
        }
    }
    catch(...)
    {
        if(hasId)
        {
            send(createErrorResponse(id, ErrorCode::internalError, "Unknown error"));
        }
    }
}

Application::Neuralyzer::Mcp::Server::Server(Accessor& accessor, Dispatcher& dispatcher, DynamicToolMethods methods)
: mAccessor(accessor)
, mDispatcher(dispatcher)
, mMethods(std::move(methods))
{
    mListener.onAttrChanged = [this]([[maybe_unused]] Accessor const& acsr, AttrType attr)
    {
        // The configuration file of a client may not be valid or writable
        auto const showError = [](juce::Result const& result)
        {
            if(result.failed())
            {
                auto const options = juce::MessageBoxOptions()
                                         .withIconType(juce::AlertWindow::WarningIcon)
                                         .withTitle(juce::translate("Failed to update the MCP configuration of the client"))
                                         .withMessage(result.getErrorMessage())
                                         .withButton(juce::translate("Ok"), 0);
                juce::AlertWindow::showAsync(options, nullptr);
            }
        };
        switch(attr)
        {
            case AttrType::modelInfo:
            case AttrType::effectiveState:
            case AttrType::agentBackend:
            case AttrType::enableThinking:
            case AttrType::showAdvancedSettings:
            case AttrType::ragModelsDownload:
            case AttrType::localModelsDownload:
                break;
            case AttrType::mcpServer:
            {
                updateListeningState();
                break;
            }
            case AttrType::mcpForCopilotApp:
            {
                showError(setCopilotApplicationEnabled(acsr.getAttr<AttrType::mcpForCopilotApp>()));
                break;
            }
            case AttrType::mcpForClaudeCode:
            {
                showError(setClaudeCodeEnabled(acsr.getAttr<AttrType::mcpForClaudeCode>()));
                break;
            }
            case AttrType::mcpForCodex:
            {
                showError(setCodexEnabled(acsr.getAttr<AttrType::mcpForCodex>()));
                break;
            }
            case AttrType::mcpForLlamaCpp:
            {
                showError(setLlamaCppEnabled(acsr.getAttr<AttrType::mcpForLlamaCpp>()));
                break;
            }
            case AttrType::mcpDocumentationTools:
            {
                mDocumentationToolsEnabled.store(acsr.getAttr<AttrType::mcpDocumentationTools>());
                break;
            }
        }
    };
    mAccessor.addListener(mListener, NotificationType::synchronous);

    // Partiels is now installed in Claude as an extension (see openClaudeExtension()): the entry of Partiels written
    // directly in the configuration file of Claude by the previous versions is removed
#ifdef JUCE_MAC
    auto const claudeDirectory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Application Support").getChildFile("Claude");
#else
    auto const claudeDirectory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Claude");
#endif
    [[maybe_unused]] auto const result = Config::setEntry(claudeDirectory.getChildFile("claude_desktop_config.json"), "mcpServers", nullptr);
}

Application::Neuralyzer::Mcp::Server::~Server()
{
    mAccessor.removeListener(mListener);
    // The entries of the clients are kept so that the clients can get the list of the tools and launch Partiels (on
    // macOS) when it is not running
    stop();
    mConnections.clear();
}

void Application::Neuralyzer::Mcp::Server::updateListeningState()
{
    auto const shouldListen = mAccessor.getAttr<AttrType::mcpServer>();
    auto const isListening = getBoundPort() >= 0;
    if(shouldListen == isListening)
    {
        return;
    }
    if(shouldListen)
    {
        // Only accept local connections: the MCP server has no authentication
        if(!beginWaitingForSocket(Host::defaultPort, "127.0.0.1"))
        {
            MiscDebug("Application::Neuralyzer::Mcp::Server", "Failed to start MCP server on port " + juce::String(Host::defaultPort));
        }
    }
    else
    {
        stop();
        mConnections.clear();
    }
}

juce::InterprocessConnection* Application::Neuralyzer::Mcp::Server::createConnectionObject()
{
    // Several clients can be connected at the same time (Claude and Copilot for example)
    // The connections closed by their clients are removed when a new client connects
    std::erase_if(mConnections, [](auto const& connection)
                  {
                      return !connection->isConnected();
                  });
    mConnections.push_back(std::make_unique<Connection>(mDispatcher, mMethods, mDocumentationToolsEnabled));
    return mConnections.back().get();
}

juce::String Application::Neuralyzer::Mcp::Server::getPartielsExecutablePath()
{
#if JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::SpecialLocationType::currentExecutableFile).getFullPathName();
#else
    return juce::File::getSpecialLocation(juce::File::SpecialLocationType::hostApplicationPath).getFullPathName();
#endif
}

juce::Result Application::Neuralyzer::Mcp::Server::createClaudeExtension(juce::File const& file)
{
    // See https://github.com/modelcontextprotocol/mcpb/blob/main/MANIFEST.md
    static auto constexpr relayPath = "server/McpRelay.js";
    static auto constexpr offlinePath = "server/offline.json";
    static auto constexpr iconPath = "icon.png";

    // The responses used by the relay when Partiels is not running
    auto offline = Host::createOfflineResponses();
    auto const offlineText = offline.dump();

    nlohmann::json manifest;
    manifest["manifest_version"] = "0.3";
    manifest["name"] = "partiels";
    manifest["display_name"] = ProjectInfo::projectName;
    manifest["version"] = ProjectInfo::versionString;
    manifest["description"] = "Analyze audio files and edit the analysis results in Partiels.";
    manifest["long_description"] = "Gives Claude access to the document open in Partiels: create and configure analysis tracks with Vamp plugins, read and edit the analysis results, organize the tracks and groups, and search the documentation of Partiels. Partiels must be running with the option \"MCP Server\" enabled in the settings of its agent (on macOS, Partiels is launched automatically when Claude uses one of its tools).";
    manifest["author"] = {{"name", ProjectInfo::companyName}, {"url", "https://www.ircam.fr/"}};
    manifest["homepage"] = "https://ircam-partiels.github.io/Partiels/";
    manifest["repository"] = {{"type", "git"}, {"url", "https://github.com/Ircam-Partiels/Partiels"}};
    manifest["icon"] = iconPath;
    manifest["server"]["type"] = "node";
    manifest["server"]["entry_point"] = relayPath;
    // The relay is run with the Node.js runtime embedded in Claude
    manifest["server"]["mcp_config"]["command"] = "node";
    manifest["server"]["mcp_config"]["args"] = nlohmann::json::array({std::string("${__dirname}/") + relayPath, std::to_string(Host::defaultPort)});
    // The tools are listed in the window of the extension in Claude
    manifest["tools"] = nlohmann::json::array();
    for(auto const& tool : offline.at("results").at("tools/list").at("tools"))
    {
        manifest["tools"].push_back({{"name", tool.value("name", std::string{})}, {"description", tool.value("description", std::string{})}});
    }
    manifest["keywords"] = nlohmann::json::array({"audio", "analysis", "music", "vamp", "ircam"});
    manifest["license"] = "AGPL-3.0";
    manifest["compatibility"]["platforms"] = nlohmann::json::array({"darwin", "win32", "linux"});
    manifest["compatibility"]["runtimes"]["node"] = ">=16.0.0";

    auto const manifestText = manifest.dump(2);
    auto const time = juce::Time::getCurrentTime();
    juce::ZipFile::Builder builder;
    builder.addEntry(std::make_unique<juce::MemoryInputStream>(manifestText.data(), manifestText.size(), true), 9, "manifest.json", time);
    builder.addEntry(std::make_unique<juce::MemoryInputStream>(AnlNeuralyzerData::McpRelay_js, AnlNeuralyzerData::McpRelay_jsSize, false), 9, relayPath, time);
    builder.addEntry(std::make_unique<juce::MemoryInputStream>(offlineText.data(), offlineText.size(), true), 9, offlinePath, time);
    builder.addEntry(std::make_unique<juce::MemoryInputStream>(AnlResourceData::icon_png, AnlResourceData::icon_pngSize, false), 9, iconPath, time);

    auto const directoryResult = file.getParentDirectory().createDirectory();
    if(directoryResult.failed())
    {
        return directoryResult;
    }
    juce::TemporaryFile temporaryFile(file);
    {
        juce::FileOutputStream stream(temporaryFile.getFile());
        if(!stream.openedOk())
        {
            return juce::Result::fail(juce::translate("Failed to create output stream for the file \"FILEPATH\".").replace("FILEPATH", file.getFullPathName()));
        }
        if(!builder.writeToStream(stream, nullptr) || (stream.flush(), stream.getStatus().failed()))
        {
            return juce::Result::fail(juce::translate("Failed to write to the file \"FILEPATH\".").replace("FILEPATH", file.getFullPathName()));
        }
    }
    if(!temporaryFile.overwriteTargetFileWithTemporary())
    {
        return juce::Result::fail(juce::translate("Failed to write to the file \"FILEPATH\".").replace("FILEPATH", file.getFullPathName()));
    }
    return juce::Result::ok();
}

juce::Result Application::Neuralyzer::Mcp::Server::openClaudeExtension()
{
    auto const root = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    auto const file = resolveDirectory(root).getChildFile("Partiels.mcpb");
    auto const result = createClaudeExtension(file);
    if(result.failed())
    {
        return result;
    }
    // Claude shows the window of the extension that allows to install or uninstall it
    if(!file.startAsProcess())
    {
        file.revealToUser();
        return juce::Result::fail(juce::translate("The Claude desktop application could not open the extension FLNAME. Make sure the application is installed, then drag and drop the file onto its window.").replace("FLNAME", file.getFullPathName()));
    }
    return juce::Result::ok();
}

juce::Result Application::Neuralyzer::Mcp::Server::setCopilotApplicationEnabled(bool enabled)
{
#ifdef JUCE_MAC
    auto const directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                               .getChildFile("Application Support")
                               .getChildFile("Code")
                               .getChildFile("User");
#else
    auto const directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                               .getChildFile("Code")
                               .getChildFile("User");
#endif
    auto const file = directory.getChildFile("mcp.json");
    auto const entry = enabled ? nlohmann::json{{"type", "stdio"}, {"command", getPartielsExecutablePath().toStdString()}, {"args", nlohmann::json::array({Neuralyzer::Mcp::Host::defaultArg})}} : nlohmann::json{};
    return Config::setEntry(file, "servers", entry);
}

juce::Result Application::Neuralyzer::Mcp::Server::setClaudeCodeEnabled(bool enabled)
{
    // The entry of claude mcp add --scope user Partiels -- <executable> --mcp-host
    auto const file = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile(".claude.json");
    auto const entry = enabled ? nlohmann::json{{"type", "stdio"}, {"command", getPartielsExecutablePath().toStdString()}, {"args", nlohmann::json::array({Neuralyzer::Mcp::Host::defaultArg})}, {"env", nlohmann::json::object()}} : nlohmann::json{};
    return Config::setEntry(file, "mcpServers", entry);
}

juce::Result Application::Neuralyzer::Mcp::Server::setCodexEnabled(bool enabled)
{
    // Codex stops the start of a server after 10 seconds and a call of a tool after 60 seconds by default, which the
    // first launch of the executable and the launch of Partiels by the host followed by an analysis can exceed
    auto const file = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile(".codex").getChildFile("config.toml");
    auto const entry = enabled ? nlohmann::json{{"command", getPartielsExecutablePath().toStdString()}, {"args", nlohmann::json::array({Neuralyzer::Mcp::Host::defaultArg})}, {"startup_timeout_sec", 30}, {"tool_timeout_sec", 300}} : nlohmann::json{};
    return Config::setEntry(file, "mcp_servers", entry);
}

juce::File Application::Neuralyzer::Mcp::Server::getLlamaCppConfigFile()
{
    // llama-server has no default location for its MCP configuration: the file must be given with --mcp-servers-config
    auto const root = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    return resolveDirectory(root).getChildFile("llama_mcp_config.json");
}

juce::Result Application::Neuralyzer::Mcp::Server::setLlamaCppEnabled(bool enabled)
{
    auto const entry = enabled ? nlohmann::json{{"command", getPartielsExecutablePath().toStdString()}, {"args", nlohmann::json::array({Neuralyzer::Mcp::Host::defaultArg})}, {"timeout_ms", 300000}} : nlohmann::json{};
    return Config::setEntry(getLlamaCppConfigFile(), "mcpServers", entry);
}

nlohmann::json Application::Neuralyzer::Mcp::Host::createOfflineResponses()
{
    Dispatcher dispatcher(Instance::get());
    auto responses = dispatcher.createOfflineResponses();
    // The relays launch Partiels with its bundle identifier on macOS
    responses["macosBundleIdentifier"] = PARTIELS_BUNDLE_ID;
    return responses;
}

bool Application::Neuralyzer::Mcp::Host::run(int port)
{
    // Writes a message on the standard output (from the main thread or from the thread of the connection)
    static auto const write = [](std::string const& text)
    {
        static std::mutex mutex;
        std::unique_lock<std::mutex> lock(mutex);
        std::cout << juce::String(text).trimEnd() << std::endl;
    };

    class ClientConnection
    : public juce::InterprocessConnection
    {
    public:
        ClientConnection()
        : juce::InterprocessConnection(false)
        {
        }

        ~ClientConnection() override
        {
            disconnect();
        }

        // juce::InterprocessConnection
        void connectionMade() override
        {
            MiscDebug("Application::Neuralyzer::Mcp::Host", "MCP host connected");
        }

        void connectionLost() override
        {
            MiscDebug("Application::Neuralyzer::Mcp::Host", "MCP host disconnected");
            // The pending requests will never be answered by the server
            std::set<std::string> pendingRequests;
            {
                std::unique_lock<std::mutex> lock(mMutex);
                pendingRequests.swap(mPendingRequests);
            }
            for(auto const& id : pendingRequests)
            {
                write(createErrorResponse(nlohmann::json::parse(id), ErrorCode::internalError, "The connection to Partiels has been lost.").dump());
            }
        }

        void messageReceived(juce::MemoryBlock const& message) override
        {
            auto const text = message.toString().toStdString();
            MiscDebug("Application::Neuralyzer::Mcp::Host", "MCP host received message: " + text);
            try
            {
                auto const response = nlohmann::json::parse(text);
                if(response.is_object() && response.contains("id"))
                {
                    std::unique_lock<std::mutex> lock(mMutex);
                    mPendingRequests.erase(response.at("id").dump());
                }
            }
            catch(...)
            {
            }
            write(text);
        }

        bool send(nlohmann::json const& message)
        {
            auto const id = message.is_object() && message.contains("id") ? std::optional<std::string>(message.at("id").dump()) : std::nullopt;
            if(id.has_value())
            {
                std::unique_lock<std::mutex> lock(mMutex);
                mPendingRequests.insert(id.value());
            }
            auto const text = message.dump();
            MiscDebug("Application::Neuralyzer::Mcp::Host", "MCP host send message: " + text);
            if(sendMessage(juce::MemoryBlock(text.c_str(), text.size())))
            {
                return true;
            }
            if(id.has_value())
            {
                std::unique_lock<std::mutex> lock(mMutex);
                mPendingRequests.erase(id.value());
            }
            return false;
        }

    private:
        std::mutex mMutex;
        std::set<std::string> mPendingRequests;
    };

    static auto const getMethod = [](nlohmann::json const& message)
    {
        return message.is_object() && message.contains("method") && message.at("method").is_string() ? message.at("method").get<std::string>() : std::string{};
    };

    MiscDebug("Application::Neuralyzer::Mcp::Host", "start");
    // The host (re)connects to the server when it receives a message so it works even if Partiels is launched later
    ClientConnection clientConnection;
    auto const connect = [&]()
    {
        return clientConnection.isConnected() || clientConnection.connectToSocket("127.0.0.1", port, 1000);
    };
    connect();

    // When Partiels is not running, the static methods (initialize, tools/list...) are answered with the
    // offline responses so the client gets the tools, and the tool calls are answered with an error that
    // explains how to launch Partiels
    auto const offline = createOfflineResponses();
    auto const answerOffline = [&](nlohmann::json const& message)
    {
        auto const& id = message.at("id");
        auto const method = getMethod(message);
        auto const& results = offline.at("results");
        if(method == "initialize")
        {
            // The version requested by the client is used if it is supported, otherwise the latest version is used
            auto result = results.at("initialize");
            auto const& versions = offline.at("protocolVersions");
            auto const params = message.contains("params") && message.at("params").is_object() ? message.at("params") : nlohmann::json::object();
            if(params.contains("protocolVersion") && std::find(versions.cbegin(), versions.cend(), params.at("protocolVersion")) != versions.cend())
            {
                result["protocolVersion"] = params.at("protocolVersion");
            }
            return createResultResponse(id, result);
        }
        if(method == "tools/call")
        {
            return createResultResponse(id, offline.at("toolCallResult"));
        }
        // The documentation is static (except the lists of the plugins) so it is read without Partiels (for instance
        // by Sake, which indexes it)
        if(method == "resources/read")
        {
            auto const params = message.value("params", nlohmann::json::object());
            auto const uri = params.is_object() && params.contains("uri") && params.at("uri").is_string() ? params.at("uri").get<std::string>() : std::string{};
            if(auto const result = Dispatcher::readStaticResource(uri))
            {
                return createResultResponse(id, *result);
            }
        }
        if(!method.empty() && results.contains(method))
        {
            return createResultResponse(id, results.at(method));
        }
        return createErrorResponse(id, ErrorCode::internalError, "Partiels is not running or its MCP server is not enabled.");
    };

    // On macOS, Partiels is launched when a tool is called and Partiels is not running (at most once per minute,
    // in case Partiels is running with its MCP server disabled), then the host waits for the connection
#if JUCE_MAC
    juce::uint32 lastLaunchTime = 0;
    auto hasLaunched = false;
#endif
    auto const launchAndConnect = [&]()
    {
#if JUCE_MAC
        if(juce::SystemStats::getEnvironmentVariable("PARTIELS_MCP_NO_LAUNCH", {}).isNotEmpty())
        {
            return false;
        }
        auto const now = juce::Time::getMillisecondCounter();
        if(hasLaunched && now - lastLaunchTime < launchIntervalMs)
        {
            return false;
        }
        hasLaunched = true;
        lastLaunchTime = now;
        MiscDebug("Application::Neuralyzer::Mcp::Host", "launch Partiels");
        juce::ChildProcess process;
        if(!process.start(juce::StringArray{"open", "-g", "-b", offline.at("macosBundleIdentifier").get<std::string>()}, 0))
        {
            return false;
        }
        process.waitForProcessToFinish(5000);
        while(juce::Time::getMillisecondCounter() - now < launchTimeoutMs)
        {
            if(connect())
            {
                return true;
            }
            juce::Thread::sleep(250);
        }
        return false;
#else
        // On Windows and Linux, several instances of Partiels can run at the same time so Partiels is not launched
        // (a new instance would be created if Partiels is running with its MCP server disabled)
        return false;
#endif
    };

    std::string line;
    while(std::getline(std::cin, line))
    {
        if(juce::String(line).trim().isEmpty())
        {
            continue;
        }
        nlohmann::json message;
        try
        {
            message = nlohmann::json::parse(line);
        }
        catch(std::exception const& e)
        {
            write(createErrorResponse(nullptr, ErrorCode::parseError, std::string("Parse error: ") + e.what()).dump());
            continue;
        }
        auto const method = getMethod(message);
        if(method == "shutdown")
        {
            MiscDebug("Application::Neuralyzer::Mcp::Host", "shutdown");
            return true;
        }
        auto const isRequest = message.is_object() && message.contains("id");
        if((connect() || (isRequest && method == "tools/call" && launchAndConnect())) && clientConnection.send(message))
        {
            continue;
        }
        if(isRequest)
        {
            write(answerOffline(message).dump());
        }
    }
    MiscDebug("Application::Neuralyzer::Mcp::Host", "quit");
    return true;
}

ANALYSE_FILE_END
