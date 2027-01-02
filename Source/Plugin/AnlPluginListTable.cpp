#include "AnlPluginListTable.h"
#include "AnlPluginTools.h"
#include <AnlIconsData.h>
#include <AnlResourceData.h>

ANALYSE_FILE_BEGIN

// The main plugins of Partiels in the order in which they are displayed at the top of the list
static std::array<std::pair<char const*, char const*>, 4> constexpr mainPlugins{{{"partiels-vamp-plugins:partielswaveform", "peaks"},
                                                                                 {"partiels-vamp-plugins:partielsspectrogram", "energies"},
                                                                                 {"partiels-vamp-plugins:partielsnewtrack", "markers"},
                                                                                 {"partiels-vamp-plugins:partielsnewtrack", "points"}}};

static bool isIrcamPlugin(juce::String const& maker)
{
    return maker.containsIgnoreCase("ircam");
}

// The main plugins of Partiels are displayed first, followed by the plugins of Ircam and then by the other plugins
static size_t getPluginRank(Plugin::Key const& key, juce::String const& maker)
{
    auto const it = std::find_if(mainPlugins.cbegin(), mainPlugins.cend(), [&](auto const& plugin)
                                 {
                                     return key.identifier == plugin.first && key.feature == plugin.second;
                                 });
    if(it != mainPlugins.cend())
    {
        return static_cast<size_t>(std::distance(mainPlugins.cbegin(), it));
    }
    return mainPlugins.size() + (isIrcamPlugin(maker) ? 0_z : 1_z);
}

PluginList::Table::Table(Accessor& accessor, Scanner& scanner, juce::ApplicationCommandManager& applicationCommandManager)
: mAccessor(accessor)
, mScanner(scanner)
, mApplicationCommandManager(applicationCommandManager)
, mPartielsLogo(juce::ImageCache::getFromMemory(AnlResourceData::icon_png, AnlResourceData::icon_pngSize))
, mIrcamLogo(ScalableImage::fromSvg(AnlResourceData::Pompidoulogonoir_svg, AnlResourceData::Pompidoulogonoir_svgSize))
, mSearchIcon(ScalableImage::fromSvg(AnlIconsData::Search_svg, AnlIconsData::Search_svgSize))
{
    // The successive reductions prevent the aliasing of the logo at the size of the rows
    while(mPartielsLogo.getWidth() > 64)
    {
        mPartielsLogo = mPartielsLogo.rescaled(mPartielsLogo.getWidth() / 2, mPartielsLogo.getHeight() / 2, juce::Graphics::highResamplingQuality);
    }

    addAndMakeVisible(mSearchIcon);
    addAndMakeVisible(mSearchField);
    addAndMakeVisible(mSeparator1);
    addAndMakeVisible(mPluginTable);
    addAndMakeVisible(mSeparator2);
    addAndMakeVisible(mDescriptionPanel);

    mListener.onAttrChanged = [this]([[maybe_unused]] Accessor const& acsr, [[maybe_unused]] AttrType attribute)
    {
        updateContent();
    };

    mPluginTable.setRowHeight(22);
    mPluginTable.setMultipleSelectionEnabled(true);
    mPluginTable.setModel(this);

    mSearchIcon.setTooltip(juce::translate("Search for a plugin by name, feature, description or maker"));
    mSearchIcon.onClick = [this]()
    {
        mSearchField.grabKeyboardFocus();
    };

    mSearchField.setMultiLine(false);
    mSearchField.setPopupMenuEnabled(false);
    mSearchField.setCaretVisible(true);
    mSearchField.setJustification(juce::Justification::centredLeft);
    mSearchField.setBorder({});
    mSearchField.setIndents(0, 0);
    mSearchField.onTextChange = [this]()
    {
        updateContent();
    };
    mSearchField.setEscapeAndReturnKeysConsumed(false);
    mSearchField.onEscapeKey = [this]()
    {
        mSearchField.setText("");
        moveKeyboardFocusToSibling(false);
        updateContent();
    };
    mSearchField.onReturnKey = [this]()
    {
        moveKeyboardFocusToSibling(false);
    };

    mDescriptionPanel.downloadPluginButton.entry.onClick = [this]()
    {
        downloadPlugin();
    };

    mAccessor.addListener(mListener, NotificationType::synchronous);

    mReceiver.onSignal = [&]([[maybe_unused]] Accessor const& acsr, SignalType signal, [[maybe_unused]] juce::var value)
    {
        switch(signal)
        {
            case SignalType::rescan:
            {
                auto const forceRescan = static_cast<bool>(value);
                auto scanPlugins = [&, this]() -> decltype(mScanner.getPlugins(48000.0, false))
                {
                    auto showWarning = [](juce::String const& message)
                    {
                        auto const options = juce::MessageBoxOptions()
                                                 .withIconType(juce::AlertWindow::WarningIcon)
                                                 .withTitle(juce::translate("Plugins scan failed!"))
                                                 .withMessage(juce::translate("Partiels failed to scan the plugins due to: ERRSTR.").replace("ERRSTR", message))
                                                 .withButton(juce::translate("Ok"), 0);
                        juce::AlertWindow::showAsync(options, nullptr);
                    };
                    try
                    {
                        return mScanner.getPlugins(48000.0, forceRescan);
                    }
                    catch(std::exception& e)
                    {
                        showWarning(juce::translate(e.what()));
                    }
                    catch(...)
                    {
                        showWarning(juce::translate("Unknown reason"));
                    }
                    return {};
                };
                auto const results = scanPlugins();
                mList = std::get<0>(results);
                if(!std::get<1>(results).isEmpty())
                {
                    auto const options = juce::MessageBoxOptions()
                                             .withIconType(juce::AlertWindow::WarningIcon)
                                             .withTitle(juce::translate("Plugins scan has encountered errors!"))
                                             .withMessage(juce::translate("The following plugins failed to be scanned:\n") + std::get<1>(results).joinIntoString("\n"))
                                             .withButton(juce::translate("Ok"), 0);
                    juce::AlertWindow::showAsync(options, nullptr);
                }
                updateContent();
            }
            break;
        }
    };
    mReceiver.onSignal(mAccessor, SignalType::rescan, {false});
    mAccessor.addReceiver(mReceiver);

    setWantsKeyboardFocus(true);
    setSize(820, 600);
}

