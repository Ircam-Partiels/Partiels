#include "AnlTrackResultTable.h"
#include "../../Plugin/AnlPluginTools.h"
#include "../AnlTrackTools.h"
#include "AnlTrackResultCell.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Track::Result::Table::WindowContainer::WindowContainer(Result::Table& table)
: FloatingWindowContainer(juce::translate("Table Results"), table)
, mTable(table)
{
    mFloatingWindow.setResizable(true, false);
    mBoundsConstrainer.setMinimumWidth(420 + mTable.mTable.getVerticalScrollBar().getWidth());
    mBoundsConstrainer.setMinimumHeight(120);
    mFloatingWindow.setConstrainer(&mBoundsConstrainer);

    mListener.onAttrChanged = [this](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::identifier:
                break;
            case AttrType::name:
            {
                mFloatingWindow.setName(juce::translate("ANLNAME TABLE RESULTS").replace("ANLNAME", acsr.getAttr<AttrType::name>().toUpperCase()));
            }
            break;
            case AttrType::file:
            case AttrType::fileDescription:
            case AttrType::voiceLink:
            case AttrType::voiceCounts:
            case AttrType::results:
            case AttrType::edit:
            case AttrType::key:
            case AttrType::inputs:
            case AttrType::description:
            case AttrType::state:
            case AttrType::height:
            case AttrType::graphicsSettings:
            case AttrType::channelsLayout:
            case AttrType::showInGroup:
            case AttrType::oscIdentifier:
            case AttrType::sendViaOsc:
            case AttrType::zoomValueMode:
            case AttrType::zoomLink:
            case AttrType::zoomAcsr:
            case AttrType::useInputResultsExtraThresholds:
            case AttrType::extraThresholds:
            case AttrType::graphics:
            case AttrType::warnings:
            case AttrType::processing:
            case AttrType::focused:
            case AttrType::grid:
            case AttrType::pitchNotation:
            case AttrType::sampleRate:
            case AttrType::zoomLogScale:
                break;
        }
    };
    mTable.mAccessor.addListener(mListener, NotificationType::synchronous);
}

Track::Result::Table::WindowContainer::~WindowContainer()
{
    mTable.mAccessor.removeListener(mListener);
}

