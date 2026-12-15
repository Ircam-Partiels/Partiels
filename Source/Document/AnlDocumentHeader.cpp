#include "AnlDocumentHeader.h"
#include "AnlDocumentAudioReader.h"
#include "AnlDocumentTools.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Document::Header::Header(Director& director, juce::ApplicationCommandManager& commandManager)
: mDirector(director)
, mApplicationCommandManager(commandManager)
, mDocumentFileButton(ScalableImage::fromSvg(AnlIconsData::DocumentFile_svg, AnlIconsData::DocumentFile_svgSize))
, mReaderLayoutButton(ScalableImage::fromSvg(AnlIconsData::AudioLayer_svg, AnlIconsData::AudioLayer_svgSize))
, mInteractionBar(commandManager)
, mChannelsPlaybackButton(juce::translate("M / S"), juce::translate("Mute or solo the channels of the audio files layout during the playback"))
, mTransportDisplay(mAccessor.getAcsr<AcsrType::transport>(), mAccessor.getAcsr<AcsrType::timeZoom>(), commandManager)
, mTransportSelectionInfo(mAccessor.getAcsr<AcsrType::transport>(), mAccessor.getAcsr<AcsrType::timeZoom>())
, mOscButton(juce::translate("OSC"), juce::translate("Show OSC Settings"))
, mBubbleTooltipButton(ScalableImage::fromSvg(AnlIconsData::Bubble_svg, AnlIconsData::Bubble_svgSize))
{
    addAndMakeVisible(mReaderLayoutButton);
    addAndMakeVisible(mDocumentFileButton);
    addAndMakeVisible(mInteractionBar);
    addAndMakeVisible(mChannelsPlaybackButton);
    addAndMakeVisible(mTransportDisplay);
    addAndMakeVisible(mTransportSelectionInfo);
    addAndMakeVisible(mOscButton);
    addAndMakeVisible(mBubbleTooltipButton);

    mDocumentFileButton.setWantsKeyboardFocus(false);
    mDocumentFileButton.setPadding(3);
    mDocumentFileButton.onClick = [this]()
    {
        mAccessor.sendSignal(SignalType::showDocumentFilePanel, {}, NotificationType::synchronous);
    };
    mDocumentFileButton.setTooltip(juce::translate("Show document file panel"));

    mReaderLayoutButton.setWantsKeyboardFocus(false);
    mReaderLayoutButton.setPadding(3);
    mReaderLayoutButton.onClick = [this]()
    {
        mAccessor.sendSignal(SignalType::showReaderLayoutPanel, {}, NotificationType::synchronous);
    };

    mChannelsPlaybackButton.setWantsKeyboardFocus(false);
    mChannelsPlaybackButton.getProperties().set("Outlined", true);
    mChannelsPlaybackButton.onClick = [this]()
    {
        showChannelsPlaybackMenu();
    };

    mOscButton.getProperties().set("Outlined", true);
    mOscButton.setCommandToTrigger(&mApplicationCommandManager, ApplicationCommandIDs::helpOpenOscSettings, true);

    mBubbleTooltipButton.setClickingTogglesState(true);
    mBubbleTooltipButton.setPadding(2);
    mBubbleTooltipButton.onClick = [this]()
    {
        mApplicationCommandManager.invokeDirectly(ApplicationCommandIDs::viewInfoBubble, true);
    };

    mListener.onAttrChanged = [&](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::reader:
            {
                auto const result = createAudioFormatReader(acsr, mDirector.getAudioFormatManager());
                auto const alertMessage = std::get<1>(result).joinIntoString("");
                if(alertMessage.isEmpty())
                {
                    mReaderLayoutButton.setImages(ScalableImage::fromSvg(AnlIconsData::AudioLayer_svg, AnlIconsData::AudioLayer_svgSize));
                    mReaderLayoutButton.setTooltip(juce::translate("Show audio files layout panel"));
                }
                else
                {
                    mReaderLayoutButton.setImages(ScalableImage::fromSvg(AnlIconsData::Alert_svg, AnlIconsData::Alert_svgSize));
                    mReaderLayoutButton.setTooltip(alertMessage);
                }
                updateChannelsPlaybackButton();
            }
            break;
            case AttrType::mutedChannels:
            case AttrType::soloedChannels:
            {
                updateChannelsPlaybackButton();
            }
            break;
            case AttrType::path:
            case AttrType::grid:
            case AttrType::autoresize:
            case AttrType::layout:
            case AttrType::viewport:
            case AttrType::samplerate:
            case AttrType::channels:
            case AttrType::editMode:
            case AttrType::interactionMode:
            case AttrType::navigationTool:
            case AttrType::editionTool:
            case AttrType::description:
                break;
        }
    };

    mApplicationCommandManager.addListener(this);
    applicationCommandListChanged();
    mAccessor.addListener(mListener, NotificationType::synchronous);
    setSize(200, 48);
}

