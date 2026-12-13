#include "MiscTransportAudioReader.h"
#include "MiscTransportTools.h"

MISC_FILE_BEGIN

Transport::AudioReader::Source::Source(std::unique_ptr<juce::AudioFormatReader> audioFormatReader)
: mAudioFormatReader(std::move(audioFormatReader))
, mAudioFormatReaderSource(mAudioFormatReader.get(), false)
{
    MiscWeakAssert(mAudioFormatReader != nullptr);
}

void Transport::AudioReader::Source::prepareToPlay(int samplesPerBlockExpected, double sampleRate)
{
    MiscWeakAssert(sampleRate > 0.0 && mAudioFormatReader->sampleRate > 0.0);
    MiscWeakAssert(std::abs(mAudioFormatReader->sampleRate - sampleRate) < 0.001);
    sampleRate = mAudioFormatReader->sampleRate > 0.0 ? mAudioFormatReader->sampleRate : 44100.0;
    mAudioFormatReaderSource.prepareToPlay(samplesPerBlockExpected, sampleRate);
    mVolume.reset(mAudioFormatReader->sampleRate, static_cast<double>(samplesPerBlockExpected) / sampleRate);
    mVolume.setCurrentAndTargetValue(mVolumeTargetValue.load());
}

void Transport::AudioReader::Source::releaseResources()
{
    mAudioFormatReaderSource.releaseResources();
}

void Transport::AudioReader::Source::getNextAudioBlock(juce::AudioSourceChannelInfo const& bufferToFill)
{
    auto* buffer = bufferToFill.buffer;
    MiscWeakAssert(buffer != nullptr);
    if(buffer == nullptr)
    {
        return;
    }

    mVolume.setTargetValue(mVolumeTargetValue.load());

    auto numSamplesToProceed = bufferToFill.numSamples;
    auto outputPosition = bufferToFill.startSample;
    while(numSamplesToProceed > 0)
    {
        if(mIsPlaying.load())
        {
            auto const currentReadPosition = mReadPosition.load();
            auto const loopRange = mLoopRange.load();
            auto const canLoop = !loopRange.isEmpty() && currentReadPosition < loopRange.getEnd();
            auto const stopAtLoopEnd = mStopAtLoopEnd.load() && canLoop;
            auto const isLooping = mIsLooping && canLoop;
            auto const endPosition = (isLooping || stopAtLoopEnd) ? loopRange.getEnd() : mAudioFormatReaderSource.getTotalLength() - 1;
            auto const numRemainingSamples = static_cast<int>(std::min(endPosition - currentReadPosition, static_cast<juce::int64>(numSamplesToProceed)));
            juce::AudioSourceChannelInfo tempBuffer(buffer, outputPosition, numRemainingSamples);

            mAudioFormatReaderSource.setNextReadPosition(currentReadPosition);
            mAudioFormatReaderSource.getNextAudioBlock(tempBuffer);
            auto const nextReadPosition = mAudioFormatReaderSource.getNextReadPosition();
            if(nextReadPosition >= endPosition)
            {
                auto const startPosition = isLooping ? loopRange.getStart() : mStartPosition.load();
                mReadPosition = startPosition;
                mAudioFormatReaderSource.setNextReadPosition(startPosition);
                mIsPlaying.store(mIsPlaying.load() && isLooping && !stopAtLoopEnd);
            }
            else
            {
                mReadPosition = nextReadPosition;
            }

            numSamplesToProceed -= numRemainingSamples;
            outputPosition += numRemainingSamples;
        }
        else
        {
            buffer->clear(outputPosition, numSamplesToProceed);
            outputPosition += numSamplesToProceed;
            numSamplesToProceed = 0;
        }
    }

    juce::AudioBuffer<float> tempBuffer(buffer->getArrayOfWritePointers(), buffer->getNumChannels(), bufferToFill.startSample, bufferToFill.numSamples);
    mVolume.applyGain(tempBuffer, bufferToFill.numSamples);
}

double Transport::AudioReader::Source::getSampleRate() const
{
    return mAudioFormatReader->sampleRate;
}

