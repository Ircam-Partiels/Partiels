#pragma once

#include "AnlApplicationNeuralyzerMcpDispatcher.h"

ANALYSE_FILE_BEGIN

namespace Application
{
    namespace Neuralyzer
    {
        namespace Mcp
        {
            class Connection
            : public juce::InterprocessConnection
            {
            public:
                //! @brief Creates a connection with an external client
                //! @param dispatcher The dispatcher of the MCP methods
                //! @param methods The methods of the dynamic tools available to the client (they must be thread-safe)
                //! @param documentationToolsEnabled Whether the documentation tools (search_docs and load_docs) are available to the client
                Connection(Dispatcher& dispatcher, DynamicToolMethods methods, std::atomic<bool> const& documentationToolsEnabled);
                ~Connection() override;

                // juce::InterprocessConnection
                void connectionMade() override;
                void connectionLost() override;
                void messageReceived(juce::MemoryBlock const& message) override;

            private:
                Dispatcher& mDispatcher;
                DynamicToolMethods mMethods;
                DynamicToolMethods mMethodsWithoutDocumentation;
                std::atomic<bool> const& mDocumentationToolsEnabled;
            };

            class Server
            : public juce::InterprocessConnectionServer
            {
            public:
                //! @brief Creates the server of the external clients
                //! @param accessor The accessor of the Neuralyzer model
                //! @param dispatcher The dispatcher of the MCP methods
                //! @param methods The methods of the dynamic tools available to the clients (they must be thread-safe)
                Server(Accessor& accessor, Dispatcher& dispatcher, DynamicToolMethods methods);
                ~Server() override;

                //! @brief Creates the extension of Partiels for the Claude desktop application (MCP Bundle)
                //! @details The extension contains a Node.js script that relays the messages between Claude and the MCP server of Partiels
                //! @param file The output file (.mcpb)
                //! @return The result of the operation
                static juce::Result createClaudeExtension(juce::File const& file);

                //! @brief Creates the extension of Partiels for the Claude desktop application and opens it with Claude
                //! @details Claude shows the window of the extension that allows to install or uninstall it.
                //! If the extension cannot be opened, the file of the extension is revealed to the user.
                //! @return The result of the operation
                static juce::Result openClaudeExtension();

                //! @brief Registers or unregisters Partiels in the user MCP configuration file of Visual Studio Code (GitHub Copilot)
                //! @param enabled Whether Partiels is registered
                //! @return The result of the operation
                static juce::Result setCopilotApplicationEnabled(bool enabled);

                //! @brief Registers or unregisters Partiels in the user configuration file of Claude Code (~/.claude.json)
                //! @details The MCP servers of the user scope are shared by the command line of Claude Code and its extensions for the IDEs.
                //! @param enabled Whether Partiels is registered
                //! @return The result of the operation
                static juce::Result setClaudeCodeEnabled(bool enabled);

                //! @brief Registers or unregisters Partiels in the configuration file of Codex (~/.codex/config.toml)
                //! @details The MCP servers of Codex are shared by the ChatGPT desktop application, the command line of Codex and its extensions for the IDEs.
                //! @param enabled Whether Partiels is registered
                //! @return The result of the operation
                static juce::Result setCodexEnabled(bool enabled);

                //! @brief Creates or removes the MCP configuration file of the llama.cpp server
                //! @param enabled Whether Partiels is registered
                //! @return The result of the operation
                static juce::Result setLlamaCppEnabled(bool enabled);

                //! @brief Gets the MCP configuration file of the llama.cpp server (given to llama-server with --mcp-servers-config)
                static juce::File getLlamaCppConfigFile();

            protected:
                // juce::InterprocessConnectionServer
                juce::InterprocessConnection* createConnectionObject() override;

            private:
                void updateListeningState();
                static juce::String getPartielsExecutablePath();

                Accessor& mAccessor;
                Dispatcher& mDispatcher;
                DynamicToolMethods mMethods;
                std::atomic<bool> mDocumentationToolsEnabled{true};
                Accessor::Listener mListener{typeid(*this).name()};
                std::vector<std::unique_ptr<Connection>> mConnections;
            };

            namespace Host
            {
                static auto constexpr defaultPort = 3939;
                static auto constexpr defaultArg = "--mcp-host";
                static auto constexpr launchTimeoutMs = 20000u;
                static auto constexpr launchIntervalMs = 60000u;

                //! @brief Creates the responses used by the relays when Partiels is not running
                //! @details See Dispatcher::createOfflineResponses(), the bundle identifier of Partiels on macOS is added ('macosBundleIdentifier')
                nlohmann::json createOfflineResponses();

                //! @brief Relays the messages between the standard input/output and the MCP server of Partiels
                //! @param port The port of the MCP server
                //! @return true if the host ended normally
                bool run(int port);
            } // namespace Host
        } // namespace Mcp
    } // namespace Neuralyzer
} // namespace Application

ANALYSE_FILE_END
