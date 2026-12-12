#include "AnlTrackThumbnail.h"
#include "AnlTrackSection.h"
#include "AnlTrackTooltip.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Track::Thumbnail::Thumbnail(Director& director, Zoom::Accessor& timeZoomAccessor, Transport::Accessor& transportAcsr, PresetList::Accessor& presetListAcsr, juce::ApplicationCommandManager& commandManager)
: mDirector(director)
, mTimeZoomAccessor(timeZoomAccessor)
, mTransportAccessor(transportAcsr)
, mPropertyPanel(mDirector, presetListAcsr)
, mSlice(mAccessor, mTransportAccessor, commandManager)
, mPropertiesButton(ScalableImage::fromSvg(AnlIconsData::Settings_svg, AnlIconsData::Settings_svgSize))
, mResultsButton(ScalableImage::fromSvg(AnlIconsData::Sheetspread_svg, AnlIconsData::Sheetspread_svgSize))
, mSliceButton(ScalableImage::fromSvg(AnlIconsData::Slice_svg, AnlIconsData::Slice_svgSize))
{
    addAndMakeVisible(mPropertiesButton);
    addAndMakeVisible(mResultsButton);
    addAndMakeVisible(mSliceButton);
    addAndMakeVisible(mStateButton);

    mPropertiesButton.setWantsKeyboardFocus(false);
    mResultsButton.setWantsKeyboardFocus(false);
    mSliceButton.setWantsKeyboardFocus(false);
    mStateButton.setWantsKeyboardFocus(false);

    mSliceButton.setTooltip(juce::translate("Show the instant results in a window"));
    mSliceButton.onClick = [&]()
    {
        if(juce::ModifierKeys::getCurrentModifiers().isShiftDown())
        {
            return;
        }
        auto const center = mSliceButton.getScreenBounds().getCentre();
        mSliceWindowContainer.showAt(*this, {static_cast<float>(center.x), static_cast<float>(center.y - 40)});
    };

    mResultsButton.setTooltip(juce::translate("Edit the track results"));
    mResultsButton.onClick = [&]()
    {
        if(juce::ModifierKeys::getCurrentModifiers().isShiftDown())
        {
            return;
        }
        auto var = std::make_unique<juce::DynamicObject>();
        auto const center = mResultsButton.getScreenBounds().getCentre();
        var->setProperty("x", center.x);
        var->setProperty("y", center.y - 40);
        mAccessor.sendSignal(SignalType::showTable, var.release(), NotificationType::synchronous);
    };

    mPropertiesButton.setTooltip(juce::translate("Show the track properties"));
    mPropertiesButton.onClick = [&]()
    {
        if(juce::ModifierKeys::getCurrentModifiers().isShiftDown())
        {
            return;
        }
        auto var = std::make_unique<juce::DynamicObject>();
        auto const center = mPropertiesButton.getScreenBounds().getCentre();
        var->setProperty("x", center.x);
        var->setProperty("y", center.y - 40);
        mAccessor.sendSignal(SignalType::showProperties, var.release(), NotificationType::synchronous);
    };

    mListener.onAttrChanged = [&](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::description:
            {
                setTooltip(Tools::getInfoTooltip(acsr));
                resized();
                repaint();
            }
            break;
            case AttrType::file:
            case AttrType::name:
            {
                setTooltip(Tools::getInfoTooltip(acsr));
                repaint();
            }
            break;
            case AttrType::focused:
            {
                repaint();
            }
            break;
            case AttrType::processing:
            case AttrType::warnings:
            case AttrType::results:
            {
                resized();
                repaint();
            }
            break;
            case AttrType::key:
            case AttrType::inputs:
            case AttrType::useInputResultsExtraThresholds:
            case AttrType::state:
            case AttrType::fileDescription:
            case AttrType::voiceLink:
            case AttrType::voiceCounts:
            case AttrType::edit:
            case AttrType::graphics:
            case AttrType::identifier:
            case AttrType::height:
            case AttrType::graphicsSettings:
            case AttrType::channelsLayout:
            case AttrType::showInGroup:
            case AttrType::oscIdentifier:
            case AttrType::sendViaOsc:
            case AttrType::zoomValueMode:
            case AttrType::zoomLink:
            case AttrType::zoomAcsr:
            case AttrType::extraThresholds:
            case AttrType::grid:
            case AttrType::pitchNotation:
            case AttrType::sampleRate:
            case AttrType::zoomLogScale:
                break;
        }
    };

    mReceiver.onSignal = [&]([[maybe_unused]] Accessor const& acsr, SignalType signal, juce::var value)
    {
        switch(signal)
        {
            case SignalType::showProperties:
            {
                auto const x = static_cast<float>(value.getProperty("x", 0.0));
                auto const y = static_cast<float>(value.getProperty("y", 0.0));
                mPropertyWindowContainer.showAt(*this, {x, y});
            }
            break;
            case SignalType::showTable:
            {
                auto const x = static_cast<float>(value.getProperty("x", 0.0));
                auto const y = static_cast<float>(value.getProperty("y", 0.0));
                mResultsWindowContainer.showAt(*this, {x, y});
            }
            break;
        }
    };

    mAccessor.addListener(mListener, NotificationType::synchronous);
    mAccessor.addReceiver(mReceiver);
    setMouseCursor(juce::MouseCursor::DraggingHandCursor);
}