Track::Result::Table::Table(Director& director, Zoom::Accessor& timeZoomAccessor, Transport::Accessor& transportAcsr)
: mDirector(director)
, mTransportAccessor(transportAcsr)
, mTimeZoomAccessor(timeZoomAccessor)
, mSearchIcon(ScalableImage::fromSvg(AnlIconsData::Search_svg, AnlIconsData::Search_svgSize))
, mSearchPreviousButton(ScalableImage::fromSvg(AnlIconsData::ChevronUp_svg, AnlIconsData::ChevronUp_svgSize))
, mSearchNextButton(ScalableImage::fromSvg(AnlIconsData::ChevronDown_svg, AnlIconsData::ChevronDown_svgSize))
{
    setSize(420 + mTable.getVerticalScrollBar().getWidth(), 600);
    setWantsKeyboardFocus(true);

    using ColumnFlags = juce::TableHeaderComponent::ColumnPropertyFlags;
    mListener.onAttrChanged = [&](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::identifier:
            case AttrType::name:
                break;
            case AttrType::file:
            case AttrType::results:
            case AttrType::description:
            {
                mTabbedButtonBar.removeChangeListener(this);
                auto const setNumChannels = [this](auto resultPtr)
                {
                    auto const numChannels = resultPtr != nullptr ? static_cast<int>(resultPtr->size()) : 0;
                    auto const channel = getSelectedChannel();
                    mTabbedButtonBar.clearTabs();
                    for(auto i = 0; i < numChannels; ++i)
                    {
                        auto const name = juce::translate("Channel IDX").replace("IDX", juce::String(i + 1));
                        mTabbedButtonBar.addTab(name, juce::Colours::transparentBlack, i);
                    }
                    mTabbedButtonBar.setCurrentTabIndex(channel.has_value() ? static_cast<int>(*channel) : 0, false);
                    mTabbedButtonBar.setVisible(numChannels > 1);
                };

                auto& header = mTable.getHeader();
                auto const numColumns = header.getNumColumns(true);
                auto const& description = acsr.getAttr<AttrType::description>();
                for(int i = numColumns; i >= static_cast<int>(ColumnType::extra); --i)
                {
                    header.removeColumn(i);
                }
                auto const numExtra = static_cast<int>(description.extraOutputs.size());
                for(int i = static_cast<int>(ColumnType::extra); i < static_cast<int>(ColumnType::extra) + numExtra; ++i)
                {
                    auto const name = description.extraOutputs.at(static_cast<size_t>(i - static_cast<int>(ColumnType::extra))).name;
                    header.addColumn(name.empty() ? juce::translate("Extra IDX").replace("IDX", juce::String(i + 1)) : name, i, 96, 84, -1, ColumnFlags::visible);
                }
                auto const valueName = description.output.name;
                auto const valueColumnId = static_cast<int>(ColumnType::value);
                auto const& results = acsr.getAttr<AttrType::results>();
                auto const access = results.getReadAccess();
                if(static_cast<bool>(access))
                {
                    auto const frameType = Tools::getFrameType(acsr);
                    if(frameType.has_value())
                    {
                        switch(frameType.value_or(Track::FrameType::vector))
                        {
                            case Track::FrameType::label:
                            {
                                header.setColumnName(valueColumnId, valueName.empty() ? juce::translate("Label") : valueName);
                                mSearchIcon.setTooltip(juce::translate("Search for an entry by label"));
                                setNumChannels(results.getMarkers());
                                break;
                            }
                            case Track::FrameType::value:
                            {
                                header.setColumnName(valueColumnId, valueName.empty() ? juce::translate("Value") : valueName);
                                mSearchIcon.setTooltip(juce::translate("Search for an entry by value"));
                                setNumChannels(results.getPoints());
                                break;
                            }
                            case Track::FrameType::vector:
                            {
                                header.setColumnName(valueColumnId, valueName.empty() ? juce::translate("Values") : valueName);
                                mSearchIcon.setTooltip(juce::translate("Search for an entry by value of any component"));
                                setNumChannels(results.getColumns());
                                break;
                            }
                            default:
                            {
                                mTabbedButtonBar.setCurrentTabIndex(-1, false);
                                mTabbedButtonBar.clearTabs();
                                break;
                            }
                        }
                    }
                    else
                    {
                        mTabbedButtonBar.setCurrentTabIndex(-1, false);
                        mTabbedButtonBar.clearTabs();
                    }
                }
                mTable.updateContent();
                mTable.repaint();
                resized();
                mTabbedButtonBar.addChangeListener(this);
                updateSearchMatches();
                selectionUpdated();
            }
            break;
            case AttrType::graphicsSettings:
            {
                mTable.updateContent();
                mTable.repaint();
                break;
            }
            case AttrType::edit:
            case AttrType::key:
            case AttrType::inputs:
            case AttrType::useInputResultsExtraThresholds:
            case AttrType::fileDescription:
            case AttrType::voiceLink:
            case AttrType::voiceCounts:
            case AttrType::state:
            case AttrType::height:
            case AttrType::channelsLayout:
            case AttrType::showInGroup:
            case AttrType::oscIdentifier:
            case AttrType::sendViaOsc:
            case AttrType::zoomValueMode:
            case AttrType::zoomLink:
            case AttrType::zoomAcsr:
            case AttrType::extraThresholds:
            case AttrType::graphics:
            case AttrType::warnings:
            case AttrType::processing:
            case AttrType::zoomLogScale:
            case AttrType::sampleRate:
                break;
            case AttrType::focused:
            {
                auto const focused = acsr.getAttr<AttrType::focused>();
                auto const channel = getSelectedChannel();
                if(focused.any() && (!channel.has_value() || !focused.test(*channel)))
                {
                    for(auto index = 0_z; index < focused.size(); ++index)
                    {
                        if(focused.test(index))
                        {
                            mTabbedButtonBar.setCurrentTabIndex(static_cast<int>(index), false);
                            mTable.updateContent();
                            mTable.repaint();
                            updateSearchMatches();
                            break;
                        }
                    }
                }
            }
            break;
            case AttrType::grid:
            case AttrType::pitchNotation:
                break;
        }
    };

    mTransportListener.onAttrChanged = [this]([[maybe_unused]] Transport::Accessor const& acsr, Transport::AttrType attribute)
    {
        switch(attribute)
        {
            case Transport::AttrType::looping:
            case Transport::AttrType::loopRange:
            case Transport::AttrType::stopAtLoopEnd:
            case Transport::AttrType::gain:
            case Transport::AttrType::markers:
            case Transport::AttrType::magnetize:
            case Transport::AttrType::autoScroll:
                break;
            case Transport::AttrType::playback:
            case Transport::AttrType::paused:
            case Transport::AttrType::startPlayhead:
            case Transport::AttrType::runningPlayhead:
            {
                auto const playHeadRow = getPlayheadRow();
                if(playHeadRow.has_value())
                {
                    mTable.repaintRow(static_cast<int>(*playHeadRow));
                    mTable.scrollToEnsureRowIsOnscreen(static_cast<int>(*playHeadRow));
                }
                if(mPreviousPlayheadRow.has_value())
                {
                    mTable.repaintRow(static_cast<int>(*mPreviousPlayheadRow));
                }
                mPreviousPlayheadRow = playHeadRow;
            }
            break;
            case Transport::AttrType::selection:
            {
                selectionUpdated();
            }
            break;
        }
    };

    mTimeZoomListener.onAttrChanged = [this](Zoom::Accessor const& acsr, Zoom::AttrType attribute)
    {
        juce::ignoreUnused(acsr);
        switch(attribute)
        {
            case Zoom::AttrType::globalRange:
            {
                mTable.updateContent();
                mTable.repaint();
            }
            break;
            case Zoom::AttrType::minimumLength:
            case Zoom::AttrType::visibleRange:
            case Zoom::AttrType::anchor:
                break;
        }
    };

    addAndMakeVisible(mTable);
    addAndMakeVisible(mSeparator);
    addAndMakeVisible(mTabbedButtonBar);
    addAndMakeVisible(mSearchSeparator);
    addAndMakeVisible(mSearchIcon);
    addAndMakeVisible(mSearchField);
    addAndMakeVisible(mSearchStatus);
    addAndMakeVisible(mSearchPreviousButton);
    addAndMakeVisible(mSearchNextButton);
    mTabbedButtonBar.setMinimumTabScaleFactor(1.0f);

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
        updateSearchMatches();
        selectSearchMatch(SearchDirection::first);
    };
    mSearchField.onEscapeKey = [this]()
    {
        mSearchField.setText("");
        grabKeyboardFocus();
    };
    mSearchField.onReturnKey = [this]()
    {
        if(!selectSearchMatch(SearchDirection::next))
        {
            getLookAndFeel().playAlertSound();
        }
    };

    mSearchStatus.setJustificationType(juce::Justification::centredRight);
    mSearchStatus.setMinimumHorizontalScale(1.0f);
    mSearchStatus.setTooltip(juce::translate("The position of the selected entry among the matching entries and the number of matching entries"));

    mSearchPreviousButton.setTooltip(juce::translate("Select the previous matching entry"));
    mSearchPreviousButton.setEnabled(false);
    mSearchPreviousButton.onClick = [this]()
    {
        if(!selectSearchMatch(SearchDirection::previous))
        {
            getLookAndFeel().playAlertSound();
        }
    };

    mSearchNextButton.setTooltip(juce::translate("Select the next matching entry"));
    mSearchNextButton.setEnabled(false);
    mSearchNextButton.onClick = [this]()
    {
        if(!selectSearchMatch(SearchDirection::next))
        {
            getLookAndFeel().playAlertSound();
        }
    };

    mTable.setHeaderHeight(28);
    mTable.setRowHeight(22);
    mTable.setMultipleSelectionEnabled(true);
    mTable.setModel(this);

    auto& header = mTable.getHeader();
    header.setStretchToFitActive(true);
    header.addColumn(juce::translate("Index"), static_cast<int>(ColumnType::index), 60, 60, 60, ColumnFlags::visible);
    header.addColumn(juce::translate("Time"), static_cast<int>(ColumnType::time), 132, 132, 132, ColumnFlags::visible);
    header.addColumn(juce::translate("Duration"), static_cast<int>(ColumnType::duration), 132, 132, 132, ColumnFlags::visible);
    header.addColumn(juce::translate("Undefined"), static_cast<int>(ColumnType::value), 96, 84, -1, ColumnFlags::visible);
}

