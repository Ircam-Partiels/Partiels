#include "AnlApplicationNeuralyzerChatHistory.h"
#include "../Document/AnlDocumentExporter.h"
#include <AnlMermaidData.h>
#include <md4c.h>

ANALYSE_FILE_BEGIN

class Application::Neuralyzer::ChatHistory::TableView
: public juce::Component
, private juce::TableListBoxModel
{
public:
    explicit TableView(TableContent table)
    : mData(std::move(table))
    {
        addAndMakeVisible(mCopy);
        addAndMakeVisible(mExport);
        addAndMakeVisible(mSeparator);
        addAndMakeVisible(mTable);

        mCopy.onClick = [this]()
        {
            juce::SystemClipboard::copyTextToClipboard(mData.toCsv());
            Tooltip::showMessageBox(juce::translate("Table copied to clipboard"), *this, mCopy.getScreenBounds(), 2000);
        };

        mExport.onClick = [this]()
        {
            mFileChooser = std::make_unique<juce::FileChooser>(juce::translate("Export to file"), juce::File{}, "*.csv");
            using Flags = juce::FileBrowserComponent::FileChooserFlags;
            auto const fcFlags = Flags::saveMode | Flags::canSelectFiles | Flags::warnAboutOverwriting;
            mFileChooser->launchAsync(fcFlags, [=, this](juce::FileChooser const& fileChooser)
                                      {
                                          auto const results = fileChooser.getResults();
                                          if(results.isEmpty())
                                          {
                                              return;
                                          }
                                          results.getFirst().replaceWithText(mData.toCsv());
                                      });
        };

        mTable.setModel(this);
        mTable.setHeaderHeight(28);
        mTable.setRowHeight(22);
        mTable.setMultipleSelectionEnabled(false);
        static auto constexpr defaultColumnWidth = 80;
        using ColumnFlags = juce::TableHeaderComponent::ColumnPropertyFlags;
        auto& header = mTable.getHeader();
        auto const numColumns = mData.headers.size();
        for(auto column = 0_z; column < numColumns; ++column)
        {
            auto const title = !mData.headers.at(column).isEmpty() ? mData.headers.at(column) : juce::translate("Column IDX").replace("IDX", juce::String(column + 1));
            header.addColumn(title, static_cast<int>(column) + 1, defaultColumnWidth, 40, -1, ColumnFlags::visible | ColumnFlags::resizable);
        }

        mTable.updateContent();
        mTable.autoSizeAllColumns();
        auto fullWidth = mTable.getVerticalScrollBar().getWidth();
        for(auto column = 0_z; column < numColumns; ++column)
        {
            fullWidth += getColumnAutoSizeWidth(static_cast<int>(column) + 1);
        }
        fullWidth += 2;
        auto const fullHeight = mTable.getHeaderHeight() + getNumRows() * (mTable.getRowHeight() + 1) + 20 + 4;
        auto const* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        auto const maxWidth = display != nullptr ? static_cast<int>(display->userBounds.getWidth() / 2.0f) : 0;
        auto const maxHeight = display != nullptr ? static_cast<int>(display->userBounds.getHeight() / 2.0f) : 0;
        setSize(std::min(fullWidth, maxWidth), std::min(fullHeight, maxHeight));
    }

    ~TableView() override = default;

    // juce::Component
    void resized() override
    {
        auto bounds = getLocalBounds().reduced(1);
        auto bottom = bounds.removeFromBottom(20);
        mCopy.setBounds(bottom.removeFromLeft(48));
        bottom.removeFromLeft(1);
        mExport.setBounds(bottom.removeFromLeft(48));
        bounds.removeFromBottom(1);
        mSeparator.setBounds(bounds.removeFromBottom(1));
        mTable.setBounds(bounds);
    }

private:
    // juce::TableListBoxModel
    int getNumRows() override
    {
        return static_cast<int>(mData.rows.size());
    }

    void paintRowBackground(juce::Graphics& g, [[maybe_unused]] int rowNumber, [[maybe_unused]] int width, [[maybe_unused]] int height, bool rowIsSelected) override
    {
        auto const defaultColour = mTable.findColour(juce::ListBox::backgroundColourId);
        auto const textColour = mTable.findColour(juce::ListBox::textColourId);
        g.fillAll(rowIsSelected ? defaultColour.interpolatedWith(textColour, 0.25f) : defaultColour);
    }

    void paintCell(juce::Graphics& g, int row, int columnId, int width, int height, [[maybe_unused]] bool rowIsSelected) override
    {
        auto const columnIndex = static_cast<size_t>(std::max(0, columnId - 1));
        auto const rowIndex = static_cast<size_t>(std::max(0, row));
        if(rowIndex >= mData.rows.size() || columnIndex >= mData.rows.at(rowIndex).size())
        {
            return;
        }
        auto const text = mData.rows.at(rowIndex).at(columnIndex);
        g.setColour(findColour(juce::TextEditor::ColourIds::textColourId));
        g.drawText(text, 4, 0, width - 8, height, juce::Justification::centredLeft, true);
    }

    int getColumnAutoSizeWidth(int columnId) override
    {
        auto const columnIndex = static_cast<size_t>(std::max(0, columnId - 1));
        if(columnIndex >= mData.headers.size())
        {
            return 0;
        }
        juce::Font const font{juce::FontOptions()};
        auto const getColWidth = [&](std::vector<juce::String> const& row)
        {
            return (columnIndex >= row.size() ? 0 : juce::GlyphArrangement::getStringWidthInt(font, row.at(columnIndex))) + 12;
        };
        return std::accumulate(mData.rows.cbegin(), mData.rows.cend(), getColWidth(mData.headers), [&](auto width, auto const& row)
                               {
                                   return std::max(getColWidth(row), width);
                               });
    }

    TableContent mData;
    juce::TableListBox mTable;
    ColouredPanel mSeparator;
    juce::TextButton mCopy{juce::translate("Copy"), juce::translate("Copy to clipboard")};
    juce::TextButton mExport{juce::translate("Export"), juce::translate("Export to file")};
    std::unique_ptr<juce::FileChooser> mFileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TableView)
};