Document::Header::~Header()
{
    mAccessor.removeListener(mListener);
    mApplicationCommandManager.removeListener(this);
}

void Document::Header::resized()
{
    static auto constexpr spaceWidth = 4;
    static auto constexpr buttonHeight = 30;
    static auto constexpr transportDisplayWidth = 344;
    static auto constexpr transportDisplayHeight = 40;
    static auto constexpr rightButtonSize = 20;
    static auto constexpr selectionInfoWidth = 164;
    static auto constexpr textButtonColumnWidth = 44;
    static auto constexpr textButtonWidth = 40;
    static auto constexpr textButtonHeight = 16;
    static auto constexpr textButtonSpace = 6;
    // The interaction bar is reserved with its compact layout and enlarged at the end if the width is large enough
    auto interactionBarWidth = InteractionBar::getRequiredWidth(InteractionBar::Layout::compact, buttonHeight);
    auto const rightButtonColumnWidth = 24 + getLookAndFeel().getDefaultScrollbarWidth();

    // The components are displayed by order of priority if the width is not large enough (with a minimum space between them)
    auto const minimumSpace = spaceWidth * 2;
    auto remainingWidth = getWidth() - minimumSpace;
    auto const reserve = [&](juce::Component& component, int width)
    {
        auto const isVisible = remainingWidth >= width + minimumSpace;
        if(isVisible)
        {
            remainingWidth -= width + minimumSpace;
        }
        component.setVisible(isVisible);
        return isVisible;
    };
    reserve(mTransportDisplay, transportDisplayWidth);
    reserve(mDocumentFileButton, buttonHeight);
    reserve(mReaderLayoutButton, buttonHeight);
    reserve(mInteractionBar, interactionBarWidth);
    reserve(mBubbleTooltipButton, rightButtonColumnWidth);
    reserve(mTransportSelectionInfo, selectionInfoWidth);
    auto const hasTextButtonColumn = remainingWidth >= textButtonColumnWidth + minimumSpace;
    mOscButton.setVisible(hasTextButtonColumn);
    mChannelsPlaybackButton.setVisible(hasTextButtonColumn);
    if(hasTextButtonColumn)
    {
        remainingWidth -= textButtonColumnWidth + minimumSpace;
    }
    if(mInteractionBar.isVisible())
    {
        for(auto const layout : {InteractionBar::Layout::tools, InteractionBar::Layout::modes})
        {
            auto const layoutWidth = InteractionBar::getRequiredWidth(layout, buttonHeight);
            if(remainingWidth >= layoutWidth - interactionBarWidth)
            {
                remainingWidth -= layoutWidth - interactionBarWidth;
                interactionBarWidth = layoutWidth;
                break;
            }
        }
    }

    auto bounds = getLocalBounds();

    // The button is aligned with the magnetize button of the document section (same column and size) and centered vertically
    if(mBubbleTooltipButton.isVisible())
    {
        mBubbleTooltipButton.setBounds(bounds.removeFromRight(rightButtonColumnWidth).withSizeKeepingCentre(rightButtonSize, rightButtonSize));
    }
    bounds.removeFromRight(spaceWidth);
    if(mTransportSelectionInfo.isVisible())
    {
        mTransportSelectionInfo.setBounds(bounds.removeFromRight(selectionInfoWidth));
        bounds.removeFromRight(minimumSpace);
    }

    bounds.removeFromLeft(minimumSpace);
    for(auto* button : {&mDocumentFileButton, &mReaderLayoutButton})
    {
        if(button->isVisible())
        {
            button->setBounds(bounds.removeFromLeft(buttonHeight).withSizeKeepingCentre(buttonHeight, buttonHeight));
            bounds.removeFromLeft(spaceWidth);
        }
    }

    // The transport display (followed by the column of the OSC and channels playback buttons) and the interaction bar
    // are distributed with equal spaces between the left and right components
    auto const hasTransport = mTransportDisplay.isVisible();
    auto const hasInteractionBar = mInteractionBar.isVisible();
    auto const transportWidth = (hasTransport ? transportDisplayWidth : 0) + (hasTextButtonColumn ? textButtonColumnWidth + (hasTransport ? spaceWidth : 0) : 0);
    auto const usedWidth = transportWidth + (hasInteractionBar ? interactionBarWidth : 0);
    auto const numSpaces = 1 + (transportWidth > 0 ? 1 : 0) + (hasInteractionBar ? 1 : 0);
    auto const space = std::max((bounds.getWidth() - usedWidth) / numSpaces, 0);
    if(transportWidth > 0)
    {
        bounds.removeFromLeft(space);
        auto transportBounds = bounds.removeFromLeft(transportWidth);
        if(hasTransport)
        {
            mTransportDisplay.setBounds(transportBounds.removeFromLeft(transportDisplayWidth).withSizeKeepingCentre(transportDisplayWidth, transportDisplayHeight));
            transportBounds.removeFromLeft(spaceWidth);
        }
        // The OSC button and the channels playback button are stacked, centered vertically and aligned on the transport display
        if(hasTextButtonColumn)
        {
            auto textButtonColumn = transportBounds.removeFromLeft(textButtonWidth).withSizeKeepingCentre(textButtonWidth, textButtonHeight * 2 + textButtonSpace);
            mOscButton.setBounds(textButtonColumn.removeFromTop(textButtonHeight));
            mChannelsPlaybackButton.setBounds(textButtonColumn.removeFromBottom(textButtonHeight));
        }
    }
    if(hasInteractionBar)
    {
        bounds.removeFromLeft(space);
        mInteractionBar.setBounds(bounds.removeFromLeft(interactionBarWidth).withSizeKeepingCentre(interactionBarWidth, buttonHeight));
    }
}

