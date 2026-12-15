#include "AnlApplicationNeuralyzerMcpConfig.h"
#include <regex>

#if !JUCE_WINDOWS
#include <sys/stat.h>
#endif

ANALYSE_FILE_BEGIN

juce::Result Application::Neuralyzer::Mcp::Config::setEntry(juce::File const& file, std::string const& section, nlohmann::json const& entry)
{
    auto const text = file.existsAsFile() ? file.loadFileAsString().toStdString() : std::string();
    std::string result;
    try
    {
        if(file.hasFileExtension("toml"))
        {
            // The entry is the table [<section>.Partiels] and its sub-tables (the form written by Partiels and by codex
            // mcp add), whose lines are replaced so that the rest of the file is kept as is (comments and formatting)
            auto const lineBreak = juce::String(text.find("\r\n") != std::string::npos ? "\r\n" : "\n");
            auto lines = juce::StringArray::fromLines(juce::String::fromUTF8(text.c_str()));
            if(!text.empty() && text.back() == '\n')
            {
                // The empty line after the last line break
                lines.remove(lines.size() - 1);
            }
            auto const header = "[" + juce::String(section) + "." + serverName + "]";
            // The text of a line without its comment
            auto const getContent = [](juce::String const& line)
            {
                return line.upToFirstOccurrenceOf("#", false, false).trim();
            };

            // The lines of the table of the entry and of its sub-tables, until the next table (the blank lines and the
            // comments that precede the next table are not part of the entry)
            auto start = -1;
            for(auto i = 0; i < lines.size() && start < 0; ++i)
            {
                if(getContent(lines[i]) == header)
                {
                    start = i;
                }
            }
            auto end = start + 1;
            for(auto i = start + 1; start >= 0 && i < lines.size(); ++i)
            {
                auto const line = lines[i].trim();
                if(line.startsWith("[") && !getContent(line).startsWith(header.dropLastCharacters(1) + "."))
                {
                    break;
                }
                if(line.isNotEmpty() && !line.startsWith("#"))
                {
                    end = i + 1;
                }
            }

            // The entry defined in another form (an inline table, dotted keys, quoted keys, an array of tables) or in an
            // inline table of the MCP servers is not changed, since adding the table would define it twice
            std::regex const otherForm(R"((^|[\s{,.\[])["']?()" + std::string(serverName) + R"(["']?\s*[=.\]]|)" + section + R"(["']?\s*=))");
            for(auto i = 0; i < lines.size(); ++i)
            {
                if((i < start || i >= end) && std::regex_search(getContent(lines[i]).toStdString(), otherForm))
                {
                    return juce::Result::fail(juce::translate("The configuration file FLNAME defines the MCP server Partiels in a form that cannot be changed automatically: edit the file manually.").replace("FLNAME", file.getFullPathName()));
                }
            }

            // The values are written in the inline form of TOML, whose strings, numbers and booleans are the ones of JSON
            auto const toKey = [](std::string const& key)
            {
                auto const isBare = !key.empty() && std::all_of(key.cbegin(), key.cend(), [](char character)
                                                                {
                                                                    return juce::CharacterFunctions::isLetterOrDigit(character) || character == '_' || character == '-';
                                                                });
                return isBare ? key : nlohmann::json(key).dump();
            };
            auto const toValue = [&](auto const& self, nlohmann::json const& value) -> std::string
            {
                std::string valueText;
                if(value.is_array())
                {
                    for(auto const& item : value)
                    {
                        valueText += (valueText.empty() ? "" : ", ") + self(self, item);
                    }
                    return "[" + valueText + "]";
                }
                if(value.is_object())
                {
                    for(auto const& item : value.items())
                    {
                        valueText += (valueText.empty() ? "{ " : ", ") + toKey(item.key()) + " = " + self(self, item.value());
                    }
                    return valueText.empty() ? "{}" : valueText + " }";
                }
                return value.dump();
            };
            juce::StringArray block;
            if(!entry.is_null())
            {
                block.add(header);
                for(auto const& item : entry.items())
                {
                    block.add(toKey(item.key()) + " = " + toValue(toValue, item.value()));
                }
            }

            if(start < 0)
            {
                if(block.isEmpty())
                {
                    return juce::Result::ok();
                }
                if(!lines.isEmpty() && lines[lines.size() - 1].trim().isNotEmpty())
                {
                    lines.add({});
                }
                lines.addArray(block);
            }
            else
            {
                // The file is not written if the entry is unchanged (a client may write its configuration at the same time)
                if(juce::StringArray(lines.begin() + start, end - start) == block)
                {
                    return juce::Result::ok();
                }
                lines.removeRange(start, end - start);
                for(auto i = 0; i < block.size(); ++i)
                {
                    lines.insert(start + i, block[i]);
                }
                // A removed table leaves a single blank line between the tables that surround it
                auto const isBlank = [&](int index)
                {
                    return !juce::isPositiveAndBelow(index, lines.size()) || lines[index].trim().isEmpty();
                };
                if(block.isEmpty() && !lines.isEmpty() && isBlank(start - 1) && isBlank(start))
                {
                    lines.remove(start < lines.size() ? start : start - 1);
                }
            }
            result = lines.isEmpty() ? std::string() : (lines.joinIntoString(lineBreak) + lineBreak).toStdString();
        }
        else
        {
            // The comments are accepted (VS Code) and the order of the fields is kept (the configuration of Claude Code
            // is a large file that it also writes)
            auto json = text.empty() ? nlohmann::ordered_json::object() : nlohmann::ordered_json::parse(text, nullptr, true, true);
            if(!json.is_object() || (json.contains(section) && !json.at(section).is_object()))
            {
                return juce::Result::fail(juce::translate("The configuration file FLNAME is not valid: the MCP servers must be an object.").replace("FLNAME", file.getFullPathName()));
            }
            auto const hasEntry = json.contains(section) && json.at(section).contains(serverName);
            // The file is not written if the entry is unchanged (a client may write its configuration at the same time)
            if(hasEntry ? nlohmann::json::parse(json.at(section).at(serverName).dump()) == entry : entry.is_null())
            {
                return juce::Result::ok();
            }
            if(entry.is_null())
            {
                json.at(section).erase(serverName);
            }
            else
            {
                json[section][serverName] = nlohmann::ordered_json::parse(entry.dump());
            }
            result = json.dump(2) + "\n";
        }
    }
    catch(std::exception const& exception)
    {
        return juce::Result::fail(juce::translate("The configuration file FLNAME is not valid: MESSAGE").replace("FLNAME", file.getFullPathName()).replace("MESSAGE", juce::String::fromUTF8(exception.what())));
    }

    // juce::File::replaceWithText() replaces the file at once with a temporary file (a client never reads a partial
    // file) but the temporary file has the default permissions, so the permissions of the file are restored (for
    // instance ~/.claude.json is only readable by its user)