PluginList::Table::~Table()
{
    mAccessor.removeReceiver(mReceiver);
    mAccessor.removeListener(mListener);
}

void PluginList::Table::resized()
{
    auto bounds = getLocalBounds();
    auto searchBar = bounds.removeFromBottom(20);
    mSearchIcon.setBounds(searchBar.removeFromLeft(20).reduced(2));
    mSearchField.setBounds(searchBar);
    mSeparator1.setBounds(bounds.removeFromBottom(1));
    mDescriptionPanel.setBounds(bounds.removeFromBottom(Plugin::DescriptionPanel::optimalHeight).withTrimmedRight(2));
    mSeparator2.setBounds(bounds.removeFromBottom(1));
    mPluginTable.setBounds(bounds);
}

void PluginList::Table::colourChanged()
{
    auto const text = mSearchField.getText();
    mSearchField.clear();
    mSearchField.setText(text);
    mSearchField.setTextToShowWhenEmpty(juce::translate("Search..."), getLookAndFeel().findColour(juce::TableListBox::ColourIds::textColourId));
}

void PluginList::Table::parentHierarchyChanged()
{
    colourChanged();
}

void PluginList::Table::visibilityChanged()
{
    colourChanged();
}

bool PluginList::Table::keyPressed(juce::KeyPress const& key)
{
    if(key == juce::KeyPress('f', juce::ModifierKeys::commandModifier, 0))
    {
        mSearchField.grabKeyboardFocus();
        return true;
    }
    return false;
}