Track::Result::Table::~Table()
{
    mTabbedButtonBar.removeChangeListener(this);
    mTimeZoomAccessor.removeListener(mTimeZoomListener);
    mTransportAccessor.removeListener(mTransportListener);
    mAccessor.removeListener(mListener);
}

void Track::Result::Table::resized()
{
    auto bounds = getLocalBounds();
    auto searchBar = bounds.removeFromBottom(20);
    mSearchIcon.setBounds(searchBar.removeFromLeft(20).reduced(2));
    mSearchNextButton.setBounds(searchBar.removeFromRight(20).reduced(2));
    mSearchPreviousButton.setBounds(searchBar.removeFromRight(20).reduced(2));
    mSearchStatus.setBounds(searchBar.removeFromRight(80));
    mSearchField.setBounds(searchBar);
    // The search separator is only required between the search bar and the channel tabs (the table already has a separator)
    mSearchSeparator.setVisible(mTabbedButtonBar.isVisible());
    if(mTabbedButtonBar.isVisible())
    {
        mSearchSeparator.setBounds(bounds.removeFromBottom(1));
        mTabbedButtonBar.setBounds(bounds.removeFromBottom(28));
    }
    mSeparator.setBounds(bounds.removeFromBottom(1));
    mTable.setBounds(bounds);
}

void Track::Result::Table::colourChanged()
{
    auto const text = mSearchField.getText();
    mSearchField.clear();
    mSearchField.setText(text, false);
    mSearchField.setTextToShowWhenEmpty(juce::translate("Search..."), getLookAndFeel().findColour(juce::TableListBox::ColourIds::textColourId));
}

void Track::Result::Table::visibilityChanged()
{
    mTable.updateContent();
    repaint();
    parentHierarchyChanged();
}

void Track::Result::Table::parentHierarchyChanged()
{
    colourChanged();
    if(!isShowing())
    {
        mTimeZoomAccessor.removeListener(mTimeZoomListener);
        mTransportAccessor.removeListener(mTransportListener);
        mAccessor.removeListener(mListener);
    }
    else
    {
        mAccessor.addListener(mListener, NotificationType::synchronous);
        mTransportAccessor.addListener(mTransportListener, NotificationType::synchronous);
        mTimeZoomAccessor.addListener(mTimeZoomListener, NotificationType::synchronous);
    }
}

int Track::Result::Table::getNumRows()
{
    auto const& results = mAccessor.getAttr<AttrType::results>();
    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access))
    {
        return 0;
    }

    auto const channel = getSelectedChannel();
    if(!channel.has_value())
    {
        return 0;
    }
    auto const getNumRows = [&](auto resultPtr)
    {
        auto constexpr maxSize = std::numeric_limits<int>::max();
        auto const size = *channel < resultPtr->size() ? resultPtr->at(*channel).size() : 0_z;
        return size < maxSize ? static_cast<int>(size) : maxSize;
    };
    auto const frameType = Tools::getFrameType(mAccessor);
    if(frameType.has_value())
    {
        switch(frameType.value())
        {
            case Track::FrameType::label:
            {
                return getNumRows(results.getMarkers());
            }
            case Track::FrameType::value:
            {
                return getNumRows(results.getPoints());
            }
            case Track::FrameType::vector:
            {
                return getNumRows(results.getColumns());
            }
        };
    }
    return 0;
}

void Track::Result::Table::paintRowBackground(juce::Graphics& g, int rowNumber, int width, int height, bool rowIsSelected)
{
    juce::ignoreUnused(width, height);
    auto const defaultColour = mTable.findColour(juce::ListBox::backgroundColourId);
    auto const textColour = mTable.findColour(juce::ListBox::textColourId);
    g.fillAll(rowIsSelected ? defaultColour.interpolatedWith(textColour, 0.25f) : defaultColour);
    auto const playHeadRow = getPlayheadRow();
    if(playHeadRow.has_value() && *playHeadRow == static_cast<size_t>(rowNumber))
    {
        g.setColour(defaultColour.interpolatedWith(textColour, 0.75f));
        g.drawRect(0, 0, width, height, 1);
    }
}