#if !JUCE_WINDOWS
    struct stat status = {};
    auto const hasStatus = ::stat(file.getFullPathName().toRawUTF8(), &status) == 0;
#endif
    if(file.getParentDirectory().createDirectory().failed() || !file.replaceWithText(juce::String::fromUTF8(result.c_str()), false, false, nullptr))
    {
        return juce::Result::fail(juce::translate("The configuration file FLNAME cannot be written.").replace("FLNAME", file.getFullPathName()));
    }
#if !JUCE_WINDOWS
    if(hasStatus)
    {
        ::chmod(file.getFullPathName().toRawUTF8(), status.st_mode & static_cast<mode_t>(07777));
    }
#endif
    return juce::Result::ok();
}

class McpConfigTest
: public juce::UnitTest
{
public:
    McpConfigTest()
    : juce::UnitTest("McpConfig", "Application")
    {
    }

    ~McpConfigTest() override = default;

    void runTest() override
    {
        namespace Config = Application::Neuralyzer::Mcp::Config;
        juce::TemporaryFile const temporaryDirectory;
        // Gets the entry of Partiels in a JSON configuration file (null if the file or the entry does not exist)
        auto const getEntry = [](juce::File const& file, std::string const& section) -> nlohmann::json
        {
            auto const json = file.existsAsFile() ? nlohmann::json::parse(file.loadFileAsString().toStdString(), nullptr, true, true) : nlohmann::json::object();
            return json.contains(section) && json.at(section).contains(Config::serverName) ? json.at(section).at(Config::serverName) : nlohmann::json{};
        };
        auto const entry = nlohmann::json{{"command", "/Applications/Partiels.app/Contents/MacOS/Partiels"}, {"args", nlohmann::json::array({"--mcp-host"})}};

        beginTest("JSON");
        {
            auto const file = temporaryDirectory.getFile().getChildFile("User").getChildFile("mcp.json");
            // A missing file is not created to remove the entry
            expect(getEntry(file, "servers").is_null());
            expect(Config::setEntry(file, "servers", nullptr).wasOk());
            expect(!file.exists());

            // The other entries and fields are kept in their order, and the comments are accepted
            expect(file.getParentDirectory().createDirectory().wasOk());
            expect(file.replaceWithText(R"({
    // The servers of the user
    "servers": {"github": {"type": "http", "url": "https://api.githubcopilot.com/mcp/"}},
    "inputs": []
})"));
#if !JUCE_WINDOWS
            expect(::chmod(file.getFullPathName().toRawUTF8(), 0600) == 0);
#endif
            expect(Config::setEntry(file, "servers", entry).wasOk());
            expect(getEntry(file, "servers") == entry, getEntry(file, "servers").dump());
            auto const json = nlohmann::ordered_json::parse(file.loadFileAsString().toStdString());
            expect(json.at("servers").contains("github") && json.contains("inputs") && json.begin().key() == "servers", json.dump());
#if !JUCE_WINDOWS
            struct stat status = {};
            expect(::stat(file.getFullPathName().toRawUTF8(), &status) == 0 && (status.st_mode & 0777) == 0600);
#endif
            // The file is not written if the entry is unchanged
            auto const modificationTime = juce::Time(2000, 0, 1, 0, 0);
            expect(file.setLastModificationTime(modificationTime));
            expect(Config::setEntry(file, "servers", entry).wasOk());
            expect(file.getLastModificationTime() == modificationTime);

            expect(Config::setEntry(file, "servers", nullptr).wasOk());
            auto const removed = nlohmann::json::parse(file.loadFileAsString().toStdString());
            expect(removed.at("servers").contains("github") && !removed.at("servers").contains(Config::serverName), removed.dump());

            // An invalid file is never replaced
            for(auto const& content : {juce::String("{\"servers\": {},}"), juce::String("[]"), juce::String(R"({"servers": []})")})
            {
                expect(file.replaceWithText(content));
                auto const result = Config::setEntry(file, "servers", entry);
                expect(result.failed() && result.getErrorMessage().contains("is not valid"), result.getErrorMessage());
                expectEquals(file.loadFileAsString(), content);
            }
        }

        beginTest("TOML");
        {
            auto const file = temporaryDirectory.getFile().getChildFile(".codex").getChildFile("config.toml");
            auto const getText = [&]()
            {
                return file.loadFileAsString();
            };
            auto const write = [&](juce::String const& content)
            {
                return file.replaceWithText(content, false, false, "\n");
            };
            auto const block = juce::String("[mcp_servers.Partiels]\nargs = [\"--mcp-host\"]\ncommand = \"/Applications/Partiels.app/Contents/MacOS/Partiels\"\n");

            // A missing file
            expect(Config::setEntry(file, "mcp_servers", nullptr).wasOk());
            expect(!file.exists());
            expect(Config::setEntry(file, "mcp_servers", entry).wasOk());
            expectEquals(getText(), block);
            expect(Config::setEntry(file, "mcp_servers", nullptr).wasOk());
            expectEquals(getText(), juce::String());

            // Only the lines of the tables of the entry are replaced, in place, and the rest of the file is kept as is
            auto const header = juce::String(R"(# The configuration of Codex
model = "gpt-5.5" # the model

[mcp_servers.github]
command = "/Users/me/Partiels/github-mcp" # not Partiels = the server
args = ["stdio"]
env = { TOKEN = "x" }

# The server of Partiels
)");
            auto const after = juce::String(R"(
# The profiles
[profiles.fast]
model = "gpt-5.5"
)");
            expect(write(header + R"([mcp_servers.Partiels]
command = "/old/Partiels"
args = ["--mcp-host"]

[mcp_servers.Partiels.env]
A = "1"
)" + after));
            expect(Config::setEntry(file, "mcp_servers", entry).wasOk());
            expectEquals(getText(), header + block + after);
            expect(Config::setEntry(file, "mcp_servers", nullptr).wasOk());
            expectEquals(getText(), header + after);
            expect(Config::setEntry(file, "mcp_servers", entry).wasOk());
            expectEquals(getText(), header + after + "\n" + block);
            // The file is not written if the entry is unchanged
            auto const modificationTime = juce::Time(2000, 0, 1, 0, 0);
            expect(file.setLastModificationTime(modificationTime));
            expect(Config::setEntry(file, "mcp_servers", entry).wasOk());
            expect(file.getLastModificationTime() == modificationTime);
            expect(Config::setEntry(file, "mcp_servers", nullptr).wasOk());
            expectEquals(getText(), header + after);

            // The line breaks of Windows are kept
            expect(file.replaceWithText("model = \"gpt-5.5\"\r\n", false, false, nullptr));
            expect(Config::setEntry(file, "mcp_servers", entry).wasOk());
            expectEquals(getText(), "model = \"gpt-5.5\"\r\n\r\n" + block.replace("\n", "\r\n"));
            expect(Config::setEntry(file, "mcp_servers", nullptr).wasOk());
            expectEquals(getText(), juce::String("model = \"gpt-5.5\"\r\n"));

            // The values are written in the inline form of TOML
            expect(file.deleteFile());
            auto const values = nlohmann::json::parse(R"({"command": "C:\\Tools \"x\"\\Partiels.exe", "args": ["--mcp-host", "a\tb"], "enabled": false, "timeout": 30, "env": {"my key": "1", "B": []}})");
            expect(Config::setEntry(file, "mcp_servers", values).wasOk());
            expectEquals(getText(), juce::String(R"([mcp_servers.Partiels]
args = ["--mcp-host", "a\tb"]
command = "C:\\Tools \"x\"\\Partiels.exe"
enabled = false
env = { B = [], "my key" = "1" }
timeout = 30
)"));

            // An entry defined in another form, or an inline table of the MCP servers, is never changed
            for(auto const& content : {juce::String("[mcp_servers]\nPartiels = { command = \"x\" }\n"), juce::String("mcp_servers.Partiels.command = \"x\"\n"), juce::String("[mcp_servers]\nPartiels.command = \"x\"\n"), juce::String("[mcp_servers.\"Partiels\"]\ncommand = \"x\"\n"), juce::String("[[mcp_servers.Partiels]]\ncommand = \"x\"\n"), juce::String("mcp_servers = { github = { command = \"g\" } }\n")})
            {
                expect(write(content));
                auto const result = Config::setEntry(file, "mcp_servers", entry);
                expect(result.failed() && result.getErrorMessage().contains("cannot be changed"), content);
                expectEquals(getText(), content);
            }
        }

        temporaryDirectory.getFile().deleteRecursively();
    }
};

static McpConfigTest mcpConfigTest;

ANALYSE_FILE_END
