#pragma once

#include "AnlGroupModel.h"

ANALYSE_FILE_BEGIN

namespace Group
{
    namespace Tools
    {
        bool hasTrackAcsr(Accessor const& accessor, juce::String const& identifier);
        std::optional<std::reference_wrapper<Track::Accessor>> getTrackAcsr(Accessor const& accessor, juce::String const& identifier);
        std::vector<std::reference_wrapper<Track::Accessor>> getTrackAcsrs(Accessor const& accessor);
        std::vector<ChannelVisibilityState> getChannelVisibilityStates(Accessor const& accessor);
        bool isSelected(Accessor const& accessor);
        std::set<size_t> getSelectedChannels(Accessor const& acsr);
        std::optional<size_t> getChannel(Accessor const& accessor, juce::Rectangle<int> const& bounds, int y, bool ignoreSeparator);

        std::optional<std::reference_wrapper<Track::Accessor>> getReferenceTrackAcsr(Accessor const& accessor);
        std::optional<std::reference_wrapper<Track::Accessor>> getVerticalZoomTrackAcsr(Accessor const& accessor);
        //! @brief Gets the track used to paint the grid of the group.
        //! @details This is the track used by the vertical ruler or, if the group has no track with vertical zoom, the reference track.
        //! @param accessor The accessor of the group.
        //! @return The accessor of the track if any.
        std::optional<std::reference_wrapper<Track::Accessor>> getGridTrackAcsr(Accessor const& accessor);
        //! @brief Gets the tracks whose log scale is modified with the log scale of a track of the group.
        //! @details If the zoom of the track is linked to the group, the other tracks in hertz of the group with a
        //! linked zoom are modified with the track so that the linked tracks use the same scale.
        //! @param accessor The accessor of the group.
        //! @param trackAcsr The accessor of the track (the first of the returned tracks).
        //! @return The accessors of the tracks.
        std::vector<std::reference_wrapper<Track::Accessor>> getZoomLogScaleTrackAcsrs(Accessor const& accessor, Track::Accessor& trackAcsr);
        bool canZoomIn(Accessor const& accessor);
        bool canZoomOut(Accessor const& accessor);
        void zoomIn(Accessor& accessor, double ratio, NotificationType notification);
        void zoomOut(Accessor& accessor, double ratio, NotificationType notification);

        void fillMenuForTrackVisibility(Accessor const& accessor, juce::PopupMenu& menu, std::function<void(void)> startFn, std::function<void(void)> endFn);
        void fillMenuForTrackOsc(Accessor const& accessor, juce::PopupMenu& menu, std::function<void(void)> startFn, std::function<void(void)> endFn);
        void fillMenuForChannelVisibility(Accessor const& accessor, juce::PopupMenu& menu, std::function<void(void)> startFn, std::function<void(void)> endFn);
    } // namespace Tools

    class LayoutNotifier
    {
    public:
        LayoutNotifier(Accessor& accessor, std::function<void(void)> fn = nullptr, std::set<Track::AttrType> attributes = {Track::AttrType::identifier});
        ~LayoutNotifier();

    private:
        Accessor& mAccessor;
        Accessor::Listener mListener{typeid(*this).name()};
        std::set<Track::AttrType> mAttributes;

    public:
        std::function<void(void)> onLayoutUpdated = nullptr;

    private:
        struct cmp
        {
            bool operator()(std::unique_ptr<Track::Accessor::SmartListener> const& lhs, std::unique_ptr<Track::Accessor::SmartListener> const& rhs) const
            {
                return rhs == nullptr || (lhs != nullptr && std::addressof(lhs->accessor.get()) > std::addressof(rhs->accessor.get()));
            }
        };
        std::set<std::unique_ptr<Track::Accessor::SmartListener>, cmp> mTrackListeners;
    };

    template <typename T>
    class TrackMap
    {
    public:
        TrackMap() = default;
        virtual ~TrackMap() = default;

        std::map<juce::String, T> const& getContents() const
        {
            return mContents;
        }

        void updateContents(Accessor const& accessor, std::function<T(Track::Accessor&)> createContent, std::function<void(T&)> removeContent)
        {
            auto const& layout = accessor.getAttr<AttrType::layout>();
            auto it = mContents.begin();
            while(it != mContents.end())
            {
                if(!Tools::hasTrackAcsr(accessor, it->first))
                {
                    if(removeContent != nullptr)
                    {
                        removeContent(it->second);
                    }
                    it = mContents.erase(it);
                }
                else
                {
                    ++it;
                }
            }

            for(auto const& identifier : layout)
            {
                auto contentIt = mContents.find(identifier);
                if(contentIt == mContents.cend())
                {
                    auto trackAcsr = Tools::getTrackAcsr(accessor, identifier);
                    if(trackAcsr.has_value() && createContent != nullptr)
                    {
                        mContents.emplace(identifier, createContent(trackAcsr->get()));
                    }
                }
            }
        }

    private:
        std::map<juce::String, T> mContents;
    };
} // namespace Group

ANALYSE_FILE_END