juce::Component* Track::Result::Table::refreshComponentForCell(int rowNumber, int columnId, bool isRowSelected, juce::Component* existingComponentToUpdate)
{
    std::unique_ptr<juce::Component> component(existingComponentToUpdate);
    if(rowNumber < 0 || columnId == static_cast<int>(ColumnType::index) || !isRowSelected)
    {
        return nullptr;
    }
    auto const channel = getSelectedChannel();
    if(!channel.has_value())
    {
        return nullptr;
    }

    auto const& results = mAccessor.getAttr<AttrType::results>();
    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access))
    {
        return nullptr;
    }

    if(auto* previousCell = dynamic_cast<CellBase*>(existingComponentToUpdate))
    {
        if(previousCell->updateAndValidate(*channel))
        {
            return component.release();
        }
    }

    auto const frameIndex = static_cast<size_t>(rowNumber);
    if(columnId == static_cast<int>(ColumnType::time))
    {
        auto cell = std::make_unique<CellTime>(mDirector, mTimeZoomAccessor, *channel, frameIndex);
        if(cell->updateAndValidate(*channel))
        {
            return cell.release();
        }
    }
    else if(columnId == static_cast<int>(ColumnType::duration))
    {
        auto cell = std::make_unique<CellDuration>(mDirector, mTimeZoomAccessor, *channel, frameIndex);
        if(cell->updateAndValidate(*channel))
        {
            return cell.release();
        }
    }
    else if(columnId == static_cast<int>(ColumnType::value))
    {
        auto cell = std::make_unique<CellValue>(mDirector, mTimeZoomAccessor, *channel, frameIndex);
        if(cell->updateAndValidate(*channel))
        {
            return cell.release();
        }
    }
    else
    {
        auto cell = std::make_unique<CellExtra>(mDirector, mTimeZoomAccessor, *channel, frameIndex, columnId - static_cast<int>(static_cast<int>(ColumnType::extra)));
        if(cell->updateAndValidate(*channel))
        {
            return cell.release();
        }
    }
    return nullptr;
}

void Track::Result::Table::paintCell(juce::Graphics& g, int row, int columnId, int width, int height, [[maybe_unused]] bool rowIsSelected)
{
    auto const& results = mAccessor.getAttr<AttrType::results>();
    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access) || row < 0)
    {
        return;
    }

    auto const channel = getSelectedChannel();
    if(!channel.has_value())
    {
        return;
    }

    auto const frameIndex = static_cast<size_t>(row);
    auto const isValid = [&](auto const& resultPtr)
    {
        return *channel < resultPtr->size() && frameIndex < resultPtr->at(*channel).size();
    };

    auto const drawText = [&](juce::String const& text)
    {
        g.setColour(mTable.findColour(juce::ListBox::textColourId));
        auto const font = juce::Font(juce::FontOptions(static_cast<float>(height) * 0.7f));
        auto const charWidth = std::max(juce::GlyphArrangement::getStringWidth(font, "0"), 1.0f);
        static auto constexpr extraSafeChars = 10;
        auto const numChars = static_cast<int>(std::ceil(static_cast<float>(width - 14) / charWidth)) + extraSafeChars;
        g.drawText(text.substring(0, numChars), 4, 0, width - 14, height, juce::Justification::centredLeft);
    };

    auto const drawExtra = [&](std::vector<float> const& extra, size_t index)
    {
        if(index >= extra.size())
        {
            drawText(" - ");
        }
        else
        {
            auto const& extraOutputs = mAccessor.getAttr<AttrType::description>().extraOutputs;
            if(index < extraOutputs.size())
            {
                drawText(Plugin::Tools::extraValueToString(extraOutputs.at(index), extra.at(index), 4));
            }
            else
            {
                drawText(Format::valueToString(extra.at(index), 4));
            }
        }
    };

    if(auto markers = results.getMarkers())
    {
        if(!isValid(markers))
        {
            return;
        }
        switch(columnId)
        {
            case static_cast<int>(ColumnType::index):
            {
                drawText(juce::String(frameIndex + 1_z));
            }
            break;
            case static_cast<int>(ColumnType::time):
            {
                drawText(Format::secondsToString(std::get<0_z>(markers->at(*channel).at(frameIndex))));
            }
            break;
            case static_cast<int>(ColumnType::duration):
            {
                drawText(Format::secondsToString(std::get<1_z>(markers->at(*channel).at(frameIndex))));
            }
            break;
            case static_cast<int>(ColumnType::value):
            {
                auto const text = std::get<2_z>(markers->at(*channel).at(frameIndex));
                drawText(text.empty() ? " - " : Tools::getSingleLineLabel(text));
            }
            break;
            default:
            {
                auto const extraIndex = static_cast<size_t>(columnId) - static_cast<size_t>(ColumnType::extra);
                drawExtra(std::get<3_z>(markers->at(*channel).at(frameIndex)), extraIndex);
            }
            break;
        }
    }
    if(auto points = results.getPoints())
    {
        if(!isValid(points))
        {
            return;
        }
        switch(columnId)
        {
            case static_cast<int>(ColumnType::index):
            {
                drawText(juce::String(frameIndex + 1_z));
            }
            break;
            case static_cast<int>(ColumnType::time):
            {
                drawText(Format::secondsToString(std::get<0_z>(points->at(*channel).at(frameIndex))));
            }
            break;
            case static_cast<int>(ColumnType::duration):
            {
                drawText(Format::secondsToString(std::get<1_z>(points->at(*channel).at(frameIndex))));
            }
            break;
            case static_cast<int>(ColumnType::value):
            {
                auto const& value = std::get<2_z>(points->at(*channel).at(frameIndex));
                if(value.has_value())
                {
                    drawText(Format::valueToString(*value, 4) + Tools::getUnit(mAccessor));
                }
                else
                {
                    drawText(" - ");
                }
            }
            break;
            default:
            {
                auto const extraIndex = static_cast<size_t>(columnId) - static_cast<size_t>(ColumnType::extra);
                drawExtra(std::get<3_z>(points->at(*channel).at(frameIndex)), extraIndex);
            }
            break;
        }
    }
    if(auto columns = results.getColumns())
    {
        if(!isValid(columns))
        {
            return;
        }
        switch(columnId)
        {
            case static_cast<int>(ColumnType::index):
            {
                drawText(juce::String(frameIndex + 1_z));
            }
            break;
            case static_cast<int>(ColumnType::time):
            {
                drawText(Format::secondsToString(std::get<0_z>(columns->at(*channel).at(frameIndex))));
            }
            break;
            case static_cast<int>(ColumnType::duration):
            {
                drawText(Format::secondsToString(std::get<1_z>(columns->at(*channel).at(frameIndex))));
            }
            break;
            case static_cast<int>(ColumnType::value):
            {
                auto const& values = std::get<2_z>(columns->at(*channel).at(frameIndex));
                juce::StringArray textArray;
                textArray.ensureStorageAllocated(static_cast<int>(values.size()));
                for(auto const& value : values)
                {
                    textArray.add(Format::valueToString(value, 4));
                }
                drawText(textArray.joinIntoString(", "));
            }
            break;
            default:
            {
                auto const extraIndex = static_cast<size_t>(columnId) - static_cast<size_t>(ColumnType::extra);
                drawExtra(std::get<3_z>(columns->at(*channel).at(frameIndex)), extraIndex);
            }
            break;
        }
    }
}