class Application::Neuralyzer::ChatHistory::GraphView
: public juce::Component
{
public:
    explicit GraphView(juce::String code)
    : mData(std::move(code))
    , mGraph(makeGraphOptions(mData))
    {
        addAndMakeVisible(mCopy);
        addAndMakeVisible(mExport);
        addAndMakeVisible(mSeparator);
        addAndMakeVisible(mGraph);

        mGraph.goToURL(mGraph.getResourceProviderRoot());

        mCopy.onClick = [this]()
        {
            juce::SystemClipboard::copyTextToClipboard(mData);
            Tooltip::showMessageBox(juce::translate("Graph copied to clipboard"), *this, mCopy.getScreenBounds(), 2000);
        };

        mExport.onClick = [this]()
        {
            juce::PopupMenu menu;
            menu.addItem(juce::translate("Export the code"), [=, this]()
                         {
                             exportCode();
                         });
            menu.addItem(juce::translate("Export the image"), [=, this]()
                         {
                             exportImage();
                         });
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(mExport));
        };
    }

    ~GraphView() override = default;

    // juce::Component
    void resized() override
    {
        auto bounds = getLocalBounds().reduced(1);
        auto bottom = bounds.removeFromBottom(20);
        mCopy.setBounds(bottom.removeFromLeft(48));
        bottom.removeFromLeft(1);
        mExport.setBounds(bottom.removeFromLeft(48));
        bounds.removeFromBottom(1);
        mSeparator.setBounds(bounds.removeFromBottom(1));
        mGraph.setBounds(bounds);
    }

private:
    using WebResource = juce::WebBrowserComponent::Resource;

    juce::WebBrowserComponent::Options makeGraphOptions(juce::String const& definition)
    {
        auto options = juce::WebBrowserComponent::Options{}
#if JUCE_WINDOWS
                           .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
                           .withWinWebView2Options(juce::WebBrowserComponent::Options::WinWebView2{}.withUserDataFolder(juce::File::getSpecialLocation(juce::File::SpecialLocationType::tempDirectory)))
#endif
                           .withNativeIntegrationEnabled()
                           .withInitialisationData("mermaid", definition)
                           .withResourceProvider(&GraphView::getResource)
                           .withEventListener("graphSize", [this](juce::var const& payload)
                                              {
                                                  static auto constexpr minSize = 120;
                                                  static auto constexpr maxSize = 480;
                                                  mIdealWidth = static_cast<int>(payload.getProperty("width", 0));
                                                  mIdealHeight = static_cast<int>(payload.getProperty("height", 0));
                                                  auto const maxRatio = static_cast<double>(std::max(std::max(mIdealWidth, mIdealHeight), maxSize)) / static_cast<double>(maxSize);
                                                  auto const width = std::max(static_cast<int>(static_cast<double>(mIdealWidth) / maxRatio), minSize);
                                                  auto const height = std::max(static_cast<int>(static_cast<double>(mIdealHeight) / maxRatio), minSize);
                                                  setSize(width, height);
                                              })
                           .withEventListener("graphPng", [this](juce::var const& payload)
                                              {
                                                  struct MessageBox
                                                  {
                                                      MessageBox(juce::Component& ac, juce::Rectangle<int> const& b)
                                                      : associatedComponent(ac)
                                                      , bounds(b)
                                                      {
                                                      }

                                                      ~MessageBox()
                                                      {
                                                          Tooltip::showMessageBox(succeeded ? juce::translate("Export as PNG succeeded!") : juce::translate("Export as PNG failed!"), associatedComponent, bounds, 2000);
                                                      }

                                                      juce::Component& associatedComponent;
                                                      juce::Rectangle<int> bounds;
                                                      bool succeeded = false;
                                                  };

                                                  MessageBox scopedBox(*this, mExport.getScreenBounds());
                                                  auto const file = mExportImage;
                                                  if(file == juce::File())
                                                  {
                                                      return;
                                                  }
                                                  mExportImage = juce::File{};
                                                  auto const data = payload.getProperty("data", juce::String{}).toString();
                                                  if(data.isEmpty())
                                                  {
                                                      return;
                                                  }
                                                  juce::MemoryOutputStream stream;
                                                  scopedBox.succeeded = juce::Base64::convertFromBase64(stream, data) && file.replaceWithData(stream.getData(), stream.getDataSize());
                                              });
        return options;
    }

    static std::optional<WebResource> getResource(juce::String const& path)
    {
        static auto const toBytes = [](const char* data, int size)
        {
            auto* begin = reinterpret_cast<const std::byte*>(data);
            return std::vector<std::byte>{begin, begin + size};
        };
        if(path == "/" || path == "/index.html")
        {
            return WebResource{toBytes(AnlMermaidData::index_html, AnlMermaidData::index_htmlSize), "text/html"};
        }
        if(path == "/mermaid.min.js")
        {
            return WebResource{toBytes(AnlMermaidData::mermaid_min_js, AnlMermaidData::mermaid_min_jsSize), "text/javascript"};
        }
        return std::nullopt;
    }

    void exportCode()
    {
        mFileChooser = std::make_unique<juce::FileChooser>(juce::translate("Export to file"), juce::File{}, "*.mmd");
        using Flags = juce::FileBrowserComponent::FileChooserFlags;
        auto const fcFlags = Flags::saveMode | Flags::canSelectFiles | Flags::warnAboutOverwriting;
        mFileChooser->launchAsync(fcFlags, [=, this](juce::FileChooser const& fileChooser)
                                  {
                                      auto const results = fileChooser.getResults();
                                      if(results.isEmpty())
                                      {
                                          return;
                                      }
                                      results.getFirst().replaceWithText(mData);
                                  });
    }

    void exportImage()
    {
        mFileChooser = std::make_unique<juce::FileChooser>(juce::translate("Export to file"), juce::File{}, "*.png");
        using Flags = juce::FileBrowserComponent::FileChooserFlags;
        auto const fcFlags = Flags::saveMode | Flags::canSelectFiles | Flags::warnAboutOverwriting;
        mFileChooser->launchAsync(fcFlags, [=, this](juce::FileChooser const& fileChooser)
                                  {
                                      auto const results = fileChooser.getResults();
                                      if(results.isEmpty())
                                      {
                                          return;
                                      }
                                      mExportImage = results.getFirst();
                                      auto const width = mIdealWidth > 0 ? mIdealWidth : getWidth();
                                      auto const height = mIdealHeight > 0 ? mIdealHeight : getHeight();
                                      mGraph.evaluateJavascript("requestPng(" + juce::String(width) + ", " + juce::String(height) + "); 0");
                                  });
    }

    juce::String mData;
    int mIdealWidth = 0;
    int mIdealHeight = 0;
    juce::WebBrowserComponent mGraph;
    ColouredPanel mSeparator;
    juce::TextButton mCopy{juce::translate("Copy"), juce::translate("Copy to clipboard")};
    juce::TextButton mExport{juce::translate("Export"), juce::translate("Export to file")};
    std::unique_ptr<juce::FileChooser> mFileChooser;
    juce::File mExportImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GraphView)
};