void PluginList::Table::notifyAddSelectedPlugins()
{
    if(onAddPlugins == nullptr)
    {
        return;
    }
    auto const indices = mPluginTable.getSelectedRows();
    std::vector<Plugin::Key> selection;
    for(int i = 0; i < indices.size(); ++i)
    {
        auto const index = indices[i];
        MiscWeakAssert(index >= 0 && index < getNumRows());
        // The internet plugins are not installed so they cannot be added
        if(index >= 0 && static_cast<size_t>(index) < mFilteredList.size())
        {
            selection.push_back(mFilteredList[static_cast<size_t>(index)].first);
        }
    }
    if(!selection.empty())
    {
        // The callback can be replaced during the call (e.g. when it hides the table)
        auto const callback = onAddPlugins;
        callback(std::move(selection));
    }
}

void PluginList::Table::updateContent()
{
    mFilteredList.clear();
    mFilteredUpdates.clear();
    mFilteredWebPlugins.clear();

    auto const searchPattern = mSearchField.getText().removeCharacters(" ");

    // Find the internet-available plugin that updates a local plugin (the local version is older than the distributed version)
    auto const& webReferences = mAccessor.getAttr<AttrType::webReferences>();
    auto const findUpdate = [&](Plugin::Key const& key, Plugin::Description const& description)
    {
        auto const updateIt = std::find_if(webReferences.cbegin(), webReferences.cend(), [&](Plugin::WebReference const& reference)
                                           {
                                               return reference.version > 0u && juce::String(key.identifier).startsWith(reference.identifier + ":") && description.version < reference.version;
                                           });
        return updateIt != webReferences.cend() ? *updateIt : Plugin::WebReference{};
    };

    // Filter local plugins
    for(auto const& plugin : mList)
    {
        auto const& description = plugin.second;
        if(description.name.isNotEmpty())
        {
            auto const filterName = (description.name + description.output.name + description.maker + description.details).removeCharacters(" ");
            if(searchPattern.isEmpty() || filterName.containsIgnoreCase(searchPattern))
            {
                mFilteredList.push_back(plugin);
            }
        }
    }
    std::stable_sort(mFilteredList.begin(), mFilteredList.end(), [](auto const& lhs, auto const& rhs)
                     {
                         return getPluginRank(lhs.first, lhs.second.maker) < getPluginRank(rhs.first, rhs.second.maker);
                     });

    // Retrieve the available updates
    std::transform(mFilteredList.cbegin(), mFilteredList.cend(), std::back_inserter(mFilteredUpdates), [&](auto const& plugin)
                   {
                       return findUpdate(plugin.first, plugin.second);
                   });

    // Filter internet plugins that are compatible and not installed locally
    for(auto const& plugin : webReferences)
    {
        auto const isInstalled = std::any_of(mList.cbegin(), mList.cend(), [&](auto const& pair)
                                             {
                                                 return juce::String(pair.first.identifier).startsWith(plugin.identifier + ":");
                                             });
        if(!isInstalled && plugin.isCompatible)
        {
            auto const filterName = (plugin.name + plugin.pluginDescription + plugin.libraryDescription + plugin.maker).removeCharacters(" ");
            if(searchPattern.isEmpty() || filterName.containsIgnoreCase(searchPattern))
            {
                mFilteredWebPlugins.push_back(plugin);
            }
        }
    }
    std::stable_partition(mFilteredWebPlugins.begin(), mFilteredWebPlugins.end(), [](auto const& plugin)
                          {
                              return isIrcamPlugin(plugin.maker);
                          });

    mPluginTable.updateContent();
    mPluginTable.repaint();
}

int PluginList::Table::getNumRows()
{
    return static_cast<int>(mFilteredList.size() + mFilteredWebPlugins.size());
}