void Track::Result::Table::deleteKeyPressed(int lastRowSelected)
{
    juce::ignoreUnused(lastRowSelected);
    if(!deleteSelection())
    {
        getLookAndFeel().playAlertSound();
    }
}

void Track::Result::Table::selectedRowsChanged(int lastRowSelected)
{
    if(lastRowSelected < 0)
    {
        return;
    }
    auto const channel = getSelectedChannel();
    if(!channel.has_value())
    {
        return;
    }

    // Force continuous selection
    auto const selectedRows = mTable.getSelectedRows();
    if(selectedRows.getNumRanges() > 1)
    {
        juce::SparseSet<int> set;
        set.addRange(selectedRows.getTotalRange());
        mTable.setSelectedRows(set, juce::NotificationType::dontSendNotification);
    }

    auto const range = mTable.getSelectedRows().getTotalRange();
    auto const selectionStart = Modifier::getTime(mAccessor, channel.value(), static_cast<size_t>(range.getStart()));
    if(selectionStart.has_value())
    {
        auto const selectionEnd = Modifier::getTime(mAccessor, channel.value(), static_cast<size_t>(std::max(range.getStart(), range.getEnd() - 1)));
        auto const globalRange = mTimeZoomAccessor.getAttr<Zoom::AttrType::globalRange>();
        juce::Range<double> const selection{*selectionStart, selectionEnd.has_value() ? selectionEnd.value() + std::numeric_limits<double>::epsilon() : globalRange.getEnd()};
        mTransportAccessor.setAttr<Transport::AttrType::selection>(selection, NotificationType::synchronous);
    }

    auto const time = Modifier::getTime(mAccessor, *channel, static_cast<size_t>(lastRowSelected));
    if(time.has_value())
    {
        mTransportAccessor.setAttr<Transport::AttrType::startPlayhead>(*time, NotificationType::synchronous);
    }
}

juce::String Track::Result::Table::getCellTooltip(int rowNumber, int columnId)
{
    juce::ignoreUnused(columnId);
    if(rowNumber >= getNumRows())
    {
        return "";
    }
    return "";
}

void Track::Result::Table::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    MiscWeakAssert(source == &mTabbedButtonBar);
    if(source != &mTabbedButtonBar)
    {
        return;
    }

    auto const channel = getSelectedChannel();
    if(channel.has_value())
    {
        FocusInfo info;
        info.set(*channel);
        mAccessor.setAttr<AttrType::focused>(info, NotificationType::synchronous);
    }

    mTable.updateContent();
    mTable.repaint();
    updateSearchMatches();
}