bool Transport::AudioReader::Source::isPlaying() const
{
    return mIsPlaying.load();
}

double Transport::AudioReader::Source::getReadPlayheadPosition() const
{
    auto const sampleRate = mAudioFormatReader->sampleRate > 0.0 ? mAudioFormatReader->sampleRate : 44100.0;
    return static_cast<double>(mReadPosition.load()) / sampleRate;
}

void Transport::AudioReader::Source::setPlaying(bool shouldPlay, bool shouldRewind)
{
    if(shouldRewind)
    {
        mReadPosition.store(mStartPosition.load());
    }
    mIsPlaying = shouldPlay;
}

void Transport::AudioReader::Source::setGain(float gain)
{
    mVolumeTargetValue = gain;
}

void Transport::AudioReader::Source::setStartPlayheadPosition(double position)
{
    auto const sampleRate = mAudioFormatReader->sampleRate > 0.0 ? mAudioFormatReader->sampleRate : 44100.0;
    auto const limit = static_cast<juce::int64>(mAudioFormatReader->lengthInSamples - 1);
    mStartPosition.store(std::min(static_cast<juce::int64>(std::round(position * sampleRate)), limit));
}

void Transport::AudioReader::Source::setLooping(bool shouldLoop)
{
    mIsLooping = shouldLoop;
}

void Transport::AudioReader::Source::setLoopRange(juce::Range<double> const& loopRange)
{
    auto const sampleRate = mAudioFormatReader->sampleRate > 0.0 ? mAudioFormatReader->sampleRate : 44100.0;
    auto const start = static_cast<juce::int64>(std::round(loopRange.getStart() * sampleRate));
    auto const end = static_cast<juce::int64>(std::round(loopRange.getEnd() * sampleRate));
    mLoopRange.store({start, end});
}

void Transport::AudioReader::Source::setStopAtLoopEnd(bool shouldStop)
{
    mStopAtLoopEnd = shouldStop;
}

Transport::AudioReader::ResamplingSource::ResamplingSource(std::unique_ptr<juce::AudioFormatReader> audioFormatReader, int numChannels)
: mSource(std::move(audioFormatReader))
, mResamplingAudioSource(&mSource, false, numChannels)
{
}

void Transport::AudioReader::ResamplingSource::prepareToPlay(int samplesPerBlockExpected, double sampleRate)
{
    MiscWeakAssert(sampleRate > 0.0);
    sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    auto sourceSampleRate = mSource.getSampleRate();
    MiscWeakAssert(sourceSampleRate > 0.0);
    sourceSampleRate = sourceSampleRate > 0.0 ? sourceSampleRate : 44100.0;

    mResamplingAudioSource.setResamplingRatio(sourceSampleRate / sampleRate);
    mResamplingAudioSource.prepareToPlay(samplesPerBlockExpected, sampleRate);
}

void Transport::AudioReader::ResamplingSource::releaseResources()
{
    mResamplingAudioSource.releaseResources();
}

void Transport::AudioReader::ResamplingSource::getNextAudioBlock(juce::AudioSourceChannelInfo const& bufferToFill)
{
    mResamplingAudioSource.getNextAudioBlock(bufferToFill);
}

bool Transport::AudioReader::ResamplingSource::isPlaying() const
{
    return mSource.isPlaying();
}

double Transport::AudioReader::ResamplingSource::getReadPlayheadPosition() const
{
    return mSource.getReadPlayheadPosition();
}

void Transport::AudioReader::ResamplingSource::setPlaying(bool shouldPlay, bool shouldRewind)
{
    mSource.setPlaying(shouldPlay, shouldRewind);
}

void Transport::AudioReader::ResamplingSource::setGain(float gain)
{
    mSource.setGain(gain);
}

void Transport::AudioReader::ResamplingSource::setStartPlayheadPosition(double position)
{
    mSource.setStartPlayheadPosition(position);
}

void Transport::AudioReader::ResamplingSource::setLooping(bool shouldLoop)
{
    mSource.setLooping(shouldLoop);
}