struct Application::Neuralyzer::ChatHistory::ParseState
{
    struct ListState
    {
        bool ordered = false;
        int index = 1;
    };

    ChatHistory& editor;
    std::vector<std::pair<TextRange, juce::URL>>& links = editor.mLinks;
    std::vector<std::pair<TextRange, TableContent>>& tables = editor.mTables;
    std::vector<std::pair<TextRange, juce::String>>& graphs = editor.mGraphs;
    juce::Font const baseFont = editor.getFont();
    juce::Colour const textColour = editor.findColour(juce::TextEditor::ColourIds::textColourId);
    juce::Colour const backgroundColour = editor.findColour(juce::TextEditor::ColourIds::backgroundColourId);
    std::vector<ListState> listStack = {};
    int listItemDepth = 0;
    int headingLevel = 0;
    int emphasisDepth = 0;
    int strongDepth = 0;
    bool isCode = false;
    bool atLineStart = true;
    bool isInTable = false;
    bool isInTableHead = false;
    bool isInTableCell = false;
    int currentTableRow = -1;
    int currentTableColumn = -1;
    bool isLink = false;
    bool isGraph = false;
    int quoteDepth = 0;

    juce::Font getCurrentFont() const
    {
        auto font = baseFont;
        if(headingLevel > 0)
        {
            auto const size = std::max(14.0f, 22.0f - static_cast<float>(headingLevel - 1) * 2.0f);
            font = juce::Font(juce::FontOptions(size)).boldened();
        }
        font.setBold(strongDepth > 0);
        font.setItalic(emphasisDepth > 0);
        font.setUnderline(isLink || isGraph);
        if(isCode)
        {
            font = juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), font.getHeight() * 0.84f, juce::Font::FontStyleFlags::plain));
        }
        return font;
    }

    void insertText(juce::String const& text)
    {
        if(text.isEmpty())
        {
            return;
        }
        if(isInTable && !tables.empty())
        {
            auto& table = tables.back().second;
            if(!isInTableCell || currentTableColumn < 0)
            {
                return;
            }

            auto const column = static_cast<size_t>(currentTableColumn);
            if(isInTableHead)
            {
                if(column >= table.headers.size())
                {
                    table.headers.resize(column + 1);
                }
                table.headers[column] += text;
            }
            else if(currentTableRow >= 0)
            {
                auto const row = static_cast<size_t>(currentTableRow);
                if(row >= table.rows.size())
                {
                    table.rows.resize(row + 1);
                }
                if(column >= table.rows[row].size())
                {
                    table.rows[row].resize(column + 1);
                }
                table.rows[row][column] += text;
            }
            atLineStart = text.endsWithChar('\n');
        }
        else if(isGraph && !graphs.empty())
        {
            graphs.back().second += text;
        }
        else
        {
            auto const colour = ((isLink || isInTable || isGraph) ? juce::Colours::blue : textColour).interpolatedWith(backgroundColour, quoteDepth > 0 ? 0.65f : 0.0f);
            editor.setColour(juce::TextEditor::ColourIds::textColourId, colour);
            editor.setFont(getCurrentFont());
            editor.insertTextAtCaret(text);
            atLineStart = text.endsWithChar('\n');
            editor.setColour(juce::TextEditor::ColourIds::textColourId, textColour);
        }
    }

    void insertLineBreak()
    {
        if(!atLineStart)
        {
            insertText("\n");
        }
    }

    static int onEnterBlock(MD_BLOCKTYPE type, void* detail, void* userdata)
    {
        auto& state = *static_cast<ParseState*>(userdata);
        switch(type)
        {
            case MD_BLOCK_UL:
            {
                state.listStack.push_back({false, 1});
                state.insertLineBreak();
                break;
            }
            case MD_BLOCK_OL:
            {
                auto const* orderedDetail = static_cast<MD_BLOCK_OL_DETAIL const*>(detail);
                state.listStack.push_back({true, orderedDetail != nullptr ? static_cast<int>(orderedDetail->start) : 1});
                state.insertLineBreak();
                break;
            }
            case MD_BLOCK_LI:
            {
                ++state.listItemDepth;
                state.insertLineBreak();
                auto const nesting = std::max(0, static_cast<int>(state.listStack.size()) - 1);
                state.insertText(juce::String::repeatedString("  ", nesting));
                if(!state.listStack.empty())
                {
                    auto& list = state.listStack.back();
                    state.insertText(list.ordered ? (juce::String(list.index++) + ". ") : juce::String(juce::CharPointer_UTF8("\xe2\x80\xa2 "))); // 1. or •
                }
                auto const* listItemDetail = static_cast<MD_BLOCK_LI_DETAIL const*>(detail);
                if(listItemDetail != nullptr && listItemDetail->is_task)
                {
                    state.insertText(listItemDetail->task_mark == ' ' ? juce::String(juce::CharPointer_UTF8("\xe2\x98\x90 ")) : juce::String(juce::CharPointer_UTF8("\xe2\x98\x91 "))); // ☐ or ☑
                }
                break;
            }
            case MD_BLOCK_H:
            {
                state.insertLineBreak();
                auto const* headingDetail = static_cast<MD_BLOCK_H_DETAIL const*>(detail);
                state.headingLevel = headingDetail != nullptr ? static_cast<int>(headingDetail->level) : 1;
                break;
            }
            case MD_BLOCK_P:
            {
                if(state.listItemDepth == 0)
                {
                    state.insertLineBreak();
                }
                break;
            }
            case MD_BLOCK_CODE:
            {
                state.insertLineBreak();
                state.isCode = true;
                if(auto const* codeDetail = static_cast<MD_BLOCK_CODE_DETAIL const*>(detail))
                {
                    auto const language = juce::String(codeDetail->lang.text, codeDetail->lang.size);
                    state.isGraph = (language == "mermaid");
                    if(state.isGraph)
                    {
                        state.graphs.emplace_back(TextRange{}, juce::String{});
                    }
                }
                break;
            }
            case MD_BLOCK_TABLE:
            {
                if(auto const* tableDetail = static_cast<MD_BLOCK_TABLE_DETAIL const*>(detail))
                {
                    state.isInTable = true;
                    state.isInTableHead = false;
                    state.isInTableCell = false;
                    state.currentTableRow = -1;
                    state.currentTableColumn = -1;
                    state.tables.emplace_back(TextRange{}, TableContent{});
                    auto& table = state.tables.back().second;
                    table.headers.resize(static_cast<size_t>(tableDetail->col_count));
                    table.rows.resize(static_cast<size_t>(tableDetail->body_row_count));
                    for(auto& row : table.rows)
                    {
                        row.resize(static_cast<size_t>(tableDetail->col_count));
                    }
                }
                break;
            }
            case MD_BLOCK_THEAD:
            {
                state.isInTableHead = true;
                state.currentTableRow = -1;
                state.currentTableColumn = -1;
                break;
            }
            case MD_BLOCK_TBODY:
            {
                state.isInTableHead = false;
                state.currentTableRow = -1;
                state.currentTableColumn = -1;
                break;
            }
            case MD_BLOCK_TR:
            {
                if(!state.isInTableHead)
                {
                    ++state.currentTableRow;
                }
                state.currentTableColumn = -1;
                break;
            }
            case MD_BLOCK_TH:
            case MD_BLOCK_TD:
            {
                ++state.currentTableColumn;
                state.isInTableCell = true;
                break;
            }
            case MD_BLOCK_BLANK:
            {
                if(auto const* blankDetail = static_cast<MD_BLOCK_BLANK_DETAIL const*>(detail))
                {
                    // The blank lines can be reported before leaving the block whose line is not ended yet (e.g. a list item)
                    state.insertLineBreak();
                    auto count = blankDetail->line_count;
                    while(count-- > 0)
                    {
                        state.insertText("\n");
                    }
                }
                break;
            }
            case MD_BLOCK_QUOTE:
            {
                ++state.quoteDepth;
                break;
            }
            case MD_BLOCK_HR:
            {
                state.insertLineBreak();
                state.insertText(juce::String::repeatedString(juce::CharPointer_UTF8("\xe2\x94\x80"), 24)); // ─
                state.insertLineBreak();
                break;
            }
            case MD_BLOCK_DOC:
            case MD_BLOCK_HTML:
            case MD_BLOCK_FOOTNOTE_DEF_SECTION:
            case MD_BLOCK_FOOTNOTE_DEF:
            case MD_BLOCK_ADMONITION:
                break;
        }
        return 0;
    }

    static int onLeaveBlock(MD_BLOCKTYPE type, void*, void* userdata)
    {
        auto& state = *static_cast<ParseState*>(userdata);
        switch(type)
        {
            case MD_BLOCK_UL:
            case MD_BLOCK_OL:
            {
                if(!state.listStack.empty())
                {
                    state.listStack.pop_back();
                }
                state.insertLineBreak();
                break;
            }
            case MD_BLOCK_LI:
            {
                state.listItemDepth = std::max(0, state.listItemDepth - 1);
                state.insertLineBreak();
                break;
            }
            case MD_BLOCK_P:
            {
                if(state.listItemDepth == 0)
                {
                    state.insertLineBreak();
                }
                break;
            }
            case MD_BLOCK_H:
            {
                state.headingLevel = 0;
                state.insertLineBreak();
                break;
            }
            case MD_BLOCK_CODE:
            {
                state.isCode = false;
                if(state.isGraph && !state.graphs.empty())
                {
                    state.isGraph = false;

                    auto& graph = state.graphs.back();
                    auto const start = state.editor.getCaretPosition();
                    state.isLink = true;
                    state.insertText(juce::translate("Graph TINDEX").replace("TINDEX", juce::String(state.graphs.size())));
                    state.isLink = false;
                    state.insertText(" ");
                    state.insertText(juce::String(juce::CharPointer_UTF8("\xf0\x9f\x94\x8d "))); // 🔍
                    auto const end = state.editor.getCaretPosition();
                    state.insertLineBreak();
                    graph.first = {start, end};
                }
                state.insertLineBreak();
                break;
            }
            case MD_BLOCK_TABLE:
            {
                if(state.isInTable && !state.tables.empty())
                {
                    state.isInTable = false;
                    state.isInTableHead = false;
                    state.isInTableCell = false;
                    state.currentTableRow = -1;
                    state.currentTableColumn = -1;

                    auto& table = state.tables.back();
                    auto const start = state.editor.getCaretPosition();
                    state.isLink = true;
                    state.insertText(juce::translate("Table TINDEX").replace("TINDEX", juce::String(state.tables.size())));
                    state.isLink = false;
                    state.insertText(" ");
                    state.insertText(juce::String(juce::CharPointer_UTF8("\xf0\x9f\x94\x8d "))); // 🔍
                    auto const end = state.editor.getCaretPosition();
                    state.insertLineBreak();
                    table.first = {start, end};
                }
                break;
            }
            case MD_BLOCK_THEAD:
            {
                state.isInTableHead = false;
                break;
            }
            case MD_BLOCK_TBODY:
            {
                state.currentTableRow = -1;
                break;
            }
            case MD_BLOCK_TR:
            {
                state.currentTableColumn = -1;
                break;
            }
            case MD_BLOCK_TH:
            case MD_BLOCK_TD:
            {
                state.isInTableCell = false;
                break;
            }
            case MD_BLOCK_QUOTE:
            {
                state.quoteDepth = std::max(0, state.quoteDepth - 1);
                break;
            }
            case MD_BLOCK_DOC:
            case MD_BLOCK_HR:
            case MD_BLOCK_HTML:
            case MD_BLOCK_FOOTNOTE_DEF_SECTION:
            case MD_BLOCK_FOOTNOTE_DEF:
            case MD_BLOCK_ADMONITION:
            case MD_BLOCK_BLANK:
                break;
        }
        return 0;
    }

    static int onEnterSpan(MD_SPANTYPE type, void* detail, void* userdata)
    {
        auto& state = *static_cast<ParseState*>(userdata);
        switch(type)
        {
            case MD_SPAN_EM:
            {
                ++state.emphasisDepth;
                break;
            }
            case MD_SPAN_STRONG:
            {
                ++state.strongDepth;
                break;
            }
            case MD_SPAN_CODE:
            {
                state.isCode = true;
                break;
            }
            case MD_SPAN_A:
            {
                if(auto* link = static_cast<MD_SPAN_A_DETAIL const*>(detail))
                {
                    state.isLink = true;
                    auto const start = state.editor.getCaretPosition();
                    auto text = juce::String::fromUTF8(link->href.text, static_cast<int>(link->href.size));
                    auto const fileRef = juce::StringRef("file://");
                    auto const fileIndex = text.indexOf(fileRef);
                    if(fileIndex >= 0)
                    {
                        text = text.replaceSection(0, fileIndex + fileRef.length(), fileRef);
                        text = text.upToLastOccurrenceOf(">", false, true);
                    }
                    state.links.push_back(std::make_pair(juce::Range<int>{start, start}, juce::URL(text)));
                }
                break;
            }
            case MD_SPAN_WIKILINK:
            case MD_SPAN_IMG:
            case MD_SPAN_DEL:
            case MD_SPAN_LATEXMATH:
            case MD_SPAN_LATEXMATH_DISPLAY:
            case MD_SPAN_U:
            case MD_SPAN_SPOILER:
            case MD_SPAN_SUPERSCRIPT:
            case MD_SPAN_SUBSCRIPT:
            case MD_SPAN_FOOTNOTE_REF:
            case MD_SPAN_MARK:
            case MD_SPAN_INS:
                break;
        }
        return 0;
    }

    static int onLeaveSpan(MD_SPANTYPE type, void*, void* userdata)
    {
        auto& state = *static_cast<ParseState*>(userdata);
        switch(type)
        {
            case MD_SPAN_EM:
            {
                state.emphasisDepth = std::max(0, state.emphasisDepth - 1);
                break;
            }
            case MD_SPAN_STRONG:
            {
                state.strongDepth = std::max(0, state.strongDepth - 1);
                break;
            }
            case MD_SPAN_CODE:
            {
                state.isCode = false;
                break;
            }
            case MD_SPAN_A:
            {
                if(!state.links.empty() && state.isLink)
                {
                    state.links.back().first.setEnd(state.editor.getCaretPosition());
                    state.isLink = false;
                }
                break;
            }
            case MD_SPAN_WIKILINK:
            case MD_SPAN_IMG:
            case MD_SPAN_DEL:
            case MD_SPAN_LATEXMATH:
            case MD_SPAN_LATEXMATH_DISPLAY:
            case MD_SPAN_U:
            case MD_SPAN_SPOILER:
            case MD_SPAN_SUPERSCRIPT:
            case MD_SPAN_SUBSCRIPT:
            case MD_SPAN_FOOTNOTE_REF:
            case MD_SPAN_MARK:
            case MD_SPAN_INS:
                break;
        }
        return 0;
    }

    static int onText(MD_TEXTTYPE type, MD_CHAR const* text, MD_SIZE size, void* userdata)
    {
        auto& state = *static_cast<ParseState*>(userdata);
        switch(type)
        {
            case MD_TEXT_BR:
            case MD_TEXT_SOFTBR:
            {
                state.insertText("\n");
                break;
            }
            case MD_TEXT_NULLCHAR:
            {
                state.insertText(juce::String(juce::CharPointer_UTF8("\xef\xbf\xbd"))); // �
                break;
            }
            case MD_TEXT_NORMAL:
            case MD_TEXT_ENTITY:
            case MD_TEXT_CODE:
            case MD_TEXT_HTML:
            case MD_TEXT_LATEXMATH:
            {
                state.insertText(juce::String::fromUTF8(text, static_cast<int>(size)));
                break;
            }
        }
        return 0;
    }
};