void PluginList::Table::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    const auto defaultColour = mPluginTable.findColour(juce::ListBox::backgroundColourId);
    const auto selectedColour = defaultColour.interpolatedWith(mPluginTable.findColour(juce::ListBox::textColourId), 0.5f);
    g.fillAll(rowIsSelected ? selectedColour : defaultColour);

    auto const info = [&]()
    {
        auto const totalLocalPlugins = static_cast<int>(mFilteredList.size());
        auto const totalPlugins = totalLocalPlugins + static_cast<int>(mFilteredWebPlugins.size());
        if(rowNumber < totalLocalPlugins) // Local Plugins
        {
            static const auto updateIndicator = juce::CharPointer_UTF8(" \xf0\x9f\x94\x94"); // 🔔
            auto const index = static_cast<size_t>(rowNumber);
            auto const& description = mFilteredList.at(index).second;
            auto const updateAvailable = index < mFilteredUpdates.size() && mFilteredUpdates.at(index).getDownloadUrl().isNotEmpty();
            auto const outputName = description.hasVoices() ? juce::translate("OUTPUTNAME (multitrack)").replace("OUTPUTNAME", Plugin::Tools::getVoicesName(description)) : juce::String(description.output.name);
            auto const name = description.name + " - " + outputName + (updateAvailable ? juce::String(updateIndicator) : juce::String{});
            return std::make_tuple(name, false, juce::String(description.maker));
        }
        else if(rowNumber < totalPlugins) // Web Plugins
        {
            static const auto webPluginIndicator = juce::CharPointer_UTF8(" \xf0\x9f\x8c\x90"); // 🌐
            auto const index = static_cast<size_t>(rowNumber - totalLocalPlugins);
            auto const& description = mFilteredWebPlugins.at(index);
            return std::make_tuple(description.name + juce::String(webPluginIndicator), true, description.maker);
        }
        else [[unlikely]]
        {
            return std::make_tuple(juce::String(), true, juce::String());
        }
    }();

    const auto defaultTextColour = mPluginTable.findColour(juce::ListBox::textColourId);
    g.setColour(std::get<1>(info) ? defaultTextColour.withAlpha(0.7f) : defaultTextColour);
    auto const font = juce::Font(juce::FontOptions(static_cast<float>(height) * 0.7f));
    g.setFont(font);

    // The logo follows the name and remains visible if the name is truncated
    static auto constexpr logoWidth = 18;
    static auto constexpr logoGap = 4;
    auto const isPartiels = std::get<2>(info) == "Partiels";
    auto const isIrcam = isIrcamPlugin(std::get<2>(info));
    auto const maxTextWidth = width - 6 - (isPartiels || isIrcam ? logoWidth + logoGap : 0);
    auto const textWidth = std::min(juce::GlyphArrangement::getStringWidthInt(font, std::get<0>(info)) + 1, maxTextWidth);
    g.drawText(std::get<0>(info), 4, 0, textWidth, height, juce::Justification::centredLeft, false);
    auto const logoBounds = juce::Rectangle<int>(4 + textWidth + logoGap, 0, logoWidth, height);
    if(isPartiels)
    {
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(mPartielsLogo, logoBounds.withSizeKeepingCentre(16, 16).toFloat());
    }
    else if(isIrcam)
    {
        // The logo is made of nine stripes of the same height so each stripe is aligned on the pixels
        auto const bounds = logoBounds.withSizeKeepingCentre(logoWidth, 9).toFloat();
        auto const scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        g.drawImage(mIrcamLogo.getImage(juce::roundToInt(bounds.getWidth() * scale), juce::roundToInt(bounds.getHeight() * scale)), bounds, juce::RectanglePlacement::stretchToFit, true);
    }

    // Separates the main plugins of Partiels from the other installed plugins and the installed plugins from the internet plugins
    auto const isMainPlugin = [this](int row)
    {
        auto const& plugin = mFilteredList.at(static_cast<size_t>(row));
        return getPluginRank(plugin.first, plugin.second.maker) < mainPlugins.size();
    };
    auto const numLocalPlugins = static_cast<int>(mFilteredList.size());
    if(rowNumber > 0 && (rowNumber == numLocalPlugins || (rowNumber < numLocalPlugins && isMainPlugin(rowNumber - 1) && !isMainPlugin(rowNumber))))
    {
        g.setColour(findColour(ColouredPanel::ColourIds::backgroundColourId, true));
        g.fillRect(0, 0, width, 1);
    }
}