bool Track::Result::Table::keyPressed(juce::KeyPress const& key)
{
    if(key.isKeyCode(juce::KeyPress::deleteKey) || key.isKeyCode(juce::KeyPress::backspaceKey))
    {
        if(!deleteSelection())
        {
            getLookAndFeel().playAlertSound();
        }
        return true;
    }
    if(key == juce::KeyPress('c', juce::ModifierKeys::commandModifier, 0) || key == juce::KeyPress(juce::KeyPress::insertKey, juce::ModifierKeys::ctrlModifier, 0))
    {
        if(!copySelection())
        {
            getLookAndFeel().playAlertSound();
        }
        return true;
    }
    if(key == juce::KeyPress('x', juce::ModifierKeys::commandModifier, 0) || key == juce::KeyPress(juce::KeyPress::deleteKey, juce::ModifierKeys::shiftModifier, 0))
    {
        if(!cutSelection())
        {
            getLookAndFeel().playAlertSound();
        }
        return true;
    }
    if(key == juce::KeyPress('v', juce::ModifierKeys::commandModifier, 0) || key == juce::KeyPress(juce::KeyPress::insertKey, juce::ModifierKeys::shiftModifier, 0))
    {
        if(!pasteSelection())
        {
            getLookAndFeel().playAlertSound();
        }
        return true;
    }
    if(key == juce::KeyPress('d', juce::ModifierKeys::commandModifier, 0))
    {
        if(!duplicateSelection())
        {
            getLookAndFeel().playAlertSound();
        }
        return true;
    }
    if(key == juce::KeyPress('f', juce::ModifierKeys::commandModifier, 0))
    {
        mSearchField.grabKeyboardFocus();
        mSearchField.selectAll();
        return true;
    }
    auto const isNextKey = key == juce::KeyPress('g', juce::ModifierKeys::commandModifier, 0);
    auto const isPreviousKey = key == juce::KeyPress('g', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0) || key == juce::KeyPress(juce::KeyPress::returnKey, juce::ModifierKeys::shiftModifier, 0);
    if(isNextKey || isPreviousKey)
    {
        if(!selectSearchMatch(isNextKey ? SearchDirection::next : SearchDirection::previous))
        {
            getLookAndFeel().playAlertSound();
        }
        return true;
    }
    return false;
}

std::optional<size_t> Track::Result::Table::getSelectedChannel() const
{
    auto const index = mTabbedButtonBar.getCurrentTabIndex();
    if(index >= 0)
    {
        return static_cast<size_t>(index);
    }
    return {};
}

std::optional<size_t> Track::Result::Table::getPlayheadRow() const
{
    auto const channel = getSelectedChannel();
    if(!channel.has_value())
    {
        return {};
    }
    auto const time = Transport::Tools::getCurrentPlayhead(mTransportAccessor);
    auto const doGetIndex = [&](auto const& results) -> std::optional<size_t>
    {
        if(channel.value() >= results.size())
        {
            return {};
        }
        auto const& channelFrames = results.at(channel.value());
        if(channelFrames.empty())
        {
            return {};
        }
        using result_type = typename std::remove_const<typename std::remove_reference<decltype(channelFrames)>::type>::type;
        using data_type = typename result_type::value_type;
        auto const start = std::prev(std::upper_bound(std::next(channelFrames.cbegin()), channelFrames.cend(), time, Result::upper_cmp<data_type>));
        if(start == channelFrames.cend())
        {
            return {};
        }
        return static_cast<size_t>(std::distance(channelFrames.cbegin(), start));
    };

    auto const& results = mAccessor.getAttr<AttrType::results>();
    auto const access = results.getReadAccess();
    if(!static_cast<bool>(access))
    {
        return {};
    }
    if(auto markers = results.getMarkers())
    {
        return doGetIndex(*markers);
    }
    if(auto points = results.getPoints())
    {
        return doGetIndex(*points);
    }
    if(auto columns = results.getColumns())
    {
        return doGetIndex(*columns);
    }
    return {};
}

bool Track::Result::Table::deleteSelection()
{
    if(Tools::getFrameType(mAccessor) == Track::FrameType::vector)
    {
        return false;
    }

    auto const channel = getSelectedChannel();
    if(!channel.has_value())
    {
        return false;
    }

    auto& undoManager = mDirector.getUndoManager();
    auto const playhead = mTransportAccessor.getAttr<Transport::AttrType::startPlayhead>();
    auto const selection = mTransportAccessor.getAttr<Transport::AttrType::selection>();
    auto const preserveFullDuration = mDirector.isPreserveFullDurationWhenEditingEnabled();
    auto const endTime = mTimeZoomAccessor.getAttr<Zoom::AttrType::globalRange>().getEnd();
    undoManager.beginNewTransaction(juce::translate("Erase Frame(s)"));
    if(undoManager.perform(std::make_unique<Modifier::ActionErase>(mDirector.getSafeAccessorFn(), *channel, selection, preserveFullDuration, endTime).release()))
    {
        undoManager.perform(std::make_unique<Result::Modifier::FocusRestorer>(mDirector.getSafeAccessorFn()).release());
        undoManager.perform(std::make_unique<Transport::Action::Restorer>(mDirector.getSafeTransportZoomAccessorFn(), playhead, selection).release());
        return true;
    }
    return false;
}

bool Track::Result::Table::copySelection()
{
    if(Tools::getFrameType(mAccessor) == Track::FrameType::vector)
    {
        return false;
    }

    auto const channel = getSelectedChannel();
    if(!channel.has_value())
    {
        return false;
    }

    auto const selection = mTransportAccessor.getAttr<Transport::AttrType::selection>();
    auto copy = Modifier::copyFrames(mAccessor, channel.value(), selection);
    if(Modifier::isEmpty(copy))
    {
        return false;
    }
    mChannelData = std::move(copy);
    return true;
}

bool Track::Result::Table::cutSelection()
{
    if(copySelection())
    {
        return deleteSelection();
    }
    return false;
}