juce::String Application::Neuralyzer::ChatHistory::TableContent::toCsv() const
{
    // The fields containing a separator, a quote or a line break are quoted (RFC 4180)
    auto const escape = [](juce::String const& field)
    {
        return field.containsAnyOf(",\"\r\n") ? field.replace("\"", "\"\"").quoted() : field;
    };
    auto const toString = [&](std::vector<juce::String> const& row)
    {
        juce::StringArray array;
        array.ensureStorageAllocated(static_cast<int>(row.size()));
        for(auto const& column : row)
        {
            array.add(escape(column));
        }
        return array.joinIntoString(",");
    };
    juce::StringArray content;
    if(std::any_of(headers.cbegin(), headers.cend(), [](auto const& header)
                   {
                       return header.isNotEmpty();
                   }))
    {
        content.add(toString(headers));
    }
    for(auto const& row : rows)
    {
        content.add(toString(row));
    }
    return content.joinIntoString("\n");
}

Application::Neuralyzer::ChatHistory::ChatHistory()
{
    setReadOnly(true);
    setMultiLine(true);
    setScrollbarsShown(true);
    setCaretVisible(true);
}

void Application::Neuralyzer::ChatHistory::mouseMove(juce::MouseEvent const& event)
{
    auto const textIndex = getTextIndexAt(event.x, event.y);
    auto const containIndex = [&](auto const& pair)
    {
        return pair.first.contains(textIndex);
    };
    if(std::any_of(mLinks.cbegin(), mLinks.cend(), containIndex) || std::any_of(mTables.cbegin(), mTables.cend(), containIndex) || std::any_of(mGraphs.cbegin(), mGraphs.cend(), containIndex))
    {
        setMouseCursor(juce::MouseCursor(juce::MouseCursor::StandardCursorType::PointingHandCursor));
    }
    else
    {
        setMouseCursor(juce::MouseCursor(juce::MouseCursor::StandardCursorType::IBeamCursor));
        juce::TextEditor::mouseMove(event);
    }
}