void Transport::AudioReader::ResamplingSource::setLoopRange(juce::Range<double> const& loopRange)
{
    mSource.setLoopRange(loopRange);
}

void Transport::AudioReader::ResamplingSource::setStopAtLoopEnd(bool shouldStop)
{
    mSource.setStopAtLoopEnd(shouldStop);
}

Transport::AudioReader::AudioReader(Accessor& accessor)
: mAccessor(accessor)
{
    mListener.onAttrChanged = [&](Accessor const& acsr, AttrType attribute)
    {
        switch(attribute)
        {
            case AttrType::playback:
            {
                // When the playback is paused, the read position is preserved so the playback can resume from it
                auto const isPaused = acsr.getAttr<AttrType::paused>();
                if(static_cast<bool>(acsr.getAttr<AttrType::playback>()))
                {
                    std::unique_lock<audio_spin_mutex> lock(mMutex);
                    if(mSource != nullptr)
                    {
                        mSource->setPlaying(true, !isPaused);
                    }
                    startTimer(20);
                }
                else
                {
                    stopTimer();
                    std::unique_lock<audio_spin_mutex> lock(mMutex);
                    auto position = acsr.getAttr<AttrType::startPlayhead>();
                    if(mSource != nullptr)
                    {
                        if(isPaused)
                        {
                            position = mSource->getReadPlayheadPosition();
                        }
                        mSource->setPlaying(false, !isPaused);
                    }
                    lock.unlock();
                    mAccessor.setAttr<AttrType::runningPlayhead>(position, NotificationType::synchronous);
                }
            }
            break;
            case AttrType::paused:
            {
                // When the pause is cancelled while the playback is stopped, the playhead returns to the start position
                if(!acsr.getAttr<AttrType::paused>() && !acsr.getAttr<AttrType::playback>())
                {
                    std::unique_lock<audio_spin_mutex> lock(mMutex);
                    if(mSource != nullptr)
                    {
                        mSource->setPlaying(false, true);
                    }
                    lock.unlock();
                    mAccessor.setAttr<AttrType::runningPlayhead>(acsr.getAttr<AttrType::startPlayhead>(), NotificationType::synchronous);
                }
            }
            break;
            case AttrType::startPlayhead:
            {
                std::unique_lock<audio_spin_mutex> lock(mMutex);
                if(mSource != nullptr)
                {
                    mSource->setStartPlayheadPosition(acsr.getAttr<AttrType::startPlayhead>());
                }
            }
            break;
            case AttrType::runningPlayhead:
                break;
            case AttrType::looping:
            {
                std::unique_lock<audio_spin_mutex> lock(mMutex);
                if(mSource != nullptr)
                {
                    mSource->setLooping(acsr.getAttr<AttrType::looping>());
                }
            }
            break;
            case AttrType::loopRange:
            {
                std::unique_lock<audio_spin_mutex> lock(mMutex);
                if(mSource != nullptr)
                {
                    mSource->setLoopRange(acsr.getAttr<AttrType::loopRange>());
                }
            }
            break;
            case AttrType::stopAtLoopEnd:
            {
                std::unique_lock<audio_spin_mutex> lock(mMutex);
                if(mSource != nullptr)
                {
                    mSource->setStopAtLoopEnd(acsr.getAttr<AttrType::stopAtLoopEnd>());
                }
            }
            break;
            case AttrType::gain:
            {
                std::unique_lock<audio_spin_mutex> lock(mMutex);
                if(mSource != nullptr)
                {
                    mSource->setGain(static_cast<float>(acsr.getAttr<AttrType::gain>()));
                }
            }
            break;
            case AttrType::autoScroll:
            case AttrType::markers:
            case AttrType::magnetize:
            case AttrType::selection:
                break;
        }
    };

    mAccessor.addListener(mListener, NotificationType::synchronous);
}

Transport::AudioReader::~AudioReader()
{
    mAccessor.removeListener(mListener);
}