Document::Header::ChannelPlaybackItem::ChannelPlaybackItem(Accessor& accessor, std::optional<size_t> index, juce::String const& name)
: juce::PopupMenu::CustomComponent(false)
, mAccessor(accessor)
, mIndex(index)
, mName(name)
{
    auto const setupButton = [this](juce::TextButton& button, juce::Colour const& onColour, juce::String const& tooltip)
    {
        button.setWantsKeyboardFocus(false);
        button.setClickingTogglesState(false);
        button.setColour(juce::TextButton::ColourIds::buttonOnColourId, onColour);
        button.setColour(juce::TextButton::ColourIds::textColourOnId, juce::Colours::black);
        button.setTooltip(tooltip);
        addAndMakeVisible(button);
    };
    setupButton(mMuteButton, juce::Colour(0xffe8a33d), mIndex.has_value() ? juce::translate("Mute or unmute the channel during the playback") : juce::translate("Mute or unmute all the channels during the playback"));
    setupButton(mSoloButton, juce::Colour(0xffe6d94a), mIndex.has_value() ? juce::translate("Solo or unsolo the channel during the playback") : juce::translate("Solo or unsolo all the channels during the playback"));

    mMuteButton.onClick = [this]()
    {
        mAccessor.setAttr<AttrType::mutedChannels>(toggle(mAccessor.getAttr<AttrType::mutedChannels>()), NotificationType::synchronous);
    };
    mSoloButton.onClick = [this]()
    {
        mAccessor.setAttr<AttrType::soloedChannels>(toggle(mAccessor.getAttr<AttrType::soloedChannels>()), NotificationType::synchronous);
    };

    mListener.onAttrChanged = [this]([[maybe_unused]] Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::reader:
            case AttrType::mutedChannels:
            case AttrType::soloedChannels:
            {
                update();
            }
            break;
            case AttrType::layout:
            case AttrType::viewport:
            case AttrType::path:
            case AttrType::grid:
            case AttrType::autoresize:
            case AttrType::samplerate:
            case AttrType::channels:
            case AttrType::editMode:
            case AttrType::interactionMode:
            case AttrType::navigationTool:
            case AttrType::editionTool:
            case AttrType::description:
                break;
        }
    };
    mAccessor.addListener(mListener, NotificationType::synchronous);
}