// Only the files in the export formats can be opened directly from a link written by the model, the other files are
// revealed to the user to prevent opening scripts or executables
static bool canOpenFile(juce::File const& file)
{
    static auto const wildcards = []()
    {
        juce::StringArray formats;
        for(auto const format : magic_enum::enum_values<Document::Exporter::Options::Format>())
        {
            Document::Exporter::Options options;
            options.format = format;
            formats.add(options.getFormatWilcard());
        }
        return formats.joinIntoString(";");
    }();
    return juce::WildcardFileFilter(wildcards, {}, {}).isFileSuitable(file);
}

void Application::Neuralyzer::ChatHistory::mouseDown(juce::MouseEvent const& event)
{
    // The popup menu doesn't open the links, the tables or the graphs
    if(event.mods.isPopupMenu())
    {
        juce::TextEditor::mouseDown(event);
        return;
    }
    auto const textIndex = getTextIndexAt(event.x, event.y);
    auto const containIndex = [&](auto const& pair)
    {
        return pair.first.contains(textIndex);
    };
    auto const linkIt = std::find_if(mLinks.cbegin(), mLinks.cend(), containIndex);
    auto const tableIt = std::find_if(mTables.cbegin(), mTables.cend(), containIndex);
    auto const graphIt = std::find_if(mGraphs.cbegin(), mGraphs.cend(), containIndex);
    if(linkIt != mLinks.cend())
    {
        if(linkIt->second.isLocalFile())
        {
            auto const file = linkIt->second.getLocalFile();
            if(file.existsAsFile())
            {
                if(canOpenFile(file))
                {
                    file.startAsProcess();
                }
                else
                {
                    file.revealToUser();
                }
            }
            else
            {
                auto const options = juce::MessageBoxOptions()
                                         .withIconType(juce::AlertWindow::WarningIcon)
                                         .withTitle(juce::translate("The file doesn't exist!"))
                                         .withMessage(juce::translate("The file FLPATH doesn't exist.").replace("FLPATH", file.getFullPathName()))
                                         .withButton(juce::translate("Ok"), 0);
                juce::AlertWindow::showAsync(options, nullptr);
            }
        }
        else if(auto const scheme = linkIt->second.getScheme(); scheme.equalsIgnoreCase("http") || scheme.equalsIgnoreCase("https"))
        {
            linkIt->second.launchInDefaultBrowser();
        }
    }
    else if(tableIt != mTables.cend())
    {
        auto const bounds = localAreaToGlobal(getTextBounds(tableIt->first).getBounds());
        Tooltip::showCallOutBox(std::make_unique<TableView>(tableIt->second), *this, bounds);
    }
    else if(graphIt != mGraphs.cend())
    {
        auto const bounds = localAreaToGlobal(getTextBounds(graphIt->first).getBounds());
        Tooltip::showCallOutBox(std::make_unique<GraphView>(graphIt->second), *this, bounds);
    }
    juce::TextEditor::mouseDown(event);
}

