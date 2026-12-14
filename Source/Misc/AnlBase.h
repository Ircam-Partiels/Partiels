#pragma once

#include "../../Dependencies/Misc/Source/Misc.h"
#include <filesystem>
namespace Anl = Misc;

#define ANALYSE_FILE_BEGIN \
    namespace Misc         \
    {
#define ANALYSE_FILE_END }

ANALYSE_FILE_BEGIN

#if !JUCE_DEBUG
#undef PARTIELS_DEBUG_DIFF
#endif

namespace Utils
{
    template <class TargetClass>
    TargetClass* findComponentOfClass(juce::Component* component)
    {
        if(component == nullptr)
        {
            return nullptr;
        }
        if(auto* target = dynamic_cast<TargetClass*>(component))
        {
            return target;
        }
        return component->findParentComponentOfClass<TargetClass>();
    }

    void notifyListener(juce::ApplicationCommandManager& commandManager, juce::ApplicationCommandManagerListener& listener, std::vector<int> const& commandIds);
    bool isCommandTicked(juce::ApplicationCommandManager& commandManager, int command);
    juce::String getCommandDescriptionWithKey(juce::ApplicationCommandManager const& commandManager, int command);

    //! @brief Gets the file system path of a file
    //! @details The path is created from the UTF-8 representation of the full path name, so the standard streams
    //! can open the files whose paths contain non-ASCII characters (on Windows, the narrow strings are interpreted
    //! with the ANSI code page).
    //! @param file The file
    //! @return The file system path of the file
    std::filesystem::path toFileSystemPath(juce::File const& file);
} // namespace Utils

// https://timur.audio/using-locks-in-real-time-audio-processing-safely
struct audio_spin_mutex
{
    void lock() noexcept
    {
        if(!try_lock())
        {
            for(int i = 20; i >= 0; --i)
            {
                if(try_lock())
                {
                    return;
                }
            }

            while(!try_lock())
            {
                std::this_thread::yield();
            }
        }
    }

    bool try_lock() noexcept
    {
        return !flag.test_and_set(std::memory_order_acquire);
    }

    void unlock() noexcept
    {
        flag.clear(std::memory_order_release);
    }

private:
    std::atomic_flag flag = ATOMIC_FLAG_INIT;
};

template <typename T>
using optional_ref = std::optional<std::reference_wrapper<T>>;

// clang-format off
enum ApplicationCommandIDs : int
{
      documentNew = 0x3001
    , documentOpen
    , documentSave
    , documentDuplicate
    , documentConsolidate
    , documentExport
    , documentImport
    , documentBatch
    
    , editUndo
    , editRedo
    , editSelectNextItem
    , editNewGroup
    , editNewTrack
    , editRemoveItem
    , editLoadTemplate
    
    , frameSelectAll
    , frameDelete
    , frameCopy
    , frameCut
    , framePaste
    , frameDuplicate
    , frameInsert
    , frameBreak
    , frameResetDurationToZero
    , frameResetDurationToFull
    , frameExport
    , frameExportTo
    , frameOverwriteOriginal
    , frameSystemCopy
    , frameModeSelect
    , frameModeNavigate
    , frameModeEdit
    , frameToolMoveView
    , frameToolZoomToSelection
    , frameToolZoomToPoint
    , frameToolDraw
    , frameToolResize
    , frameToolInspect
    
    , transportTogglePlayback
    , transportStartPlayback
    , transportPausePlayback
    , transportStopPlayback
    , transportToggleLooping
    , transportToggleStopAtLoopEnd
    , transportToggleMagnetism
    , transportRewindPlayHead
    , transportMovePlayHeadBackward
    , transportMovePlayHeadForward
    , transportOscConnected
    
    , viewTimeZoomIn
    , viewTimeZoomOut
    , viewVerticalZoomIn
    , viewVerticalZoomOut
    , viewTimeZoomReset
    , viewVerticalZoomReset
    , viewTimeZoomAnchorOnPlayhead
    , viewInfoBubble
    , viewTooltipBubble
    , viewShowItemProperties
    , viewShowNeuralyzerPanel
    
    , helpOpenAudioSettings
    , helpOpenOscSettings
    , helpOpenPluginSettings
    , helpOpenGraphicPreset
    , helpOpenAbout
    , helpOpenProjectPage
    , helpCheckForUpdate
    , helpOpenKeyMappings
    , helpOpenGlobalSettings
};
// clang-format on

ANALYSE_FILE_END