void PluginList::Table::returnKeyPressed([[maybe_unused]] int lastRowSelected)
{
    notifyAddSelectedPlugins();
}

void PluginList::Table::deleteKeyPressed([[maybe_unused]] int lastRowSelected)
{
    getLookAndFeel().playAlertSound();
}

void PluginList::Table::selectedRowsChanged(int lastRowSelected)
{
    auto const totalLocalPlugins = static_cast<int>(mFilteredList.size());
    auto const totalPlugins = totalLocalPlugins + static_cast<int>(mFilteredWebPlugins.size());

    if(lastRowSelected < 0 || lastRowSelected >= totalPlugins) [[unlikely]]
    {
        mDescriptionPanel.setContent({}, {});
    }
    else if(lastRowSelected < totalLocalPlugins) // Local plugin
    {
        auto const index = static_cast<size_t>(lastRowSelected);
        auto const update = index < mFilteredUpdates.size() ? mFilteredUpdates.at(index) : Plugin::WebReference{};
        mDescriptionPanel.setContent(mFilteredList.at(index).second, update);
    }
    else // Web Plugin
    {
        auto const index = static_cast<size_t>(lastRowSelected - totalLocalPlugins);
        mDescriptionPanel.setContent({}, mFilteredWebPlugins.at(index));
    }
    updateDownloadState();
}

void PluginList::Table::listBoxItemDoubleClicked([[maybe_unused]] int rowNumber, [[maybe_unused]] juce::MouseEvent const& event)
{
    notifyAddSelectedPlugins();
}

juce::String PluginList::Table::getTooltipForRow(int rowNumber)
{
    auto const totalLocalPlugins = static_cast<int>(mFilteredList.size());
    auto const totalPlugins = totalLocalPlugins + static_cast<int>(mFilteredWebPlugins.size());
    if(rowNumber < 0 || rowNumber >= totalPlugins)
    {
        return "";
    }
    if(rowNumber < totalLocalPlugins)
    {
        return mFilteredList.at(static_cast<size_t>(rowNumber)).second.details;
    }
    return mFilteredWebPlugins.at(static_cast<size_t>(rowNumber - totalLocalPlugins)).pluginDescription;
}

void PluginList::Table::setMultipleSelectionEnabled(bool shouldBeEnabled) noexcept
{
    mPluginTable.setMultipleSelectionEnabled(shouldBeEnabled);
}

void PluginList::Table::timerCallback()
{
    updateDownloadState();
}

void PluginList::Table::updateDownloadState()
{
    // The download state is retrieved from the downloader for the plugin displayed by the panel
    // so that the panel remains consistent when the selection changes during a download
    auto const& reference = mDescriptionPanel.getWebReference();
    auto const isDownloading = reference.valid() && mWebDownloader.isDownloading(reference);
    mDescriptionPanel.setDownloadState(isDownloading, isDownloading ? mWebDownloader.getDownloadProgress(reference) : -1.0);
    if(!isDownloading)
    {
        stopTimer();
    }
    else if(!isTimerRunning())
    {
        startTimer(30);
    }
}