void Application::Neuralyzer::ChatHistory::addPopupMenuItems(juce::PopupMenu& menu, [[maybe_unused]] juce::MouseEvent const* mouseClickEvent)
{
    menu.addItem(juce::StandardApplicationCommandIDs::copy, juce::translate("Copy"), !getHighlightedRegion().isEmpty());
    menu.addItem(juce::StandardApplicationCommandIDs::selectAll, juce::translate("Select All"));
    if(onShowPopupMenu != nullptr)
    {
        onShowPopupMenu(menu);
    }
}

// Inserts an empty line before the tables that directly follow a line of text: md4c only recognizes a table if its
// header row starts a new block, whereas the models often write a table right after a line of text (as GitHub allows)
static juce::String separateTables(juce::String const& markdown)
{
    auto const isDelimiterRow = [](juce::String const& line)
    {
        auto const trimmed = line.trim();
        return trimmed.containsChar('|') && trimmed.containsChar('-') && trimmed.containsOnly("|-: \t");
    };

    juce::StringArray lines;
    lines.addLines(markdown);
    juce::StringArray result;
    auto isInCodeBlock = false;
    for(auto i = 0; i < lines.size(); ++i)
    {
        auto const trimmed = lines[i].trimStart();
        if(trimmed.startsWith("```") || trimmed.startsWith("~~~"))
        {
            isInCodeBlock = !isInCodeBlock;
        }
        else if(!isInCodeBlock && i > 0 && i + 1 < lines.size() && trimmed.containsChar('|') && !isDelimiterRow(lines[i]) && isDelimiterRow(lines[i + 1]) && lines[i - 1].trim().isNotEmpty())
        {
            result.add({});
        }
        result.add(lines[i]);
    }
    return result.joinIntoString("\n");
}