bool Track::Result::Table::pasteSelection()
{
    if(Tools::getFrameType(mAccessor) == Track::FrameType::vector)
    {
        return false;
    }

    auto const channel = getSelectedChannel();
    if(!channel.has_value())
    {
        return false;
    }

    if(Modifier::isEmpty(mChannelData))
    {
        return false;
    }

    auto& undoManager = mDirector.getUndoManager();
    auto const playhead = mTransportAccessor.getAttr<Transport::AttrType::startPlayhead>();
    auto const selection = mTransportAccessor.getAttr<Transport::AttrType::selection>();
    auto const preserveFullDuration = mDirector.isPreserveFullDurationWhenEditingEnabled();
    auto const endTime = mTimeZoomAccessor.getAttr<Zoom::AttrType::globalRange>().getEnd();
    undoManager.beginNewTransaction(juce::translate("Paste Frame(s)"));
    if(undoManager.perform(std::make_unique<Result::Modifier::ActionPaste>(mDirector.getSafeAccessorFn(), *channel, mChannelData, playhead, preserveFullDuration, endTime).release()))
    {
        undoManager.perform(std::make_unique<Result::Modifier::FocusRestorer>(mDirector.getSafeAccessorFn()).release());
        undoManager.perform(std::make_unique<Transport::Action::Restorer>(mDirector.getSafeTransportZoomAccessorFn(), playhead, selection).release());
        return true;
    }
    return true;
}

bool Track::Result::Table::duplicateSelection()
{
    if(Tools::getFrameType(mAccessor) == Track::FrameType::vector)
    {
        return false;
    }

    auto const channel = getSelectedChannel();
    if(!channel.has_value())
    {
        return false;
    }

    if(!copySelection())
    {
        return false;
    }

    if(Modifier::isEmpty(mChannelData))
    {
        return false;
    }

    auto& undoManager = mDirector.getUndoManager();
    auto const range = mTable.getSelectedRows().getTotalRange();
    auto const selectionEnd = Modifier::getTime(mAccessor, channel.value(), static_cast<size_t>(range.getEnd()));
    if(!selectionEnd.has_value())
    {
        return false;
    }
    auto const selection = mTransportAccessor.getAttr<Transport::AttrType::selection>();
    auto const preserveFullDuration = mDirector.isPreserveFullDurationWhenEditingEnabled();
    auto const endTime = mTimeZoomAccessor.getAttr<Zoom::AttrType::globalRange>().getEnd();
    mTransportAccessor.setAttr<Transport::AttrType::startPlayhead>(selectionEnd.value(), NotificationType::synchronous);
    undoManager.beginNewTransaction(juce::translate("Duplicate Frame(s)"));
    if(undoManager.perform(std::make_unique<Result::Modifier::ActionPaste>(mDirector.getSafeAccessorFn(), channel.value(), mChannelData, selectionEnd.value(), preserveFullDuration, endTime).release()))
    {
        undoManager.perform(std::make_unique<Result::Modifier::FocusRestorer>(mDirector.getSafeAccessorFn()).release());
        undoManager.perform(std::make_unique<Transport::Action::Restorer>(mDirector.getSafeTransportZoomAccessorFn(), selectionEnd.value(), selection.movedToStartAt(selectionEnd.value())).release());
        return true;
    }
    return false;
}

void Track::Result::Table::selectionUpdated()
{
    auto const channel = getSelectedChannel();
    if(!channel.has_value())
    {
        return;
    }

    juce::SparseSet<int> set;
    auto const fillSet = [&]()
    {
        auto const selection = mTransportAccessor.getAttr<Transport::AttrType::selection>();
        auto const doFillSet = [&](auto const& results)
        {
            if(channel.value() >= results.size())
            {
                return;
            }
            auto const& channelFrames = results.at(channel.value());
            if(channelFrames.empty())
            {
                return;
            }
            using result_type = typename std::remove_const<typename std::remove_reference<decltype(channelFrames)>::type>::type;
            using data_type = typename result_type::value_type;
            auto const start = std::lower_bound(channelFrames.cbegin(), channelFrames.cend(), selection.getStart(), Result::lower_cmp<data_type>);
            if(start == channelFrames.cend() || std::get<0_z>(*start) > selection.getEnd())
            {
                return;
            }
            auto const end = std::prev(std::upper_bound(std::next(start), channelFrames.cend(), selection.getEnd(), Result::upper_cmp<data_type>));
            auto const first = std::distance(channelFrames.cbegin(), start);
            auto const last = first + std::distance(start, end);
            set.addRange({static_cast<int>(first), static_cast<int>(last) + 1});
        };

        auto const& results = mAccessor.getAttr<AttrType::results>();
        auto const access = results.getReadAccess();
        if(!static_cast<bool>(access))
        {
            return;
        }
        if(auto markers = results.getMarkers())
        {
            doFillSet(*markers);
        }
        if(auto points = results.getPoints())
        {
            doFillSet(*points);
        }
        if(auto columns = results.getColumns())
        {
            doFillSet(*columns);
        }
    };
    fillSet();
    mTable.setSelectedRows(set, juce::NotificationType::dontSendNotification);
    mTable.repaint();
    updateSearchStatus();
}