Document::Header::ChannelPlaybackItem::~ChannelPlaybackItem()
{
    mAccessor.removeListener(mListener);
}

void Document::Header::ChannelPlaybackItem::getIdealSize(int& idealWidth, int& idealHeight)
{
    static auto constexpr buttonsWidth = 2 * 22 + 8;
    idealHeight = 24;
    auto const font = getLookAndFeel().getPopupMenuFont();
    auto const textOffset = static_cast<int>(std::round(static_cast<float>(idealHeight) / 1.3f)) + 1;
    idealWidth = textOffset + juce::GlyphArrangement::getStringWidthInt(font, mName) + 12 + buttonsWidth;
}

juce::Rectangle<int> Document::Header::ChannelPlaybackItem::getTextBounds() const
{
    // The text is aligned with the text of the standard items of the menu
    auto bounds = getLocalBounds().reduced(1);
    bounds.removeFromLeft(static_cast<int>(std::round(static_cast<float>(bounds.getHeight()) / 1.3f)));
    return bounds.withRight(mMuteButton.getX() - 4);
}

void Document::Header::ChannelPlaybackItem::resized()
{
    auto bounds = getLocalBounds().withTrimmedRight(4);
    mSoloButton.setBounds(bounds.removeFromRight(22).withSizeKeepingCentre(20, 18));
    bounds.removeFromRight(4);
    mMuteButton.setBounds(bounds.removeFromRight(22).withSizeKeepingCentre(20, 18));
}

bool Document::Header::ChannelPlaybackItem::isToggled(std::set<size_t> const& indices) const
{
    if(mIndex.has_value())
    {
        return indices.count(*mIndex) > 0_z;
    }
    auto const numChannels = mAccessor.getAttr<AttrType::reader>().size();
    for(auto index = 0_z; index < numChannels; ++index)
    {
        if(indices.count(index) == 0_z)
        {
            return false;
        }
    }
    return numChannels > 0_z;
}

std::set<size_t> Document::Header::ChannelPlaybackItem::toggle(std::set<size_t> indices) const
{
    if(mIndex.has_value())
    {
        if(indices.erase(*mIndex) == 0_z)
        {
            indices.insert(*mIndex);
        }
        return indices;
    }
    if(isToggled(indices))
    {
        return {};
    }
    auto const numChannels = mAccessor.getAttr<AttrType::reader>().size();
    for(auto index = 0_z; index < numChannels; ++index)
    {
        indices.insert(index);
    }
    return indices;
}