void Application::Neuralyzer::ChatHistory::resized()
{
    auto const& children = getChildren();
    auto const it = std::find_if(children.begin(), children.end(), [](auto const* child)
                                 {
                                     return dynamic_cast<juce::Viewport const*>(child) != nullptr;
                                 });
    auto* viewport = it != children.end() ? dynamic_cast<juce::Viewport*>(*it) : nullptr;
    // The end of the history remains visible when the text is wrapped differently
    auto const wasAtEnd = viewport != nullptr && (viewport->getViewHeight() <= 0 || viewport->getViewArea().getBottom() >= viewport->getViewedComponent()->getHeight());
    juce::TextEditor::resized();
    if(wasAtEnd)
    {
        viewport->setViewPosition(0, std::max(viewport->getViewedComponent()->getHeight() - viewport->getViewHeight(), 0));
    }
}

void Application::Neuralyzer::ChatHistory::setHistory(History const& history)
{
    auto const messageColour = getLookAndFeel().findColour(juce::TextEditor::ColourIds::textColourId);
    auto const backgroundColour = getLookAndFeel().findColour(juce::TextEditor::ColourIds::backgroundColourId);
    // Parsing and inserting the messages is slow, so the text is only updated if necessary
    if(history == mHistory && messageColour == mMessageColour && backgroundColour == mBackgroundColour)
    {
        return;
    }
    mHistory = history;
    mMessageColour = messageColour;
    mBackgroundColour = backgroundColour;
    auto const userName = juce::String(juce::CharPointer_UTF8("\xf0\x9f\x91\xa4 ")) + juce::translate("User"); // 👤
    auto const userColour = messageColour;
    auto const assistantName = juce::String(juce::CharPointer_UTF8("\xf0\x9f\xa4\x96 ")) + juce::translate("Agent"); // 🤖
    auto const assistantColour = messageColour;
    auto const errorName = juce::String(juce::CharPointer_UTF8("\xe2\x9a\xa0\xef\xb8\x8f ")) + juce::translate("Error"); // ⚠️
    auto const errorColour = juce::Colours::red;
    auto const font = juce::Font(juce::FontOptions(14.0f));

    mTables.clear();
    mLinks.clear();
    mGraphs.clear();
    auto const addText = [&](auto const& role, auto const& request, auto const& colour)
    {
        setColour(juce::TextEditor::ColourIds::textColourId, colour);
        setFont(font.boldened());
        insertTextAtCaret(role + ":\n");
        setColour(juce::TextEditor::ColourIds::textColourId, messageColour);
        setFont(font);
        auto state = ParseState{*this};

        MD_PARSER parser{};
        parser.abi_version = 0;
        parser.flags = MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_HARD_SOFT_BREAKS | MD_FLAG_PRESERVEBLANKLINES;
        parser.enter_block = &ParseState::onEnterBlock;
        parser.leave_block = &ParseState::onLeaveBlock;
        parser.enter_span = &ParseState::onEnterSpan;
        parser.leave_span = &ParseState::onLeaveSpan;
        parser.text = &ParseState::onText;

        // The string must outlive the parsing since md4c reads its UTF-8 buffer
        auto const markdown = separateTables(request);
        auto const utf8 = markdown.toUTF8();
        [[maybe_unused]] auto const result = md_parse(utf8.getAddress(), static_cast<MD_SIZE>(std::strlen(utf8.getAddress())), &parser, &state);
        MiscWeakAssert(result == 0);

        insertTextAtCaret("\n");
    };

    clear();
    for(auto const& [role, request] : history)
    {
        switch(role)
        {
            case MessageType::user:
            {
                addText(userName, request, userColour);
                break;
            }
            case MessageType::assistant:
            {
                addText(assistantName, request, assistantColour);
                break;
            }
            case MessageType::warning:
            {
                addText(errorName, request, errorColour);
                break;
            }
            case MessageType::system:
            case MessageType::tool:
                break;
        }
    }
    scrollDown();
}

