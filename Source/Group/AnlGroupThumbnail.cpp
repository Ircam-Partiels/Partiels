#include "AnlGroupThumbnail.h"
#include "AnlGroupStretchableSection.h"
#include <AnlIconsData.h>

ANALYSE_FILE_BEGIN

Group::Thumbnail::Thumbnail(Director& director, Transport::Accessor& transportAcsr, juce::ApplicationCommandManager& commandManager)
: mDirector(director)
, mSlice(mAccessor, transportAcsr, commandManager)
, mPropertiesButton(ScalableImage::fromSvg(AnlIconsData::Settings_svg, AnlIconsData::Settings_svgSize))
, mResultsButton(ScalableImage::fromSvg(AnlIconsData::Sheetspread_svg, AnlIconsData::Sheetspread_svgSize))
, mSliceButton(ScalableImage::fromSvg(AnlIconsData::Slice_svg, AnlIconsData::Slice_svgSize))
, mExpandButton(ScalableImage::fromSvg(AnlIconsData::Expand_svg, AnlIconsData::Expand_svgSize))
, mLayoutNotifier(mAccessor, [this]()
                  {
                      resized();
                      repaint();
                  },
                  {Track::AttrType::identifier, Track::AttrType::description, Track::AttrType::results, Track::AttrType::showInGroup})
{
    addAndMakeVisible(mPropertiesButton);
    addAndMakeVisible(mResultsButton);
    addAndMakeVisible(mSliceButton);
    addAndMakeVisible(mStateButton);
    addAndMakeVisible(mExpandButton);

    mPropertiesButton.setWantsKeyboardFocus(false);
    mResultsButton.setWantsKeyboardFocus(false);
    mSliceButton.setWantsKeyboardFocus(false);
    mStateButton.setWantsKeyboardFocus(false);
    mExpandButton.setWantsKeyboardFocus(false);

    mPropertiesButton.setTooltip(juce::translate("Show group or track properties"));
    mResultsButton.setTooltip(juce::translate("Show the track results"));
    mExpandButton.setTooltip(juce::translate("Expand the tracks"));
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

    mExpandButton.onClick = [&]()
    {
        if(juce::ModifierKeys::getCurrentModifiers().isShiftDown())
        {
            return;
        }
        mAccessor.setAttr<AttrType::expanded>(!mAccessor.getAttr<AttrType::expanded>(), NotificationType::synchronous);
    };

    mResultsButton.onClick = [&]()
    {
        if(juce::ModifierKeys::getCurrentModifiers().isShiftDown())
        {
            return;
        }
        juce::PopupMenu menu;
        fillResultsMenu(menu);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(mResultsButton));
    };

    mPropertiesButton.onClick = [this]()
    {
        if(juce::ModifierKeys::getCurrentModifiers().isShiftDown())
        {
            return;
        }
        juce::PopupMenu menu;
        fillPropertiesMenu(menu);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(mPropertiesButton));
    };

    mListener.onAttrChanged = [&](Group::Accessor const& acsr, AttrType const attribute)
    {
        switch(attribute)
        {
            case AttrType::identifier:
            case AttrType::height:
            case AttrType::colour:
            case AttrType::referenceid:
                break;
            case AttrType::layout:
            case AttrType::tracks:
            {
                mExpandButton.setEnabled(!acsr.getAttr<AttrType::layout>().empty());
                mResultsButton.setEnabled(!acsr.getAttr<AttrType::layout>().empty());
            }
            break;
            case AttrType::focused:
            {
                repaint();
            }
            break;
            case AttrType::name:
            {
                setTooltip(acsr.getAttr<AttrType::name>());
                repaint();
            }
            break;
            case AttrType::expanded:
            {
                if(acsr.getAttr<AttrType::expanded>())
                {
                    mExpandButton.setImages(ScalableImage::fromSvg(AnlIconsData::Expand_svg, AnlIconsData::Expand_svgSize));
                    mExpandButton.setTooltip(juce::translate("Shrink the tracks"));
                }
                else
                {
                    mExpandButton.setImages(ScalableImage::fromSvg(AnlIconsData::Shrink_svg, AnlIconsData::Shrink_svgSize));
                    mExpandButton.setTooltip(juce::translate("Expand the tracks"));
                }
            }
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
        }
    };

    mStateButton.onStateChanged = [this]()
    {
        resized();
        repaint();
    };

    mAccessor.addListener(mListener, NotificationType::synchronous);
    mAccessor.addReceiver(mReceiver);
    setMouseCursor(juce::MouseCursor::DraggingHandCursor);
}