void Document::Header::ChannelPlaybackItem::paint(juce::Graphics& g)
{
    // The name is dimmed when the channel is not audible (muted or another channel is soloed)
    auto const isAudible = !mIndex.has_value() || Tools::isChannelAudible(mAccessor, *mIndex);
    auto const textColour = findColour(juce::PopupMenu::ColourIds::textColourId);
    g.setColour(isAudible ? textColour : textColour.withMultipliedAlpha(0.4f));
    g.setFont(getLookAndFeel().getPopupMenuFont());
    g.drawFittedText(mName, getTextBounds(), juce::Justification::centredLeft, 1);
}

void Document::Header::ChannelPlaybackItem::update()
{
    mMuteButton.setToggleState(isToggled(mAccessor.getAttr<AttrType::mutedChannels>()), juce::NotificationType::dontSendNotification);
    mSoloButton.setToggleState(isToggled(mAccessor.getAttr<AttrType::soloedChannels>()), juce::NotificationType::dontSendNotification);
    repaint();
}

void Document::Header::showChannelsPlaybackMenu()
{
    auto const& layouts = mAccessor.getAttr<AttrType::reader>();
    if(layouts.empty())
    {
        return;
    }

    auto const getLayoutName = [&](size_t index)
    {
        auto const& layout = layouts[index];
        auto const channelName = [&]() -> juce::String
        {
            switch(layout.channel)
            {
                case AudioFileLayout::ChannelLayout::all:
                    return juce::translate("All");
                case AudioFileLayout::ChannelLayout::mono:
                    return juce::translate("Mono");
                default:
                    return juce::String(layout.channel + 1);
            }
        }();
        return juce::String(index + 1_z) + ". " + layout.file.getFileName() + " [" + channelName + "]";
    };

    juce::PopupMenu menu;
    for(auto index = 0_z; index < layouts.size(); ++index)
    {
        auto const name = getLayoutName(index);
        menu.addCustomItem(static_cast<int>(index) + 1, std::make_unique<ChannelPlaybackItem>(mAccessor, index, name), nullptr, name);
    }
    menu.addSeparator();
    auto const allName = juce::translate("All");
    menu.addCustomItem(static_cast<int>(layouts.size()) + 1, std::make_unique<ChannelPlaybackItem>(mAccessor, std::nullopt, allName), nullptr, allName);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(mChannelsPlaybackButton).withDeletionCheck(*this));
}

void Document::Header::updateChannelsPlaybackButton()
{
    auto const numChannels = mAccessor.getAttr<AttrType::reader>().size();
    mChannelsPlaybackButton.setEnabled(numChannels > 0_z);
}

void Document::Header::colourChanged()
{
    Utils::notifyListener(mApplicationCommandManager, *this, {ApplicationCommandIDs::transportOscConnected});
}

void Document::Header::applicationCommandInvoked(juce::ApplicationCommandTarget::InvocationInfo const& info)
{
    switch(info.commandID)
    {
        case ApplicationCommandIDs::viewInfoBubble:
            mBubbleTooltipButton.setToggleState(info.commandFlags & juce::ApplicationCommandInfo::CommandFlags::isTicked, juce::NotificationType::dontSendNotification);
            break;
        case ApplicationCommandIDs::transportOscConnected:
            // The colour is removed when disconnected so the button uses the colour of the look and feel again
            if(info.commandFlags & juce::ApplicationCommandInfo::CommandFlags::isTicked)
            {
                mOscButton.setColour(juce::TextButton::ColourIds::buttonColourId, juce::Colours::green);
            }
            else
            {
                mOscButton.removeColour(juce::TextButton::ColourIds::buttonColourId);
            }
            break;
        default:
            break;
    }
}

void Document::Header::applicationCommandListChanged()
{
    mBubbleTooltipButton.setTooltip(Utils::getCommandDescriptionWithKey(mApplicationCommandManager, ApplicationCommandIDs::viewInfoBubble));
    Utils::notifyListener(mApplicationCommandManager, *this, {ApplicationCommandIDs::viewInfoBubble, ApplicationCommandIDs::transportOscConnected});
}

ANALYSE_FILE_END
