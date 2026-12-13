#pragma once

#include "../AnlTrackDirector.h"

ANALYSE_FILE_BEGIN

namespace Track
{
    class Selector
    : public juce::Component
    {
    public:
        Selector(Accessor& accessor, Zoom::Accessor& timeZoomAccessor, Transport::Accessor& transportAccessor);
        ~Selector() override;

        // juce::Component
        void resized() override;
        void colourChanged() override;

        void setFocusInfo(FocusInfo const& info);

    private:
        Accessor& mAccessor;
        Zoom::Accessor& mTimeZoomAccessor;
        Transport::Accessor& mTransportAccessor;
        Accessor::Listener mListener{typeid(*this).name()};
        std::vector<std::unique_ptr<Transport::SelectionBar>> mSelectionBars;
        FocusInfo mFocusInfo;
    };
} // namespace Track

ANALYSE_FILE_END