void PluginList::Table::downloadPlugin()
{
    using CommandIDs = ApplicationCommandIDs;
    auto const& reference = mDescriptionPanel.getWebReference();
    if(mWebDownloader.isDownloading(reference))
    {
        mWebDownloader.abort(reference);
        return;
    }
    if(reference.getDownloadUrl().isEmpty())
    {
        if(reference.websiteUrl.isNotEmpty())
        {
            juce::URL(reference.websiteUrl).launchInDefaultBrowser();
        }
        return;
    }
    mWebDownloader.download(reference, [this](juce::Result result, juce::File installer)
                            {
                                updateDownloadState();
                                if(!result.wasOk())
                                {
                                    juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                                                     .withIconType(juce::AlertWindow::WarningIcon)
                                                                     .withTitle(juce::translate("Plugin installation failed!"))
                                                                     .withMessage(result.getErrorMessage())
                                                                     .withButton(juce::translate("Ok"), 0),
                                                                 nullptr);
                                    return;
                                }
                                // The download has been aborted by the user
                                if(installer == juce::File{})
                                {
                                    return;
                                }
#if JUCE_MAC || JUCE_WINDOWS
                                // The pkg installer is opened with the system installer on MacOS, the exe installer is executed on Windows
                                if(!installer.existsAsFile() || !installer.startAsProcess())
                                {
                                    juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                                                     .withIconType(juce::AlertWindow::WarningIcon)
                                                                     .withTitle(juce::translate("Plugin installation failed!"))
                                                                     .withMessage(juce::translate("The plugin installer could not be launched."))
                                                                     .withButton(juce::translate("Ok"), 0),
                                                                 nullptr);
                                    return;
                                }
#else
                                // The installer is revealed in the file manager of the system
                                // (the file manager shows its own alert if the file cannot be revealed)
                                if(!installer.existsAsFile())
                                {
                                    juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                                                     .withIconType(juce::AlertWindow::WarningIcon)
                                                                     .withTitle(juce::translate("Plugin installation failed!"))
                                                                     .withMessage(juce::translate("The plugin installer could not be launched."))
                                                                     .withButton(juce::translate("Ok"), 0),
                                                                 nullptr);
                                    return;
                                }
                                installer.revealToUser();
#endif
                                // The plugin settings panel is shown so that the user can rescan the plugins after the installation
                                mApplicationCommandManager.invokeDirectly(CommandIDs::helpOpenPluginSettings, true);
                            });
    updateDownloadState();
}

class PluginListTableTest
: public juce::UnitTest
{
public:
    PluginListTableTest()
    : juce::UnitTest("Table", "PluginList")
    {
    }

    ~PluginListTableTest() override = default;

    void runTest() override
    {
        LookAndFeel lookAndFeel;
        lookAndFeel.setColourChart({LookAndFeel::ColourChart::Mode::day});
        juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel);
        {
            auto const getReference = [](juce::String const& name, juce::String const& maker)
            {
                Plugin::WebReference reference;
                reference.identifier = "test" + name.toLowerCase();
                reference.name = name;
                reference.pluginDescription = name;
                reference.maker = maker;
                return reference;
            };

            PluginList::Accessor accessor;
            accessor.setAttr<PluginList::AttrType::webReferences>(std::vector<Plugin::WebReference>{getReference("WebOther1", "Other"), getReference("WebIrcam1", "Ircam"), getReference("WebOther2", "Other"), getReference("WebIrcam2", "IRCAM")}, NotificationType::synchronous);
            PluginList::Scanner scanner;
            juce::ApplicationCommandManager commandManager;
            PluginList::Table table(accessor, scanner, commandManager);
            table.setSize(300, 600);

            beginTest("Order");
            juce::ListBox* listBox = nullptr;
            for(auto* child : table.getChildren())
            {
                listBox = listBox == nullptr ? dynamic_cast<juce::ListBox*>(child) : listBox;
            }
            expect(listBox != nullptr);
            auto* model = listBox != nullptr ? listBox->getListBoxModel() : nullptr;
            expect(model != nullptr);
            if(model != nullptr)
            {
                auto const numRows = model->getNumRows();
                expect(numRows >= 8);
                for(auto index = 0_z; index < mainPlugins.size(); ++index)
                {
                    auto const description = scanner.getDescription({mainPlugins.at(index).first, mainPlugins.at(index).second}, 48000.0);
                    expectEquals(model->getTooltipForRow(static_cast<int>(index)), juce::String(description.details));
                }
                auto row = numRows - 4;
                for(auto const* name : {"WebIrcam1", "WebIrcam2", "WebOther1", "WebOther2"})
                {
                    expectEquals(model->getTooltipForRow(row++), juce::String(name));
                }
                expect(TestSnapshot::save(table, "PluginListTable Begin").wasOk());
                listBox->scrollToEnsureRowIsOnscreen(numRows - 1);
                expect(TestSnapshot::save(table, "PluginListTable End").wasOk());
            }
        }
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }
};

static PluginListTableTest pluginListTableTest;

ANALYSE_FILE_END