class ChatHistoryTest
: public juce::UnitTest
{
public:
    ChatHistoryTest()
    : juce::UnitTest("Neuralyzer Chat History", "Application")
    {
    }

    ~ChatHistoryTest() override = default;

    void runTest() override
    {
        // Counts the tables recognized by md4c with the flags of the chat history
        auto const countTables = [](juce::String const& markdown)
        {
            MD_PARSER parser{};
            parser.abi_version = 0;
            parser.flags = MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_HARD_SOFT_BREAKS | MD_FLAG_PRESERVEBLANKLINES;
            parser.enter_block = [](MD_BLOCKTYPE type, void*, void* userdata)
            {
                if(type == MD_BLOCK_TABLE)
                {
                    ++(*static_cast<int*>(userdata));
                }
                return 0;
            };
            parser.leave_block = [](MD_BLOCKTYPE, void*, void*)
            {
                return 0;
            };
            parser.enter_span = [](MD_SPANTYPE, void*, void*)
            {
                return 0;
            };
            parser.leave_span = [](MD_SPANTYPE, void*, void*)
            {
                return 0;
            };
            parser.text = [](MD_TEXTTYPE, MD_CHAR const*, MD_SIZE, void*)
            {
                return 0;
            };
            auto count = 0;
            auto const utf8 = markdown.toUTF8();
            md_parse(utf8.getAddress(), static_cast<MD_SIZE>(std::strlen(utf8.getAddress())), &parser, &count);
            return count;
        };

        beginTest("Table After Text");
        {
            auto const markdown = juce::String("**Group 2** (top, 4 tracks):\n| Track | Type |\n|---|---|\n| Crepe | value |\n\n**Group 3** (bottom, 1 track):\n| Track | Type |\n|---|---|\n| Waveform | value |");
            expectEquals(countTables(markdown), 0);
            expectEquals(countTables(separateTables(markdown)), 2);
        }

        beginTest("Table Already Separated");
        {
            auto const markdown = juce::String("Text\n\n| Track | Type |\n|---|---|\n| Crepe | value |");
            expectEquals(separateTables(markdown), markdown);
            expectEquals(countTables(markdown), 1);
        }

        beginTest("Code Block");
        {
            auto const markdown = juce::String("```\nText\n| Track | Type |\n|---|---|\n```");
            expectEquals(separateTables(markdown), markdown);
            expectEquals(countTables(separateTables(markdown)), 0);
        }

        beginTest("Text Without Table");
        {
            // A setext heading underline is not a delimiter row
            auto const markdown = juce::String("Text\nA | B\n---");
            expectEquals(separateTables(markdown), markdown);
        }

        beginTest("Blank Lines");
        {
            // md4c reports the blank lines that follow a list item before leaving it
            Application::Neuralyzer::ChatHistory history;
            history.setHistory({{Application::Neuralyzer::MessageType::assistant, "Text\n\n- A\n\n- B\n\nText"}});
            auto const bullet = juce::String(juce::CharPointer_UTF8("\xe2\x80\xa2 ")); // •
            expectEquals(history.getText().fromFirstOccurrenceOf(":\n", false, false), "Text\n\n" + bullet + "A\n\n" + bullet + "B\n\nText\n\n");
        }

        beginTest("Scroll Position");
        {
            Application::Neuralyzer::ChatHistory history;
            Application::Neuralyzer::History const messages{{Application::Neuralyzer::MessageType::assistant, juce::String::repeatedString("A text that is long enough to be wrapped on several lines\n\n", 40)}};
            history.setHistory(messages);
            auto* viewport = TestSnapshot::findViewport(history);
            expect(viewport != nullptr);
            if(viewport != nullptr)
            {
                auto const isAtEnd = [&]()
                {
                    return viewport->getViewPositionY() > 0 && viewport->getViewArea().getBottom() >= viewport->getViewedComponent()->getHeight();
                };
                for(auto const& size : std::vector<juce::Point<int>>{{400, 300}, {200, 300}, {500, 200}})
                {
                    history.setSize(size.x, size.y);
                    expect(isAtEnd());
                }
                // The same history doesn't change the position but a new message does
                viewport->setViewPosition(0, 0);
                history.setHistory(messages);
                expectEquals(viewport->getViewPositionY(), 0);
                auto newMessages = messages;
                newMessages.emplace_back(Application::Neuralyzer::MessageType::user, "New message");
                history.setHistory(newMessages);
                expect(history.getText().contains("New message"));
                expect(viewport->getViewPositionY() > 0);
            }
        }

        beginTest("Horizontal Rule");
        {
            Application::Neuralyzer::ChatHistory history;
            history.setHistory({{Application::Neuralyzer::MessageType::assistant, "Text\n\n---\nText\n***"}});
            auto const rule = juce::String::repeatedString(juce::CharPointer_UTF8("\xe2\x94\x80"), 24); // ─
            expectEquals(history.getText().fromFirstOccurrenceOf(":\n", false, false), "Text\n\n" + rule + "\nText\n" + rule + "\n\n");
        }
    }
};

static ChatHistoryTest chatHistoryTest;

ANALYSE_FILE_END
