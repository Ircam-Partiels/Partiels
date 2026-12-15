#pragma once

#include "../Misc/AnlMisc.h"

ANALYSE_FILE_BEGIN

namespace Application
{
    namespace Neuralyzer
    {
        namespace Mcp
        {
            //! @brief The configuration files of the MCP clients
            //! @details The clients are configured with an entry named Partiels in the section of their MCP servers, and
            //! the other entries of the file are kept in their order (the comments of a JSON file are accepted but not
            //! kept). A TOML file (the configuration of Codex) is changed in place: only the text of the table of the entry
            //! is replaced, so that the rest of the file is kept as is (comments and formatting included).
            namespace Config
            {
                //! @brief The name of the entry of Partiels in the configurations of the clients
                static auto constexpr serverName = "Partiels";

                //! @brief Adds, replaces or removes the entry of Partiels in a configuration file (the other entries are kept)
                //! @details The file is not written if the entry is unchanged. Otherwise, the file is replaced at once (a
                //! temporary file is moved), so that a client never reads a partial file, and it keeps its permissions (for
                //! instance ~/.claude.json is only readable by its user). In a TOML file, the entry is the table
                //! [<section>.Partiels] (and its sub-tables), whose lines are written in place of the previous ones or at the
                //! end of the file (the TOML file is not validated).
                //! @param file The configuration file (the file and its directory are created if necessary)
                //! @param section The section of the MCP servers (for instance servers, mcpServers or mcp_servers)
                //! @param entry The entry (an object), or null to remove it
                //! @return The result of the operation, that fails if a JSON file is not valid, if the file cannot be
                //! written, or if a TOML file defines the entry in another form than its table (for instance with an inline
                //! table or with dotted keys)
                juce::Result setEntry(juce::File const& file, std::string const& section, nlohmann::json const& entry);
            } // namespace Config
        } // namespace Mcp
    } // namespace Neuralyzer
} // namespace Application

ANALYSE_FILE_END