Track::Thumbnail::~Thumbnail()
{
    mAccessor.removeReceiver(mReceiver);
    mAccessor.removeListener(mListener);
}

void Track::Thumbnail::showMenu()
{
    juce::WeakReference<juce::Component> safePointer(this);
    auto const sendSignal = [=, this](SignalType signal)
    {
        if(safePointer.get() == nullptr)
        {
            return;
        }
        auto var = std::make_unique<juce::DynamicObject>();
        auto const position = juce::Desktop::getInstance().getMousePosition();
        var->setProperty("x", position.x);
        var->setProperty("y", position.y - 40);
        mAccessor.sendSignal(signal, var.release(), NotificationType::synchronous);
    };
    juce::PopupMenu menu;
    menu.addSectionHeader(mAccessor.getAttr<AttrType::name>());
    menu.addItem(juce::translate("Properties"), [=]()
                 {
                     sendSignal(SignalType::showProperties);
                 });
    menu.addItem(juce::translate("Table Results"), [=]()
                 {
                     sendSignal(SignalType::showTable);
                 });
    if(Slice::isSupported(mAccessor))
    {
        menu.addItem(juce::translate("Instant Results"), [=, this]()
                     {
                         if(safePointer.get() == nullptr)
                         {
                             return;
                         }
                         auto const position = juce::Desktop::getInstance().getMousePosition().toFloat();
                         mSliceWindowContainer.showAt(*this, {position.x, position.y - 40.0f});
                     });
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition());
}

void Track::Thumbnail::resized()
{
    auto bounds = getLocalBounds();
    auto constexpr separator = 2;

    auto const layoutButton = [&](juce::Component& component)
    {
        component.setVisible(bounds.getHeight() >= bounds.getWidth());
        if(component.isVisible())
        {
            component.setBounds(bounds.removeFromBottom(bounds.getWidth()).reduced(separator));
        }
    };

    bounds.removeFromTop(bounds.getWidth());
    if(mStateButton.isProcessingOrRendering() || mStateButton.hasWarning())
    {
        layoutButton(mStateButton);
    }
    else
    {
        mStateButton.setVisible(false);
    }
    layoutButton(mPropertiesButton);
    layoutButton(mResultsButton);
    if(Slice::isSupported(mAccessor))
    {
        layoutButton(mSliceButton);
    }
    else
    {
        mSliceButton.setVisible(false);
    }
}

void Track::Thumbnail::paint(juce::Graphics& g)
{
    auto constexpr separator = 2;
    auto constexpr rotation = -1.5707963268f;

    auto const focused = Tools::isSelected(mAccessor, true);
    g.setColour(findColour(ColourIds::backgroundColourId).contrasting(focused ? 0.1f : 0.0f));
    g.fillRoundedRectangle(getLocalBounds().toFloat(), LookAndFeel::cornerSize);

    auto const width = getWidth();
    auto const height = getHeight();
    auto const numElements = static_cast<int>(mStateButton.isVisible()) + static_cast<int>(mResultsButton.isVisible()) + static_cast<int>(mSliceButton.isVisible()) + static_cast<int>(mPropertiesButton.isVisible());
    auto const bottom = height - numElements * (width + separator) - (numElements > 0 ? 0 : separator);
    if(bottom <= 0)
    {
        return;
    }
    g.setColour(findColour(ColourIds::textColourId));
    g.addTransform(juce::AffineTransform::rotation(rotation, 0.0f, static_cast<float>(bottom)));
    g.drawFittedText(mAccessor.getAttr<AttrType::name>(), 0, bottom, bottom, width, juce::Justification::centredLeft, 1, 1.0f);
}

void Track::Thumbnail::mouseMove(juce::MouseEvent const& event)
{
    setMouseCursor(event.mods.isCtrlDown() ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
}

void Track::Thumbnail::mouseDown(juce::MouseEvent const& event)
{
    mouseMove(event);
    if(event.mods.isPopupMenu())
    {
        showMenu();
        return;
    }
    beginDragAutoRepeat(5);
}

void Track::Thumbnail::mouseDrag(juce::MouseEvent const& event)
{
    mouseMove(event);
    if(event.mods.isPopupMenu())
    {
        return;
    }
    if((event.eventTime - event.mouseDownTime).inMilliseconds() < static_cast<juce::int64>(200))
    {
        return;
    }
    auto* dragContainer = juce::DragAndDropContainer::findParentDragContainerFor(this);
    auto* parent = findParentComponentOfClass<Section>();
    MiscWeakAssert(dragContainer != nullptr && parent != nullptr);
    if(dragContainer != nullptr && !dragContainer->isDragAndDropActive() && parent != nullptr)
    {
        auto const p = -event.getMouseDownPosition();
        dragContainer->startDragging(DraggableTable::createDescription(event, "Track", mAccessor.getAttr<AttrType::identifier>(), parent->getHeight()), parent, juce::ScaledImage{}, true, &p, &event.source);
    }
}

void Track::Thumbnail::mouseUp(juce::MouseEvent const& event)
{
    mouseMove(event);
}

ANALYSE_FILE_END