void Transport::AudioReader::setAudioFormatReader(std::unique_ptr<juce::AudioFormatReader> audioFormatReader)
{
    if(audioFormatReader == nullptr)
    {
        std::unique_lock<audio_spin_mutex> lock(mMutex);
        mSource.reset();
        return;
    }
    auto source = std::make_unique<ResamplingSource>(std::move(audioFormatReader), std::max(static_cast<int>(audioFormatReader->numChannels), 2));
    if(source != nullptr)
    {
        source->setGain(static_cast<float>(mAccessor.getAttr<AttrType::gain>()));
        source->setStartPlayheadPosition(mAccessor.getAttr<AttrType::startPlayhead>());
        source->setLooping(mAccessor.getAttr<AttrType::looping>());
        source->setLoopRange(mAccessor.getAttr<AttrType::loopRange>());
        source->setStopAtLoopEnd(mAccessor.getAttr<AttrType::stopAtLoopEnd>());
        source->prepareToPlay(mSamplesPerBlockExpected, mSampleRate);
        source->setPlaying(mAccessor.getAttr<AttrType::playback>(), true);
    }
    std::unique_lock<audio_spin_mutex> lock(mMutex);
    mSource = std::move(source);
}

void Transport::AudioReader::prepareToPlay(int samplesPerBlockExpected, double sampleRate)
{
    mSamplesPerBlockExpected = samplesPerBlockExpected;
    mSampleRate = sampleRate;
    std::unique_lock<audio_spin_mutex> lock(mMutex);
    if(mSource != nullptr)
    {
        mSource->setGain(static_cast<float>(mAccessor.getAttr<AttrType::gain>()));
        mSource->setLooping(mAccessor.getAttr<AttrType::looping>());
        mSource->setPlaying(mAccessor.getAttr<AttrType::playback>(), !mAccessor.getAttr<AttrType::paused>());
        mSource->setStopAtLoopEnd(mAccessor.getAttr<AttrType::stopAtLoopEnd>());
        mSource->prepareToPlay(samplesPerBlockExpected, sampleRate);
    }
}

void Transport::AudioReader::releaseResources()
{
    std::unique_lock<audio_spin_mutex> lock(mMutex);
    if(mSource != nullptr)
    {
        mSource->releaseResources();
    }
}

void Transport::AudioReader::getNextAudioBlock(juce::AudioSourceChannelInfo const& bufferToFill)
{
    std::unique_lock<audio_spin_mutex> lock(mMutex, std::try_to_lock);
    if(lock.owns_lock() && mSource != nullptr)
    {
        mSource->getNextAudioBlock(bufferToFill);
    }
    else
    {
        bufferToFill.buffer->clear();
    }
}

void Transport::AudioReader::timerCallback()
{
    std::unique_lock<audio_spin_mutex> lock(mMutex, std::try_to_lock);
    if(lock.owns_lock() && mSource != nullptr)
    {
        auto const position = mSource->getReadPlayheadPosition();
        auto const playing = mSource->isPlaying();
        lock.unlock();
        mAccessor.setAttr<AttrType::runningPlayhead>(position, NotificationType::synchronous);
        mAccessor.setAttr<AttrType::playback>(playing, NotificationType::synchronous);
    }
}