void Track::Result::Table::updateSearchMatches()
{
    mSearchMatches.clear();
    auto const channel = getSelectedChannel();
    auto const query = mSearchField.getText().trim();
    if(query.isNotEmpty() && channel.has_value())
    {
        // The value matches if its number displayed in the table (rounded to 4 decimals) starts with the number of the query (e.g. 261 and 261.6 match 261.6256 but not 2610 or -261.6256)
        auto const unit = Tools::getUnit(mAccessor).trim();
        auto const number = unit.isNotEmpty() && query.endsWithIgnoreCase(unit) ? query.dropLastCharacters(unit.length()).trim() : query;
        auto const isNumber = number.containsOnly("0123456789.-+eE") && number.containsAnyOf("0123456789");
        auto const exponentIndex = number.indexOfAnyOf("eE");
        auto const mantissa = exponentIndex >= 0 ? number.substring(0, exponentIndex) : number;
        auto const decimalIndex = mantissa.indexOfChar('.');
        auto const numDecimals = decimalIndex >= 0 ? mantissa.length() - decimalIndex - 1 : 0;
        auto const exponent = exponentIndex >= 0 ? number.substring(exponentIndex + 1).getIntValue() : 0;
        auto const isNegative = number.startsWithChar('-');
        auto const step = std::pow(10.0, static_cast<double>(exponent - numDecimals));
        auto const queryStep = std::round(number.getDoubleValue() / step);
        auto const matchValue = [&](float value)
        {
            if(!isNumber)
            {
                return false;
            }
            auto const displayedValue = std::round(static_cast<double>(value) * 1.0e4) / 1.0e4;
            if((displayedValue < 0.0) != isNegative)
            {
                return false;
            }
            // The epsilon compensates the floating point errors of the division
            auto const valueStep = displayedValue / step;
            auto const epsilon = 1.0e-9 * std::max(1.0, std::abs(valueStep));
            return std::trunc(valueStep + std::copysign(epsilon, valueStep)) == queryStep;
        };

        auto const fillMatches = [&](auto const& results, auto const& match)
        {
            if(*channel >= results.size())
            {
                return;
            }
            auto const& channelFrames = results.at(*channel);
            for(auto index = 0_z; index < channelFrames.size(); ++index)
            {
                if(match(std::get<2_z>(channelFrames[index])))
                {
                    mSearchMatches.push_back(index);
                }
            }
        };

        auto const& results = mAccessor.getAttr<AttrType::results>();
        auto const access = results.getReadAccess();
        if(static_cast<bool>(access))
        {
            if(auto markers = results.getMarkers())
            {
                fillMatches(*markers, [&](std::string const& label)
                            {
                                return Tools::getSingleLineLabel(label).containsIgnoreCase(query);
                            });
            }
            else if(auto points = results.getPoints())
            {
                fillMatches(*points, [&](std::optional<float> const& value)
                            {
                                return value.has_value() && matchValue(*value);
                            });
            }
            else if(auto columns = results.getColumns())
            {
                fillMatches(*columns, [&](std::vector<float> const& values)
                            {
                                return std::any_of(values.cbegin(), values.cend(), matchValue);
                            });
            }
        }
    }
    mSearchPreviousButton.setEnabled(!mSearchMatches.empty());
    mSearchNextButton.setEnabled(!mSearchMatches.empty());
    updateSearchStatus();
}

void Track::Result::Table::updateSearchStatus()
{
    if(mSearchField.getText().trim().isEmpty())
    {
        mSearchStatus.setText({}, juce::NotificationType::dontSendNotification);
        return;
    }
    if(mSearchMatches.empty())
    {
        mSearchStatus.setText(juce::translate("No match"), juce::NotificationType::dontSendNotification);
        return;
    }
    // The position is the first matching entry in the selection or 0 if the selection doesn't contain any matching entry
    auto const selectedRange = mTable.getSelectedRows().getTotalRange();
    auto const position = [&]() -> size_t
    {
        if(selectedRange.isEmpty() || selectedRange.getStart() < 0)
        {
            return 0_z;
        }
        auto const it = std::lower_bound(mSearchMatches.cbegin(), mSearchMatches.cend(), static_cast<size_t>(selectedRange.getStart()));
        if(it == mSearchMatches.cend() || *it >= static_cast<size_t>(selectedRange.getEnd()))
        {
            return 0_z;
        }
        return static_cast<size_t>(std::distance(mSearchMatches.cbegin(), it)) + 1_z;
    }();
    mSearchStatus.setText(juce::String(position) + "/" + juce::String(mSearchMatches.size()), juce::NotificationType::dontSendNotification);
}

bool Track::Result::Table::selectSearchMatch(SearchDirection direction)
{
    if(mSearchMatches.empty())
    {
        return false;
    }
    auto const selectedRange = mTable.getSelectedRows().getTotalRange();
    auto const hasSelection = !selectedRange.isEmpty() && selectedRange.getStart() >= 0;
    auto const index = [&]() -> size_t
    {
        switch(direction)
        {
            case SearchDirection::first:
                return mSearchMatches.front();
            case SearchDirection::next:
            {
                auto const it = hasSelection ? std::lower_bound(mSearchMatches.cbegin(), mSearchMatches.cend(), static_cast<size_t>(selectedRange.getEnd())) : mSearchMatches.cbegin();
                return it != mSearchMatches.cend() ? *it : mSearchMatches.front();
            }
            case SearchDirection::previous:
            {
                auto const it = hasSelection ? std::lower_bound(mSearchMatches.cbegin(), mSearchMatches.cend(), static_cast<size_t>(selectedRange.getStart())) : mSearchMatches.cend();
                return it != mSearchMatches.cbegin() ? *std::prev(it) : mSearchMatches.back();
            }
        }
        return mSearchMatches.front();
    }();
    if(index >= static_cast<size_t>(getNumRows()))
    {
        return false;
    }
    mTable.selectRow(static_cast<int>(index));
    updateSearchStatus();
    return true;
}

ANALYSE_FILE_END