Group::Thumbnail::~Thumbnail()
{
    mAccessor.removeReceiver(mReceiver);
    mAccessor.removeListener(mListener);
}

void Group::Thumbnail::showMenu()
{
    juce::PopupMenu propertiesMenu;
    fillPropertiesMenu(propertiesMenu);
    juce::PopupMenu resultsMenu;
    fillResultsMenu(resultsMenu);

    juce::PopupMenu menu;
    menu.addSectionHeader(mAccessor.getAttr<AttrType::name>());
    menu.addSubMenu(juce::translate("Properties"), propertiesMenu);
    menu.addSubMenu(juce::translate("Table Results"), resultsMenu, resultsMenu.getNumItems() > 0);
    if(Slice::isSupported(mAccessor))
    {
        juce::WeakReference<juce::Component> safePointer(this);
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

void Group::Thumbnail::fillResultsMenu(juce::PopupMenu& menu)
{
    juce::WeakReference<juce::Component> safePointer(this);
    auto const layout = mAccessor.getAttr<AttrType::layout>();
    for(auto const& identifier : layout)
    {
        auto trackAcsr = Tools::getTrackAcsr(mAccessor, identifier);
        if(trackAcsr.has_value())
        {
            auto const trackName = trackAcsr->get().getAttr<Track::AttrType::name>();
            menu.addItem(juce::translate("Track results: TRACKNAME").replace("TRACKNAME", trackName), [=, this]
                         {
                             if(safePointer.get() == nullptr)
                             {
                                 return;
                             }
                             auto var = std::make_unique<juce::DynamicObject>();
                             auto const position = juce::Desktop::getInstance().getMousePosition();
                             var->setProperty("x", position.x);
                             var->setProperty("y", position.y - 40);
                             auto trackAcsrRef = Tools::getTrackAcsr(mAccessor, identifier);
                             if(trackAcsrRef.has_value())
                             {
                                 trackAcsrRef.value().get().sendSignal(Track::SignalType::showTable, var.release(), NotificationType::synchronous);
                             }
                         });
        }
    }
}

void Group::Thumbnail::fillPropertiesMenu(juce::PopupMenu& menu)
{
    juce::WeakReference<juce::Component> safePointer(this);
    menu.addItem(juce::translate("Group properties"), [=, this]()
                 {
                     if(safePointer.get() == nullptr)
                     {
                         return;
                     }
                     auto var = std::make_unique<juce::DynamicObject>();
                     auto const position = juce::Desktop::getInstance().getMousePosition();
                     var->setProperty("x", position.x);
                     var->setProperty("y", position.y - 40);
                     mAccessor.sendSignal(SignalType::showProperties, var.release(), NotificationType::synchronous);
                 });
    auto const layout = mAccessor.getAttr<AttrType::layout>();
    for(auto const& identifier : layout)
    {
        auto trackAcsr = Tools::getTrackAcsr(mAccessor, identifier);
        if(trackAcsr.has_value())
        {
            auto const trackName = trackAcsr->get().getAttr<Track::AttrType::name>();
            menu.addItem(juce::translate("Track properties: TRACKNAME").replace("TRACKNAME", trackName), [=, this]
                         {
                             if(safePointer.get() == nullptr)
                             {
                                 return;
                             }
                             auto var = std::make_unique<juce::DynamicObject>();
                             auto const position = juce::Desktop::getInstance().getMousePosition();
                             var->setProperty("x", position.x);
                             var->setProperty("y", position.y - 40);
                             auto trackAcsrRef = Tools::getTrackAcsr(mAccessor, identifier);
                             if(trackAcsrRef.has_value())
                             {
                                 trackAcsrRef.value().get().sendSignal(Track::SignalType::showProperties, var.release(), NotificationType::synchronous);
                             }
                         });
        }
    }
}

void Group::Thumbnail::resized()
{
    auto constexpr separator = 2;
    auto bounds = getLocalBounds();

    auto leftBounds = bounds.removeFromLeft(getWidth() / 2 - separator / 2);
    auto const layoutButton = [&](juce::Rectangle<int>& localBounds, juce::Component& component)
    {
        component.setVisible(localBounds.getHeight() >= localBounds.getWidth());
        if(component.isVisible())
        {
            component.setBounds(localBounds.removeFromBottom(localBounds.getWidth()).reduced(separator));
        }
    };

    leftBounds.removeFromTop(leftBounds.getWidth());
    if(mStateButton.hasWarning() || mStateButton.isProcessingOrRendering())
    {
        layoutButton(leftBounds, mStateButton);
    }
    else
    {
        mStateButton.setVisible(false);
    }
    layoutButton(leftBounds, mPropertiesButton);
    layoutButton(leftBounds, mResultsButton);
    if(Slice::isSupported(mAccessor))
    {
        layoutButton(leftBounds, mSliceButton);
    }
    else
    {
        mSliceButton.setVisible(false);
    }

    auto rightBounds = bounds.withTrimmedLeft(separator);
    layoutButton(rightBounds, mExpandButton);
}

void Group::Thumbnail::paint(juce::Graphics& g)
{
    auto constexpr separator = 2;
    auto constexpr rotation = -1.5707963268f;

    auto const width = getWidth() / 2;
    auto const height = getHeight();

    auto const focused = Tools::isSelected(mAccessor);
    g.setColour(findColour(ColourIds::backgroundColourId).contrasting(focused ? 0.1f : 0.0f));
    g.fillRoundedRectangle(getLocalBounds().toFloat(), LookAndFeel::cornerSize);
    g.setColour(findColour(focused ? Decorator::ColourIds::highlightedBorderColourId : Decorator::ColourIds::normalBorderColourId));
    g.drawVerticalLine(width, static_cast<float>(separator * 2), static_cast<float>(height - separator * 2));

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

void Group::Thumbnail::mouseMove(juce::MouseEvent const& event)
{
    setMouseCursor(event.mods.isCtrlDown() ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
}

void Group::Thumbnail::mouseDown(juce::MouseEvent const& event)
{
    mouseMove(event);
    if(event.mods.isPopupMenu())
    {
        showMenu();
        return;
    }
    beginDragAutoRepeat(5);
}

void Group::Thumbnail::mouseDrag(juce::MouseEvent const& event)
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
    auto* section = findParentComponentOfClass<Section>();
    auto* parent = findParentComponentOfClass<StretchableSection>();
    auto* laf = dynamic_cast<LookAndFeel*>(&getLookAndFeel());
    MiscWeakAssert(dragContainer != nullptr && parent != nullptr && laf != nullptr);
    if(dragContainer != nullptr && laf != nullptr && !dragContainer->isDragAndDropActive() && section != nullptr && parent != nullptr)
    {
        auto const p = -event.getMouseDownPosition();
        auto const expanded = mAccessor.getAttr<AttrType::expanded>();
        dragContainer->startDragging(DraggableTable::createDescription(
                                         event, "Group", mAccessor.getAttr<AttrType::identifier>(), section->getHeight(), [=, this]()
                                         {
                                             if(expanded)
                                             {
                                                 mAccessor.setAttr<AttrType::expanded>(false, NotificationType::synchronous);
                                             }
                                         },
                                         [=, this]()
                                         {
                                             if(expanded)
                                             {
                                                 mAccessor.setAttr<AttrType::expanded>(true, NotificationType::synchronous);
                                             }
                                         }),
                                     parent, laf->createDragImage(*section), true, &p, &event.source);
    }
}

void Group::Thumbnail::mouseUp(juce::MouseEvent const& event)
{
    mouseMove(event);
}

ANALYSE_FILE_END