class TransportAudioReaderUnitTest
: public juce::UnitTest
{
public:
    TransportAudioReaderUnitTest()
    : juce::UnitTest("Transport - AudioReader", "Transport")
    {
    }

    ~TransportAudioReaderUnitTest() override = default;

    void runTest() override
    {
        using namespace Transport;
        static auto constexpr sampleRate = 44100.0;
        static auto constexpr blockSize = 512;
        static auto constexpr numBlocks = 10;
        static auto constexpr startPosition = 0.1;
        // The duration of the processed blocks with a tolerance for the latency of the resampling
        static auto constexpr minimumDuration = static_cast<double>(blockSize * numBlocks) / sampleRate * 0.9;

        Accessor accessor;
        AudioReader reader(accessor);
        reader.setAudioFormatReader(createAudioFormatReader(sampleRate, static_cast<int>(sampleRate)));
        reader.prepareToPlay(blockSize, sampleRate);
        accessor.setAttr<AttrType::startPlayhead>(startPosition, NotificationType::synchronous);

        juce::AudioBuffer<float> buffer(2, blockSize);
        auto const process = [&]()
        {
            for(auto i = 0; i < numBlocks; ++i)
            {
                reader.getNextAudioBlock(juce::AudioSourceChannelInfo(buffer));
            }
        };

        beginTest("pause and resume");
        {
            Tools::startPlayback(accessor, NotificationType::synchronous);
            process();
            Tools::pausePlayback(accessor, NotificationType::synchronous);
            expect(!accessor.getAttr<AttrType::playback>());
            expect(accessor.getAttr<AttrType::paused>());
            expect(Tools::isRunningPlayheadCurrent(accessor));
            auto const pausedPosition = accessor.getAttr<AttrType::runningPlayhead>();
            expectGreaterThan(pausedPosition, startPosition + minimumDuration);
            expectEquals(Tools::getCurrentPlayhead(accessor), pausedPosition);
            expectEquals(accessor.getAttr<AttrType::startPlayhead>(), startPosition);

            process();
            Tools::startPlayback(accessor, NotificationType::synchronous);
            expect(accessor.getAttr<AttrType::playback>());
            expect(!accessor.getAttr<AttrType::paused>());
            process();
            Tools::pausePlayback(accessor, NotificationType::synchronous);
            expectGreaterThan(accessor.getAttr<AttrType::runningPlayhead>(), pausedPosition + minimumDuration);
        }

        beginTest("stop when paused");
        {
            Tools::stopPlayback(accessor, NotificationType::synchronous);
            expect(!accessor.getAttr<AttrType::playback>());
            expect(!accessor.getAttr<AttrType::paused>());
            expect(!Tools::isRunningPlayheadCurrent(accessor));
            expectEquals(accessor.getAttr<AttrType::runningPlayhead>(), startPosition);
            expectEquals(Tools::getCurrentPlayhead(accessor), startPosition);
        }

        beginTest("stop when playing");
        {
            Tools::startPlayback(accessor, NotificationType::synchronous);
            process();
            Tools::stopPlayback(accessor, NotificationType::synchronous);
            expect(!accessor.getAttr<AttrType::playback>());
            expectEquals(accessor.getAttr<AttrType::runningPlayhead>(), startPosition);

            Tools::startPlayback(accessor, NotificationType::synchronous);
            process();
            Tools::pausePlayback(accessor, NotificationType::synchronous);
            auto const position = accessor.getAttr<AttrType::runningPlayhead>();
            expectGreaterThan(position, startPosition + minimumDuration);
            expectLessThan(position, startPosition + minimumDuration * 2.0);
            Tools::stopPlayback(accessor, NotificationType::synchronous);
        }

        beginTest("pause when stopped");
        {
            Tools::pausePlayback(accessor, NotificationType::synchronous);
            expect(!accessor.getAttr<AttrType::playback>());
            expect(!accessor.getAttr<AttrType::paused>());
        }

        reader.releaseResources();
    }

private:
    static std::unique_ptr<juce::AudioFormatReader> createAudioFormatReader(double sampleRate, int numSamples)
    {
        juce::AudioBuffer<float> buffer(2, numSamples);
        buffer.clear();
        juce::MemoryBlock data;
        juce::WavAudioFormat format;
        {
            // The writer finalizes the header of the file when it is deleted
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream>(data, false);
            auto const options = juce::AudioFormatWriterOptions{}.withSampleRate(sampleRate).withNumChannels(2).withBitsPerSample(16);
            auto writer = format.createWriterFor(stream, options);
            if(writer == nullptr)
            {
                return nullptr;
            }
            writer->writeFromAudioSampleBuffer(buffer, 0, numSamples);
        }
        return std::unique_ptr<juce::AudioFormatReader>(format.createReaderFor(new juce::MemoryInputStream(std::move(data)), true));
    }
};

static TransportAudioReaderUnitTest transportAudioReaderUnitTest;

MISC_FILE_END
