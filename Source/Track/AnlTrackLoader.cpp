#include "AnlTrackLoader.h"
#include "AnlTrackExporter.h"
#include "AnlTrackTools.h"
#include <TestResultsData.h>
#include <regex>

#if JUCE_GCC
#define ANL_ATTR_UNUSED __attribute__((unused))
#else
#define ANL_ATTR_UNUSED
#endif

ANALYSE_FILE_BEGIN

namespace
{
    template <class T>
    class StopableStreamIterator
    {
    public:
        typedef char value_type ANL_ATTR_UNUSED;
        typedef ptrdiff_t difference_type ANL_ATTR_UNUSED;
        typedef const char* pointer ANL_ATTR_UNUSED;
        typedef const char& reference ANL_ATTR_UNUSED;
        typedef std::input_iterator_tag iterator_category ANL_ATTR_UNUSED;

        StopableStreamIterator(T const& s)
        : shouldAbort(s)
        {
        }

        StopableStreamIterator(std::istream& i, T const& s)
        : iterator(i)
        , shouldAbort(s)
        {
        }

        StopableStreamIterator(StopableStreamIterator const& x)
        : iterator(x.iterator)
        , shouldAbort(x.shouldAbort)
        {
        }

        ~StopableStreamIterator() = default;

        inline const char& operator*() const
        {
            return iterator.operator*();
        }

        inline const char* operator->() const
        {
            return iterator.operator->();
        }

        inline StopableStreamIterator& operator++()
        {
            iterator.operator++();
            return *this;
        }

        inline StopableStreamIterator& operator++(int v)
        {
            iterator.operator++(v);
            return *this;
        }

        inline bool operator==(StopableStreamIterator const& rhs) const
        {
            return shouldAbort ? true : iterator == rhs.iterator;
        }

        inline bool operator!=(StopableStreamIterator const& rhs) const
        {
            return shouldAbort ? false : iterator != rhs.iterator;
        }

    private:
        std::istream_iterator<char, char, std::char_traits<char>, ptrdiff_t> iterator;
        T const& shouldAbort;
    };
} // namespace

std::tuple<juce::Result, Track::FileDescription> Track::Loader::getFileDescription(juce::File const& file, double sampleRate)
{
    auto const fullPath = file.getFullPathName();
    if(!juce::WildcardFileFilter(getWildCardForAllFormats(), "*", "").isFileSuitable(file))
    {
        return std::make_tuple(juce::Result::fail(juce::translate("The format of the file 'FLNAME' is not supported.").replace("FLNAME", fullPath)), Track::FileDescription{});
    }
    auto const isBinary = file.hasFileExtension(".dat");
    auto cstream = std::ifstream(Utils::toFileSystemPath(file), isBinary ? std::ios::in | std::ios::binary : std::ios::in);
    if(!cstream)
    {
        return std::make_tuple(juce::Result::fail(juce::translate("The input stream of the file 'FLNAME' cannot be opened.").replace("FLNAME", fullPath)), Track::FileDescription{});
    }

    // Helper to trim whitespaces
    auto const trim = [](std::string& str)
    {
        str.erase(str.begin(), std::find_if(str.begin(), str.end(), [](auto const c)
                                            {
                                                return !std::isspace(static_cast<int>(c));
                                            }));
        str.erase(std::find_if(str.rbegin(), str.rend(), [](auto const c)
                               {
                                   return !std::isspace(static_cast<int>(c));
                               })
                      .base(),
                  str.end());
    };

    // Helper to parse lines with a callback
    auto const splitString = [&](std::istream& stream, std::function<bool(std::string&)> lineCallback, char const delimiter = '\n')
    {
        std::string line;
        while(std::getline(stream, line, delimiter))
        {
            trim(line);
            if(!line.empty() && lineCallback(line))
            {
                return true;
            }
        }
        return false;
    };

    FileDescription fd{file};
    if(file.hasFileExtension(".dat"))
    {
        fd.format = FileDescription::Format::binary;
        return std::make_tuple(juce::Result::ok(), fd);
    }
    else if(file.hasFileExtension(".cue"))
    {
        fd.format = FileDescription::Format::cue;
        return std::make_tuple(juce::Result::ok(), fd);
    }
    else if(file.hasFileExtension(".json"))
    {
        fd.format = FileDescription::Format::json;
        auto stream = std::ifstream(Utils::toFileSystemPath(file), std::ios::in);
        auto json = nlohmann::sax_parse_json_object(stream, "track", 1_z);
        if(json.count("track") > 0_z)
        {
            json["track"].erase("identifier");
            json["track"].erase("file");
            fd.extra = std::move(json["track"]);
        }
        return std::make_tuple(juce::Result::ok(), fd);
    }
    else if(file.hasFileExtension(".csv") || file.hasFileExtension(".lab") || file.hasFileExtension(".txt"))
    {
        // Reaper format detection (CSV specific format)
        if(file.hasFileExtension(".csv"))
        {
            auto stream = std::ifstream(Utils::toFileSystemPath(file), std::ios::in);
            if(splitString(stream, [&](std::string& line)
                           {
                               if(line.find("#,Name,Start,End,Length") != std::string::npos)
                               {
                                   // Reaper format detected, parse the reaper type
                                   splitString(stream, [&](std::string const& subLine)
                                               {
                                                   if(!subLine.empty())
                                                   {
                                                       if(subLine.at(0_z) == 'R')
                                                       {
                                                           fd.reaperType = FileDescription::ReaperType::region;
                                                       }
                                                       else
                                                       {
                                                           fd.reaperType = FileDescription::ReaperType::marker;
                                                       }
                                                   }
                                                   return !subLine.empty();
                                               });
                                   return true;
                               }
                               return false;
                           }))
            {
                fd.format = FileDescription::Format::reaper;
                return std::make_tuple(juce::Result::ok(), fd);
            }
        }
        // Max format detection (TXT specific format)
        if(file.hasFileExtension(".txt"))
        {
            auto stream = std::ifstream(Utils::toFileSystemPath(file), std::ios::in);
            if(splitString(stream, [&](std::string const& line)
                           {
                               return line.length() > 1_z && std::isdigit(static_cast<int>(line.at(0_z))) && line.at(1_z) == ',';
                           }))
            {
                fd.format = FileDescription::Format::max;
                fd.columnSeparator = FileDescription::ColumnSeparator::space;
                return std::make_tuple(juce::Result::ok(), fd);
            }
        }
        // Pure Data format detection (TXT specific format)
        if(file.hasFileExtension(".txt"))
        {
            auto stream = std::ifstream(Utils::toFileSystemPath(file), std::ios::in);
            if(splitString(stream, [&](std::string const& line)
                           {
                               size_t count = 0;
                               std::istringstream lineStream(line);
                               while(splitString(lineStream, [&](std::string const&)
                                                 {
                                                     ++count;
                                                     return count > 2_z;
                                                 },
                                                 ' '))
                               {
                                   return true;
                               }
                               return false;
                           },
                           ';'))
            {
                fd.format = FileDescription::Format::puredata;
                fd.columnSeparator = FileDescription::ColumnSeparator::space;
                return std::make_tuple(juce::Result::ok(), fd);
            }
        }
        // Lab format detection (LAB specific format)
        if(file.hasFileExtension(".csv") || file.hasFileExtension(".lab"))
        {
            auto const isEscaped = [&](auto const& line, auto const& separator)
            {
                std::istringstream lineStream(line);
                return splitString(lineStream, [&](std::string const& word)
                                   {
                                       return word.size() >= 2 && word.front() == '\"' && word.back() == '\"';
                                   },
                                   separator);
            };

            auto stream = std::ifstream(Utils::toFileSystemPath(file), std::ios::in);
            if(splitString(stream, [&](std::string const& line)
                           {
                               auto const position = line.find_first_of(", \t|/:");
                               if(position == std::string::npos)
                               {
                                   return false;
                               }
                               auto const separator = line.at(position);
                               fd.columnSeparator = FileDescription::toColumnSeparator(separator);
                               if(line.substr(0, position) == "TIME")
                               {
                                   fd.csvHeaderType = FileDescription::CsvHeaderType::generic;
                                   std::istringstream lineStream(line);
                                   while(splitString(lineStream, [&](std::string const& word)
                                                     {
                                                         static const std::regex genericHeaderColumnRegex(R"(^(TIME|END|DURATION|LABEL|VALUE|BIN\d*|EXTRA\d*)$)");
                                                         if(!std::regex_match(word, genericHeaderColumnRegex))
                                                         {
                                                             fd.csvHeaderType = FileDescription::CsvHeaderType::specific;
                                                             return true;
                                                         }
                                                         return false;
                                                     },
                                                     separator))
                                   {
                                   }
                                   splitString(stream, [&](std::string const& nextline)
                                               {
                                                   fd.disableLabelEscaping = !isEscaped(nextline, separator);
                                                   return true;
                                               });
                               }
                               else
                               {
                                   fd.csvHeaderType = FileDescription::CsvHeaderType::none;
                                   fd.disableLabelEscaping = !isEscaped(line, separator);
                               }
                               return true;
                           }))
            {
                auto const isLab = file.hasFileExtension(".lab");
                fd.format = isLab ? FileDescription::Format::lab : FileDescription::Format::csv;
                return std::make_tuple(juce::Result::ok(), fd);
            }
        }
    }
    else if(file.hasFileExtension(".sdif"))
    {
        auto const sdifEntries = SdifConverter::getEntries(file);
        if(!sdifEntries.empty() && !sdifEntries.cbegin()->second.empty())
        {
            auto const& frame = sdifEntries.cbegin();
            auto const& matrix = frame->second.cbegin();
            fd.sdifFrameSignature = SdifConverter::getString(frame->first);
            fd.sdifMatrixSignature = SdifConverter::getString(matrix->first);
            fd.format = FileDescription::Format::sdif;

            if(matrix->first == SdifConverter::SignatureIds::i1FQ0)
            {
                auto const desc = juce::String("{\"description\":{\"category\":\"Pitch\",\"defaultState\":{},\"details\":\"The fundamental estimation.\",\"extraOutputs\":[{\"description\":\"The confidence of the estimated periodicity\",\"hasKnownExtents\":true,\"identifier\":\"confidence\",\"isQuantized\":false,\"maxValue\":1.0,\"minValue\":0.0,\"name\":\"Confidence\",\"quantizeStep\":0.0,\"unit\":\"\"}, {\"description\":\"The score of the estimated periodicity\",\"hasKnownExtents\":true,\"identifier\":\"score\",\"isQuantized\":false,\"maxValue\":1.0,\"minValue\":0.0,\"name\":\"Score\",\"quantizeStep\":0.0,\"unit\":\"\"}, {\"description\":\"The real amplitude\",\"hasKnownExtents\":true,\"identifier\":\"realamplitude\",\"isQuantized\":false,\"maxValue\":1.0,\"minValue\":0.0,\"name\":\"Real Amplitude\",\"quantizeStep\":0.0,\"unit\":\"\"}],\"name\":\"Fundamental\",\"output\":{\"binCount\":1,\"binNames\":[\"\"],\"description\":\"Pitch estimated from the input signal\",\"hasDuration\":false,\"hasFixedBinCount\":true,\"hasKnownExtents\":true,\"identifier\":\"fundamental\",\"isQuantized\":false,\"maxValue\":MAXFREQ,\"minValue\":0.0,\"name\":\"Pitch\",\"quantizeStep\":0.0,\"sampleRate\":0.0,\"sampleType\":2,\"unit\":\"Hz\"}}}")
                                      .replace("MAXFREQ", juce::String(sampleRate / 2.0));
                std::istringstream stream(desc.toStdString());
                fd.extra = nlohmann::json::parse(stream);
            }
            return std::make_tuple(juce::Result::ok(), fd);
        }
    }
    return std::make_tuple(juce::Result::fail(juce::translate("The format of the file 'FLNAME' is not supported.").replace("FLNAME", fullPath)), Track::FileDescription{});
}

Track::Loader::~Loader()
{
    std::unique_lock<std::mutex> lock(mLoadingMutex);
    abortLoading();
}

void Track::Loader::loadAnalysis(FileDescription const& fd)
{
    std::unique_lock<std::mutex> lock(mLoadingMutex, std::try_to_lock);
    MiscStrongAssert(lock.owns_lock());
    if(!lock.owns_lock())
    {
        if(onLoadingFailed != nullptr)
        {
            onLoadingFailed("Invalid threaded access.");
        }
        return;
    }
    abortLoading();

    mChrono.start();

    mShouldAbort = false;
    mAdvancement.store(0.0f);
    mLoadingProcess = std::async([=, this]() mutable -> std::variant<Results, juce::String>
                                 {
                                     if(mShouldAbort)
                                     {
                                         return {};
                                     }
                                     juce::Thread::setCurrentThreadName("Track::Loader::Process");
                                     auto results = loadFromFile(fd, mShouldAbort, mAdvancement);
                                     triggerAsyncUpdate();
                                     return results;
                                 });
}

void Track::Loader::handleAsyncUpdate()
{
    std::unique_lock<std::mutex> lock(mLoadingMutex);
    if(mLoadingProcess.valid())
    {
        if(mShouldAbort.exchange(false))
        {
#if JUCE_DEBUG
            auto const vResults = mLoadingProcess.get();
            auto* results = std::get_if<Results>(&vResults);
            MiscWeakAssert(results != nullptr && results->isEmpty());
#endif
            mChrono.stop("Loading file ended");
            if(onLoadingAborted != nullptr)
            {
                onLoadingAborted();
            }
        }
        else
        {
            auto const vResults = mLoadingProcess.get();
            mChrono.stop("Loading file ended");
            if(auto* results = std::get_if<Results>(&vResults))
            {
                if(onLoadingSucceeded != nullptr)
                {
                    onLoadingSucceeded(*results);
                }
            }
            else if(auto* message = std::get_if<juce::String>(&vResults))
            {
                if(onLoadingFailed != nullptr)
                {
                    onLoadingFailed(*message);
                }
            }
            else
            {
                MiscWeakAssert(false && "invalid state");
            }
        }
    }
}

bool Track::Loader::isRunning() const
{
    return mLoadingProcess.valid();
}

float Track::Loader::getAdvancement() const
{
    return mAdvancement.load();
}

void Track::Loader::abortLoading()
{
    if(mLoadingProcess.valid())
    {
        MiscWeakAssert(mShouldAbort.load() == false);
        mShouldAbort.store(true);
        [[maybe_unused]] auto const result = mLoadingProcess.get();
        cancelPendingUpdate();

        if(onLoadingAborted != nullptr)
        {
            onLoadingAborted();
        }
    }
    mAdvancement.store(0.0f);
    mShouldAbort.store(false);
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromFile(FileDescription const& fd, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    try
    {
        switch(fd.format)
        {
            case FileDescription::Format::binary:
                return loadFromBinary(fd, shouldAbort, advancement);
            case FileDescription::Format::json:
                return loadFromJson(fd, shouldAbort, advancement);
            case FileDescription::Format::reaper:
                return loadFromReaper(fd, shouldAbort, advancement);
            case FileDescription::Format::max:
            case FileDescription::Format::puredata:
            case FileDescription::Format::lab:
            case FileDescription::Format::csv:
                return loadFromCsv(fd, shouldAbort, advancement);
            case FileDescription::Format::cue:
                return loadFromCue(fd, shouldAbort, advancement);
            case FileDescription::Format::sdif:
                return loadFromSdif(fd, shouldAbort, advancement);
            default:
                break;
        }
    }
    catch(std::exception& e)
    {
        return juce::String(e.what());
    }
    catch(...)
    {
        return juce::String("Parsing error");
    }
    return {juce::translate("The file format is not supported")};
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromJson(FileDescription const& fd, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    auto stream = std::ifstream(Utils::toFileSystemPath(fd.file));
    if(!stream || !stream.is_open() || !stream.good())
    {
        return {juce::translate("The input stream cannot be opened")};
    }
    return loadFromJson(stream, shouldAbort, advancement);
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromJson(std::istream& stream, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    StopableStreamIterator<std::atomic<bool>> const itStart(stream, shouldAbort);
    StopableStreamIterator<std::atomic<bool>> const itEnd(shouldAbort);
    nlohmann::basic_json container;
    try
    {
        container = nlohmann::json::parse(itStart, itEnd, nullptr);
    }
    catch(nlohmann::json::parse_error& e)
    {
        return {juce::translate(e.what())};
    }

    advancement.store(0.2f);
    if(container.is_discarded())
    {
        return {juce::translate("Parsing error: invalid JSON format")};
    }

    auto const& json = container.count("results") ? container.at("results") : container;
    if(shouldAbort)
    {
        return {};
    }

    std::vector<Results::Markers> markers;
    std::vector<Results::Points> points;
    std::vector<Results::Columns> columns;
    markers.reserve(json.size());
    points.reserve(json.size());
    columns.reserve(json.size());

    // clang-format off
    enum class Mode
    {
          undefined
        , marker
        , point
        , column
    };
    // clang-format on

    auto mode = Mode::undefined;
    auto const checkAndSet = [&](Mode const expected)
    {
        if(mode == Mode::undefined || mode == expected)
        {
            mode = expected;
            return true;
        }
        return false;
    };

    for(size_t channelIndex = 0_z; channelIndex < json.size(); ++channelIndex)
    {
        auto const& channelData = json.at(channelIndex);
        Results::Markers markerChannel;
        Results::Points pointChannel;
        Results::Columns columnChannel;
        markerChannel.reserve(mode == Mode::marker ? channelData.size() : 0_z);
        pointChannel.reserve(mode == Mode::point ? channelData.size() : 0_z);
        columnChannel.reserve(mode == Mode::column ? channelData.size() : 0_z);

        auto const advRatio = 0.8f * static_cast<float>(channelIndex) / static_cast<float>(json.size());
        advancement.store(0.2f + advRatio);
        for(size_t frameIndex = 0_z; frameIndex < channelData.size(); ++frameIndex)
        {
            advancement.store(0.2f + advRatio + 0.1f * static_cast<float>(frameIndex) / static_cast<float>(channelData.size()));
            if(shouldAbort)
            {
                return {};
            }

            auto const& frameData = channelData.at(frameIndex);
            auto const timeIt = frameData.find("time");
            if(timeIt == frameData.cend())
            {
                return {juce::translate("Parsing error: the result frame doesn't contain the time value")};
            }
            auto const durationIt = frameData.find("duration");
            auto const extraIt = frameData.find("extra");
            auto const labelIt = frameData.find("label");
            auto const valueIt = frameData.find("value");
            auto const valuesIt = frameData.find("values");
            if(labelIt != frameData.cend() || mode == Mode::marker || (mode == Mode::undefined && valueIt == frameData.cend() && valuesIt == frameData.cend()))
            {
                if(!checkAndSet(Mode::marker))
                {
                    return {juce::translate("Parsing error: the type of results is not consistent - expected EXPECTTYPE, but got CURRENTTYPE").replace("EXPECTTYPE", std::string(magic_enum::enum_name(Mode::marker))).replace("CURRENTTYPE", std::string(magic_enum::enum_name(mode)))};
                }
                markerChannel.push_back({});
                std::get<0_z>(markerChannel.back()) = timeIt->get<double>();
                std::get<1_z>(markerChannel.back()) = durationIt == frameData.cend() ? 0.0 : durationIt->get<double>();
                if(labelIt != frameData.cend())
                {
                    std::get<2_z>(markerChannel.back()) = labelIt->get<std::string>();
                }
                if(extraIt != frameData.cend())
                {
                    std::get<3_z>(markerChannel.back()) = extraIt->get<std::vector<float>>();
                }
            }
            else if(valueIt != frameData.cend() || mode == Mode::point)
            {
                if(!checkAndSet(Mode::point))
                {
                    return {juce::translate("Parsing error: the type of results is not consistent - expected EXPECTTYPE, but got CURRENTTYPE").replace("EXPECTTYPE", std::string(magic_enum::enum_name(Mode::point))).replace("CURRENTTYPE", std::string(magic_enum::enum_name(mode)))};
                }
                pointChannel.push_back({});
                std::get<0_z>(pointChannel.back()) = timeIt->get<double>();
                std::get<1_z>(pointChannel.back()) = durationIt == frameData.cend() ? 0.0 : durationIt->get<double>();
                if(valueIt != frameData.cend())
                {
                    std::get<2_z>(pointChannel.back()) = valueIt->get<float>();
                }
                if(extraIt != frameData.cend())
                {
                    std::get<3_z>(pointChannel.back()) = extraIt->get<std::vector<float>>();
                }
            }
            else if(valuesIt != frameData.cend() || mode == Mode::column)
            {
                if(!checkAndSet(Mode::column))
                {
                    return {juce::translate("Parsing error: the type of results is not consistent - expected EXPECTTYPE, but got CURRENTTYPE").replace("EXPECTTYPE", std::string(magic_enum::enum_name(Mode::column))).replace("CURRENTTYPE", std::string(magic_enum::enum_name(mode)))};
                }
                columnChannel.push_back({});
                std::get<0_z>(columnChannel.back()) = timeIt->get<double>();
                std::get<1_z>(columnChannel.back()) = durationIt == frameData.cend() ? 0.0 : durationIt->get<double>();
                if(valuesIt != frameData.cend())
                {
                    std::get<2_z>(columnChannel.back()) = valuesIt->get<std::vector<float>>();
                }
                if(extraIt != frameData.cend())
                {
                    std::get<3_z>(columnChannel.back()) = extraIt->get<std::vector<float>>();
                }
            }
        }
        if(mode == Mode::marker)
        {
            markers.push_back(std::move(markerChannel));
        }
        else if(mode == Mode::point)
        {
            points.push_back(std::move(pointChannel));
        }
        else if(mode == Mode::column)
        {
            columns.push_back(std::move(columnChannel));
        }
    }
    if(shouldAbort)
    {
        return {};
    }

    advancement.store(1.0f);
    if(mode == Mode::marker)
    {
        return Track::Results(std::move(markers));
    }
    else if(mode == Mode::point)
    {
        return Track::Results(std::move(points));
    }
    else if(mode == Mode::column)
    {
        return Track::Results(std::move(columns));
    }
    return {juce::translate("Parsing error: couldn't determine the type of results")};
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromBinary(FileDescription const& fd, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    auto stream = std::ifstream(Utils::toFileSystemPath(fd.file), std::ios::in | std::ios::binary);
    if(!stream || !stream.is_open() || !stream.good())
    {
        return {juce::translate("The input stream cannot be opened")};
    }
    return loadFromBinary(stream, shouldAbort, advancement);
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromBinary(std::istream& stream, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    if(shouldAbort)
    {
        return {};
    }

    Results res;
    char type[7] = {'\0'};
    if(!stream.read(type, sizeof(char) * 6))
    {
        return {juce::translate("Parsing error - type")};
    }

    if(stream.eof())
    {
        return {juce::translate("Parsing error - eof")};
    }

    auto const readTimeAndDuration = [&](auto& frame)
    {
        if(!stream.read(reinterpret_cast<char*>(&std::get<0_z>(frame)), sizeof(std::get<0_z>(frame))))
        {
            return false;
        }
        if(!stream.read(reinterpret_cast<char*>(&std::get<1_z>(frame)), sizeof(std::get<1_z>(frame))))
        {
            return false;
        }
        return true;
    };

    auto const readExtra = [&](auto& frame)
    {
        uint64_t numExtra;
        if(!stream.read(reinterpret_cast<char*>(&numExtra), sizeof(numExtra)))
        {
            return false;
        }
        std::get<3_z>(frame).resize(numExtra);
        if(!stream.read(reinterpret_cast<char*>(std::get<3_z>(frame).data()), static_cast<long>(sizeof(*std::get<3_z>(frame).data()) * numExtra)))
        {
            return false;
        }
        return true;
    };

    auto const stype = std::string(type);
    if(stype == "PTLMKS" || stype == "PTLM01")
    {
        auto const hasExtra = stype == "PTLM01";
        std::vector<Results::Markers> results;
        while(!stream.eof())
        {
            Results::Markers markers;
            uint64_t numChannels;
            if(!stream.read(reinterpret_cast<char*>(&numChannels), sizeof(numChannels)))
            {
                if(stream.eof())
                {
                    break;
                }
                return {juce::translate("Parsing error - channels")};
            }
            markers.resize(static_cast<size_t>(numChannels));

            for(auto& marker : markers)
            {
                if(shouldAbort)
                {
                    return {};
                }

                if(!readTimeAndDuration(marker))
                {
                    return {juce::translate("Parsing error - time and duration")};
                }
                uint64_t length;
                if(!stream.read(reinterpret_cast<char*>(&length), sizeof(length)))
                {
                    return {juce::translate("Parsing error - length")};
                }
                std::get<2_z>(marker).resize(length);
                if(!stream.read(reinterpret_cast<char*>(std::get<2_z>(marker).data()), static_cast<long>(length * sizeof(char))))
                {
                    return {juce::translate("Parsing error - marker")};
                }
                if(hasExtra && !readExtra(marker))
                {
                    return {juce::translate("Parsing error - extra")};
                }
            }
            results.push_back(std::move(markers));
        }

        res = Results(std::move(results));
    }
    else if(stype == "PTLPTS" || stype == "PTLP01")
    {
        auto const hasExtra = stype == "PTLP01";
        std::vector<Results::Points> results;
        while(!stream.eof())
        {
            Results::Points points;
            uint64_t numChannels;
            if(!stream.read(reinterpret_cast<char*>(&numChannels), sizeof(numChannels)))
            {
                if(stream.eof())
                {
                    break;
                }
                return {juce::translate("Parsing error - channels")};
            }
            points.resize(static_cast<size_t>(numChannels));
            for(auto& point : points)
            {
                if(shouldAbort)
                {
                    return {};
                }

                if(!readTimeAndDuration(point))
                {
                    return {juce::translate("Parsing error - time and duration")};
                }
                bool hasValue;
                if(!stream.read(reinterpret_cast<char*>(&hasValue), sizeof(hasValue)))
                {
                    return {juce::translate("Parsing error - has value")};
                }
                if(hasValue)
                {
                    float value;
                    if(!stream.read(reinterpret_cast<char*>(&value), sizeof(value)))
                    {
                        return {juce::translate("Parsing error - value")};
                    }
                    std::get<2_z>(point) = value;
                }
                if(hasExtra && !readExtra(point))
                {
                    return {juce::translate("Parsing error - extra")};
                }
            }
            results.push_back(std::move(points));
        }

        res = Results(std::move(results));
    }
    else if(stype == "PTLCLS" || stype == "PTLC01")
    {
        auto const hasExtra = stype == "PTLC01";
        std::vector<Results::Columns> results;
        while(!stream.eof())
        {
            Results::Columns columns;
            uint64_t numChannels;
            if(!stream.read(reinterpret_cast<char*>(&numChannels), sizeof(numChannels)))
            {
                if(stream.eof())
                {
                    break;
                }
                return {juce::translate("Parsing error - channels")};
            }
            columns.resize(static_cast<size_t>(numChannels));
            for(auto& column : columns)
            {
                if(shouldAbort)
                {
                    return {};
                }

                if(!readTimeAndDuration(column))
                {
                    return {juce::translate("Parsing error - time and duration")};
                }
                uint64_t numBins;
                if(!stream.read(reinterpret_cast<char*>(&numBins), sizeof(numBins)))
                {
                    return {juce::translate("Parsing error - num columns")};
                }
                std::get<2_z>(column).resize(numBins);
                if(!stream.read(reinterpret_cast<char*>(std::get<2_z>(column).data()), static_cast<long>(sizeof(*std::get<2>(column).data()) * numBins)))
                {
                    return {juce::translate("Parsing error - columns")};
                }
                if(hasExtra && !readExtra(column))
                {
                    return {juce::translate("Parsing error - extra")};
                }
            }
            results.push_back(std::move(columns));
        }
        res = Results(std::move(results));
    }
    else
    {
        return {juce::translate("Parsing error - invalid type ") + stype};
    }

    advancement.store(1.0f);
    return {std::move(res)};
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromCue(FileDescription const& fd, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    auto stream = std::ifstream(Utils::toFileSystemPath(fd.file));
    if(!stream || !stream.is_open() || !stream.good())
    {
        return {juce::translate("The input stream cannot be opened")};
    }
    return loadFromCue(stream, shouldAbort, advancement);
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromCue(std::istream& stream, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    using namespace std::string_literals;
    std::vector<Track::Results::Markers> channelResults;

    auto const trimString = [](std::string const& s)
    {
        auto const ltrim = [](std::string const& sr)
        {
            auto const start = sr.find_first_not_of(" \n\r\t\f\v");
            return (start == std::string::npos) ? "" : sr.substr(start);
        };
        auto const rtrim = [](std::string const& sr)
        {
            auto const end = sr.find_last_not_of(" \n\r\t\f\v");
            return (end == std::string::npos) ? "" : sr.substr(0, end + 1);
        };
        return rtrim(ltrim(s));
    };

    auto unescapeString = [](std::string const& s)
    {
        return juce::String(s).replace("\\\"", "\"").replace("\\\'", "\'").replace("\\t", "\t").replace("\\r", "\r").replace("\\n", "\n").unquoted().toStdString();
    };

    auto hasKey = [](std::string const& line, std::string const& key, size_t indentation)
    {
        auto generateKey = [&](std::string const& strIndentation, bool upperCase)
        {
            std::string fkey;
            while(indentation > 0_z)
            {
                fkey += strIndentation;
                --indentation;
            }
            fkey += key;
            if(upperCase)
            {
                std::transform(fkey.begin(), fkey.end(), fkey.begin(), [](auto c)
                               {
                                   return std::toupper(c);
                               });
            }
            else
            {
                std::transform(fkey.begin(), fkey.end(), fkey.begin(), [](auto c)
                               {
                                   return std::tolower(c);
                               });
            }
            return fkey;
        };
        return line.find(generateKey("  ", true)) == 0_z || line.find(generateKey("  ", false)) == 0_z || line.find(generateKey("\t", true)) == 0_z || line.find(generateKey("\t", false)) == 0_z;
    };

    auto addNewChannel = true;
    std::string line;
    while(getline(stream, line, '\n'))
    {
        if(shouldAbort)
        {
            return {};
        }

        if(hasKey(line, "TITLE"s, 0_z))
        {
            addNewChannel = true;
        }
        else if(hasKey(line, "TRACK"s, 1_z))
        {
            if(std::exchange(addNewChannel, false))
            {
                channelResults.push_back({});
            }
            if(channelResults.empty())
            {
                return {juce::translate("Parsing error")};
            }
            channelResults.back().push_back({});
        }
        else if(hasKey(line, "TITLE"s, 2_z))
        {
            if(channelResults.empty() || channelResults.back().empty())
            {
                return {juce::translate("Parsing error")};
            }
            auto& frameResult = channelResults.back().back();
            auto const label = unescapeString(trimString(trimString(line).substr("TITLE"s.length())));
            std::get<2>(frameResult) = label;
        }
        else if(hasKey(line, "INDEX 01"s, 2_z))
        {
            if(channelResults.empty() || channelResults.back().empty())
            {
                return {juce::translate("Parsing error")};
            }
            auto& frameResult = channelResults.back().back();
            auto const timeString = trimString(trimString(line).substr("INDEX 01"s.length()));
            std::string minutes, secondes, frames;
            std::istringstream timeStream(timeString);
            getline(timeStream, minutes, ':');
            getline(timeStream, secondes, ':');
            getline(timeStream, frames, ':');
            auto const time = std::stod(minutes) * 60.0 + std::stod(secondes) + std::stod(frames) / 75.0;
            std::get<0>(frameResult) = time;
        }
    }

    advancement.store(1.0f);
    return Results(std::move(channelResults));
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromCsv(FileDescription const& fd, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    auto stream = std::ifstream(Utils::toFileSystemPath(fd.file));
    if(!stream || !stream.is_open() || !stream.good())
    {
        return {juce::translate("The input stream cannot be opened")};
    }
    auto const separator = FileDescription::toChar(fd.columnSeparator);
    auto const useEndTime = fd.format == FileDescription::Format::lab;
    auto const lineBreakSeparator = fd.format == FileDescription::Format::puredata || fd.format == FileDescription::Format::max ? ';' : '\n';
    auto const prependLineIndex = fd.format == FileDescription::Format::max;
    return loadFromCsv(stream, separator, useEndTime, lineBreakSeparator, prependLineIndex, shouldAbort, advancement);
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromCsv(std::istream& stream, char const separator, bool useEndTime, char const lineBreakSeparator, bool prependLineIndex, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    auto const trimString = [](std::string const& s)
    {
        auto const ltrim = [](std::string const& sr)
        {
            auto const start = sr.find_first_not_of(" \n\r\t\f\v");
            return (start == std::string::npos) ? "" : sr.substr(start);
        };

        auto const rtrim = [](std::string const& sr)
        {
            auto const end = sr.find_last_not_of(" \n\r\t\f\v");
            return (end == std::string::npos) ? "" : sr.substr(0, end + 1);
        };

        return rtrim(ltrim(s));
    };

    auto const unescapeString = [](juce::String const& s)
    {
        return s.replace("\\\"", "\"").replace("\\\'", "\'").replace("\\t", "\t").replace("\\r", "\r").replace("\\n", "\n").unquoted();
    };

    // clang-format off
    enum class Mode
    {
          undefined
        , marker
        , point
    };
    // clang-format on

    auto mode = Mode::undefined;
    auto const getFloatValue = [](auto const& v) -> std::optional<float>
    {
        try
        {
            auto value = std::stof(v);
            if(std::isnan(value) || !std::isfinite(value))
            {
                return {};
            }
            return value;
        }
        catch(...)
        {
            return {};
        }
    };

    std::vector<Results::Markers> markers;
    std::vector<Results::Points> points;
    auto hasEmptyValues = false;

    auto addNewChannel = true;
    std::string line;
    while(std::getline(stream, line, lineBreakSeparator))
    {
        if(shouldAbort)
        {
            return {};
        }

        line = trimString(line);
        if(prependLineIndex)
        {
            auto const position = line.find(",");
            if(position != std::string::npos)
            {
                line.erase(0, position + 1_z);
                line = trimString(line);
            }
        }
        if(line.empty())
        {
            addNewChannel = true;
        }
        else
        {
            if(std::exchange(addNewChannel, false))
            {
                markers.push_back({});
                points.push_back({});
            }
            std::string time, duration, value;
            std::istringstream linestream(line);
            std::getline(linestream, time, separator);
            std::getline(linestream, duration, separator);
            std::getline(linestream, value, separator);
            if(time.empty() || duration.empty())
            {
                return {juce::translate("Parsing error - time and duration")};
            }
            else if(std::isdigit(static_cast<int>(time[0])) && std::isdigit(static_cast<int>(duration[0])))
            {
                auto& markerChannel = markers.back();
                auto& pointChannel = points.back();
                auto const timevalue = std::stod(time);
                auto const durationvalue = std::max(useEndTime ? std::stod(duration) - timevalue : std::stod(duration), 0.0);
                auto pointvalue = mode == Mode::marker ? std::optional<float>{} : getFloatValue(value);
                if(mode != Mode::marker && trimString(value).empty())
                {
                    // An empty value is a point without value (a break) or a marker without label, the mode is defined by the other rows
                    std::vector<float> extraValues;
                    while(getline(linestream, value, separator))
                    {
                        pointvalue = getFloatValue(value);
                        if(pointvalue.has_value())
                        {
                            extraValues.push_back(pointvalue.value());
                        }
                    }
                    pointChannel.push_back({timevalue, durationvalue, std::optional<float>{}, extraValues});
                    if(mode == Mode::undefined)
                    {
                        markerChannel.push_back({timevalue, durationvalue, std::string{}, extraValues});
                    }
                    hasEmptyValues = true;
                }
                else if(pointvalue.has_value())
                {
                    mode = Mode::point;
                    pointChannel.push_back({});
                    std::get<0_z>(pointChannel.back()) = timevalue;
                    std::get<1_z>(pointChannel.back()) = durationvalue;
                    std::get<2_z>(pointChannel.back()) = pointvalue.value();
                    while(getline(linestream, value, separator))
                    {
                        pointvalue = getFloatValue(value);
                        if(pointvalue.has_value())
                        {
                            std::get<3_z>(pointChannel.back()).push_back(pointvalue.value());
                        }
                    }
                }
                else
                {
                    if(mode == Mode::point)
                    {
                        return {juce::translate("Parsing error - mode")};
                    }
                    mode = Mode::marker;
                    markerChannel.push_back({});
                    std::get<0_z>(markerChannel.back()) = timevalue;
                    std::get<1_z>(markerChannel.back()) = durationvalue;
                    std::get<2_z>(markerChannel.back()) = unescapeString(value).toStdString();
                    while(getline(linestream, value, separator))
                    {
                        pointvalue = getFloatValue(value);
                        if(pointvalue.has_value())
                        {
                            std::get<3_z>(markerChannel.back()).push_back(pointvalue.value());
                        }
                    }
                }
            }
        }
    }

    advancement.store(1.0f);
    // If all the values are empty, the results are markers without labels
    if(mode == Mode::marker || (mode == Mode::undefined && hasEmptyValues))
    {
        return Track::Results(std::move(markers));
    }
    else if(mode == Mode::point)
    {
        return Track::Results(std::move(points));
    }
    return {juce::translate("Parsing error - unknown mode")};
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromReaper(FileDescription const& fd, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    auto stream = std::ifstream(Utils::toFileSystemPath(fd.file));
    if(!stream || !stream.is_open() || !stream.good())
    {
        return {juce::translate("The input stream cannot be opened")};
    }
    return loadFromReaper(stream, shouldAbort, advancement);
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromReaper(std::istream& stream, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    auto const trimString = [](std::string const& s)
    {
        auto const ltrim = [](std::string const& sr)
        {
            auto const start = sr.find_first_not_of(" \n\r\t\f\v");
            return (start == std::string::npos) ? "" : sr.substr(start);
        };

        auto const rtrim = [](std::string const& sr)
        {
            auto const end = sr.find_last_not_of(" \n\r\t\f\v");
            return (end == std::string::npos) ? "" : sr.substr(0, end + 1);
        };

        return rtrim(ltrim(s));
    };

    auto const unescapeString = [](juce::String const& s)
    {
        return s.replace("\\\"", "\"").replace("\\\'", "\'").replace("\\t", "\t").replace("\\r", "\r").replace("\\n", "\n").unquoted();
    };

    std::vector<Results::Markers> markers;
    auto addNewChannel = true;
    std::string line;
    while(std::getline(stream, line, '\n'))
    {
        if(shouldAbort)
        {
            return {};
        }

        line = trimString(line);
        if(line.empty() || line == "\n" || line.find("#,Name,Start,End,Length") != std::string::npos)
        {
            addNewChannel = true;
        }
        else
        {
            if(std::exchange(addNewChannel, false))
            {
                markers.push_back({});
            }
            std::string index, label, start, end, duration;
            std::istringstream linestream(line);
            std::getline(linestream, index, ',');
            std::getline(linestream, label, ',');
            std::getline(linestream, start, ',');
            std::getline(linestream, end, ',');
            std::getline(linestream, duration, ',');

            if(index.empty() || start.empty())
            {
                return {juce::translate("Parsing error - time and duration")};
            }
            else if(std::isdigit(static_cast<int>(start[0])))
            {
                auto& channel = markers.back();
                channel.push_back({});
                std::get<0_z>(channel.back()) = std::stod(start);
                if(!duration.empty() && std::isdigit(static_cast<int>(duration[0])))
                {
                    std::get<1_z>(channel.back()) = std::stod(duration);
                }
                else if(!end.empty() && std::isdigit(static_cast<int>(end[0])))
                {
                    std::get<1_z>(channel.back()) = std::max(std::stod(end) - std::get<0_z>(channel.back()), 0.0);
                }
                else
                {
                    std::get<1_z>(channel.back()) = 0.0;
                }
                std::get<2_z>(channel.back()) = unescapeString(label).toStdString();
            }
        }
    }

    advancement.store(1.0f);
    return Track::Results(std::move(markers));
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromSdif(FileDescription const& fd, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    if(!fd.file.existsAsFile())
    {
        return {juce::translate("The input stream cannot be opened")};
    }
    auto const frame = SdifConverter::getSignature(fd.sdifFrameSignature);
    auto const matrix = SdifConverter::getSignature(fd.sdifMatrixSignature);
    return loadFromSdif(fd.file, frame, matrix, std::optional<size_t>(), std::optional<size_t>(), shouldAbort, advancement);
}

std::variant<Track::Results, juce::String> Track::Loader::loadFromSdif(juce::File const& file, uint32_t frameId, uint32_t matrixId, std::optional<size_t> row, std::optional<size_t> column, std::atomic<bool> const& shouldAbort, std::atomic<float>& advancement)
{
    advancement.store(0.0f);
    // clang-format off
    enum class BinMode
    {
          undefined
        , defined
        , variable
    };
    // clang-format on
    auto binMode = BinMode::undefined;
    auto binCount = 0_z;
    auto const setBinCount = [&](auto const numBins)
    {
        if(binMode == BinMode::undefined)
        {
            binMode = BinMode::defined;
            binCount = numBins;
        }
        else if(binMode == BinMode::defined && binCount != numBins)
        {
            binMode = BinMode::variable;
            binCount = numBins;
        }
    };

    juce::String message;
    std::vector<std::vector<Plugin::Result>> pluginResults;
    auto const readResult = SdifConverter::read(
        file, [&](uint32_t frameSignature, size_t frameIndex, double time, size_t numMarix)
        {
            juce::ignoreUnused(frameIndex, time, numMarix);
            return !shouldAbort && message.isEmpty() && frameSignature == frameId;
        },
        [&](uint32_t frameSignature, size_t frameIndex, uint32_t matrixSignature, size_t numRows, size_t numColumns, std::vector<std::string> names)
        {
            juce::ignoreUnused(frameSignature, frameIndex, numRows, numColumns, names);
            return !shouldAbort && message.isEmpty() && matrixSignature == matrixId;
        },
        [&](uint32_t frameSignature, size_t frameIndex, uint32_t matrixSignature, double time, size_t numRows, size_t numColumns, std::variant<std::vector<std::string>, std::vector<std::vector<double>>> data)
        {
            juce::ignoreUnused(frameSignature, matrixSignature);
            if(shouldAbort || !message.isEmpty())
            {
                return false;
            }
            if(data.index() == 0_z && column.has_value() && *column != 0_z)
            {
                message = "Column index cannot be specified with text data type";
                return false;
            }
            if(numRows != 1_z && !row.has_value() && numColumns != 1_z && !column.has_value())
            {
                message = "Can't convert all rows and all columns (either one row or one column must be selected)";
                return false;
            }

            pluginResults.resize(std::max(pluginResults.size(), frameIndex + 1_z));
            if(pluginResults.size() < frameIndex)
            {
                message = "Channels cannot be alocated";
                return false;
            }
            auto& channelResults = pluginResults[frameIndex];

            auto const* labels = std::get_if<0_z>(&data);
            auto const* values = std::get_if<1_z>(&data);

            Plugin::Result result;
            result.hasTimestamp = true;
            result.timestamp = Vamp::RealTime::fromSeconds(time);

            if(row.has_value() || numRows == 1_z)
            {
                auto const rowIndex = row.has_value() ? *row : 0_z;
                if(labels != nullptr && labels->size() > rowIndex)
                {
                    result.label = labels->at(rowIndex);
                    setBinCount(0_z);
                }
                else if(values != nullptr && values->size() > rowIndex)
                {
                    if(column.has_value() || numColumns == 1)
                    {
                        auto const columnIndex = column.has_value() ? *column : 0_z;
                        if(values->at(rowIndex).size() > columnIndex)
                        {
                            result.values = {static_cast<float>(values->at(rowIndex).at(columnIndex))};
                        }
                        setBinCount(1_z);
                    }
                    else
                    {
                        auto const& rowValues = values->at(rowIndex);
                        result.values.reserve(rowValues.size());
                        for(auto index = 0_z; index < rowValues.size(); ++index)
                        {
                            result.values.push_back(static_cast<float>(rowValues[index]));
                        }
                        setBinCount(rowValues.size());
                    }
                }
            }
            else if(values != nullptr)
            {
                auto const columnIndex = column.has_value() ? *column : 0_z;
                result.values.reserve(values->size());
                for(auto rowIndex = 0_z; rowIndex < values->size(); ++rowIndex)
                {
                    if(columnIndex < values->at(rowIndex).size())
                    {
                        result.values.push_back(static_cast<float>(values->at(rowIndex).at(columnIndex)));
                    }
                }
                setBinCount(result.values.size());
            }
            channelResults.push_back(std::move(result));
            advancement.store(std::min(advancement.load() + 0.001f, 1.0f));
            return true;
        });

    if(readResult.failed())
    {
        return {readResult.getErrorMessage()};
    }

    if(!message.isEmpty())
    {
        return {message};
    }

    Plugin::Output output;
    switch(static_cast<uint32_t>(matrixId))
    {
        case SdifConverter::SignatureIds::i1FQ0:
            output.hasFixedBinCount = true;
            output.binCount = 1_z;
            break;
        default:
            output.hasFixedBinCount = binMode == BinMode::defined;
            output.binCount = binCount;
            break;
    }
    advancement.store(0.9f);
    auto results = Tools::convert(output, pluginResults, [&]()
                                  {
                                      return !shouldAbort.load();
                                  });
    advancement.store(1.0f);
    return {std::move(results)};
}

juce::String Track::Loader::getWildCardForAllFormats()
{
    return "*.json;*.csv;*.lab;*.txt;*.cue;*.sdif;*.dat";
}

class Track::Loader::UnitTest
: public juce::UnitTest
{
public:
    UnitTest()
    : juce::UnitTest("Track", "Loader")
    {
    }

    ~UnitTest() override = default;

    void runTest() override
    {
        auto const checkMarkers = [this](std::variant<Results, juce::String> vResult, double timeEpsilon = 1e-9, bool ignoreLabel = false)
        {
            if(vResult.index() != 0_z)
            {
                expectEquals(vResult.index(), 0_z, *std::get_if<juce::String>(&vResult));
                return;
            }
            expectEquals(vResult.index(), 0_z);
            auto const results = *std::get_if<Results>(&vResult);
            auto const access = results.getReadAccess();
            expect(static_cast<bool>(access), "Access");
            auto const markers = results.getMarkers();
            expect(markers != nullptr, "Pointer");
            if(markers == nullptr)
            {
                return;
            }
            expectEquals(markers->size(), 2_z, "Num Channels");
            if(markers->size() != 2_z)
            {
                return;
            }

            using namespace std::string_literals;
            auto const expectMarker = [this, timeEpsilon, ignoreLabel](Results::Marker const& marker, double time, std::string const& label)
            {
                expectWithinAbsoluteError(std::get<0>(marker), time, timeEpsilon, "Time");
                expectWithinAbsoluteError(std::get<1>(marker), 0.0, 1e-9, "Duration");
                if(!ignoreLabel)
                {
                    expectEquals(std::get<2>(marker), label, "Label");
                }
            };

            auto const expectChannel = [&](Results::Markers const& channelMarkers, std::vector<std::tuple<double, std::string>> const& expectedResults)
            {
                expectEquals(channelMarkers.size(), expectedResults.size(), "Num Markers");
                if(channelMarkers.size() != expectedResults.size())
                {
                    return;
                }

                for(auto index = 0_z; index < expectedResults.size(); ++index)
                {
                    expectMarker(channelMarkers[index], std::get<0>(expectedResults[index]), std::get<1>(expectedResults[index]));
                }
            };

            expectChannel(markers->at(0_z), {{0.023219955, "N"s}, {1.023582767, "B7/D#"s}, {78.026122449, "A"s}});
            expectChannel(markers->at(1_z), {{0.023219955, "Z"s}, {10.023582767, "A"s}});
        };

        auto const checkPoints = [this](std::variant<Results, juce::String> vResult, bool ignoreNoValue = false, double const epsilon = 1e-9)
        {
            if(vResult.index() != 0_z)
            {
                expectEquals(vResult.index(), 0_z, *std::get_if<juce::String>(&vResult));
                return;
            }
            expectEquals(vResult.index(), 0_z);
            auto const results = *std::get_if<Results>(&vResult);
            auto const access = results.getReadAccess();
            expect(static_cast<bool>(access), "Access");
            auto const points = results.getPoints();
            expect(points != nullptr, "Pointer");
            if(points == nullptr)
            {
                return;
            }
            expectEquals(points->size(), 2_z, "Num Channels");
            if(points->size() != 2_z)
            {
                return;
            }

            using namespace std::string_literals;
            auto const expectPoint = [this, ignoreNoValue, epsilon](Results::Point const& point, double time, float value)
            {
                expectWithinAbsoluteError(std::get<0>(point), time, epsilon, "Time");
                expectWithinAbsoluteError(std::get<1>(point), 0.0, epsilon, "Duration");
                expect(ignoreNoValue || std::get<2>(point).has_value(), "Has Value");
                if(std::get<2>(point).has_value())
                {
                    expectWithinAbsoluteError(*std::get<2>(point), value, static_cast<float>(epsilon), "Value");
                }
            };

            auto const expectChannel = [&](Results::Points const& channelPoints, std::vector<std::tuple<double, float>> const& expectedResults)
            {
                expectEquals(channelPoints.size(), expectedResults.size(), "Num Points");
                if(channelPoints.size() != expectedResults.size())
                {
                    return;
                }

                for(auto index = 0_z; index < expectedResults.size(); ++index)
                {
                    expectPoint(channelPoints[index], std::get<0>(expectedResults[index]), std::get<1>(expectedResults[index]));
                }
            };
            expectChannel(points->at(0_z), {{0.0, 2361.65478515625f}, {0.023219955, 3899.171630859375f}, {0.046439909, 3270.79541015625f}, {0.069659864, 2604.403564453125f}});
            expectChannel(points->at(1_z), {{0.0, 2503.146484375f}, {0.023219955, 3616.829833984375f}, {0.046439909, 3045.656005859375f}});
        };

        beginTest("load cue error");
        {
            auto const result = std::string(TestResultsData::Error_cue);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            expectEquals(loadFromCue(stream, shouldAbort, advancement).index(), 1_z);
        }

        beginTest("load cue markers");
        {
            auto const result = std::string(TestResultsData::Markers_cue);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromCue(stream, shouldAbort, advancement), 1.0 / 75.0);
        }

        beginTest("load csv error");
        {
            auto const result = std::string(TestResultsData::Error_csv);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            expectEquals(loadFromCsv(stream, ',', false, '\n', false, shouldAbort, advancement).index(), 1_z);
        }

        beginTest("load csv markers with comma separator");
        {
            auto const result = std::string(TestResultsData::Markers_csv);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromCsv(stream, ',', false, '\n', false, shouldAbort, advancement));
        }

        beginTest("load csv markers with tab separator");
        {
            auto const result = std::string(TestResultsData::MarkersTab_csv);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromCsv(stream, '\t', false, '\n', false, shouldAbort, advancement));
        }

        beginTest("load csv markers with tab separator");
        {
            auto const result = std::string(TestResultsData::MarkersSpace_csv);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromCsv(stream, ' ', false, '\n', false, shouldAbort, advancement));
        }

        beginTest("load csv points with comma separator");
        {
            auto const result = std::string(TestResultsData::Points_csv);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkPoints(loadFromCsv(stream, ',', false, '\n', false, shouldAbort, advancement));
        }

        beginTest("load csv points with tab separator");
        {
            auto const result = std::string(TestResultsData::PointsTab_csv);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkPoints(loadFromCsv(stream, '\t', false, '\n', false, shouldAbort, advancement));
        }

        beginTest("load csv points with space separator");
        {
            auto const result = std::string(TestResultsData::PointsSpace_csv);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkPoints(loadFromCsv(stream, ' ', false, '\n', false, shouldAbort, advancement));
        }

        auto const loadCsv = [](std::string const& text)
        {
            std::istringstream stream(text);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            auto const vResult = loadFromCsv(stream, ',', false, '\n', false, shouldAbort, advancement);
            auto const* results = std::get_if<Results>(&vResult);
            return results != nullptr ? std::optional<Results>(*results) : std::optional<Results>{};
        };

        beginTest("load csv points with breaks");
        {
            // The empty values are points without value (breaks), before or after the first value
            auto const results = loadCsv("0.5,0,\n1.0,0.5,1.0\n1.5,0.5,,0.3\n2.0,0.5,2.0\n");
            expect(results.has_value());
            if(results.has_value())
            {
                auto const access = results->getReadAccess();
                auto const points = results->getPoints();
                expect(points != nullptr && points->size() == 1_z && points->front().size() == 4_z);
                if(points != nullptr && points->size() == 1_z && points->front().size() == 4_z)
                {
                    auto const& channel = points->front();
                    expect(!std::get<2_z>(channel.at(0_z)).has_value());
                    expect(std::get<2_z>(channel.at(1_z)).has_value());
                    expect(!std::get<2_z>(channel.at(2_z)).has_value());
                    expectWithinAbsoluteError(std::get<1_z>(channel.at(2_z)), 0.5, 1e-9);
                    expect(std::get<3_z>(channel.at(2_z)) == std::vector<float>{0.3f});
                    expect(std::get<2_z>(channel.at(3_z)).has_value());
                }
            }
        }

        beginTest("load csv markers with empty labels");
        {
            // The empty values are markers without label if the other values are labels or if all the values are empty
            for(auto const& [text, count] : std::vector<std::tuple<std::string, size_t>>{{"0.5,0,\n1.0,0,A\n2.0,0,\n", 3_z}, {"0.5,0,\n2.0,0,\n", 2_z}})
            {
                auto const results = loadCsv(text);
                expect(results.has_value());
                if(results.has_value())
                {
                    auto const access = results->getReadAccess();
                    auto const markers = results->getMarkers();
                    expect(markers != nullptr && markers->size() == 1_z);
                    if(markers != nullptr && markers->size() == 1_z)
                    {
                        auto const& channel = markers->front();
                        expect(std::all_of(channel.cbegin(), channel.cend(), [](auto const& marker)
                                           {
                                               return std::get<2_z>(marker).empty() || std::get<2_z>(marker) == "A";
                                           }));
                        expectEquals(channel.size(), count);
                    }
                }
            }
        }

        beginTest("load lab markers");
        {
            std::stringstream stream;
            stream.write(TestResultsData::Markers_lab, TestResultsData::Markers_labSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromCsv(stream, '\t', true, '\n', false, shouldAbort, advancement));
        }

        beginTest("load reaper markers m");
        {
            std::stringstream stream;
            stream.write(TestResultsData::MarkersReaperM_csv, TestResultsData::MarkersReaperM_csvSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromReaper(stream, shouldAbort, advancement));
        }

        beginTest("load reaper markers r");
        {
            std::stringstream stream;
            stream.write(TestResultsData::MarkersReaperR_csv, TestResultsData::MarkersReaperR_csvSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromReaper(stream, shouldAbort, advancement));
        }

        beginTest("load json error");
        {
            auto const result = std::string(TestResultsData::Error_json);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            expectEquals(loadFromJson(stream, shouldAbort, advancement).index(), 1_z);
        }

        beginTest("load json error - no time");
        {
            auto const result = std::string(TestResultsData::ErrorNoTime_json);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            expectEquals(loadFromJson(stream, shouldAbort, advancement).index(), 1_z);
        }

        beginTest("load json error - multiple type");
        {
            auto const result = std::string(TestResultsData::ErrorMultipleType_json);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            expectEquals(loadFromJson(stream, shouldAbort, advancement).index(), 1_z);
        }

        beginTest("load json markers");
        {
            auto const result = std::string(TestResultsData::Markers_json);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromJson(stream, shouldAbort, advancement));
        }

        beginTest("load json markers - no type");
        {
            auto const result = std::string(TestResultsData::MarkerNoType_json);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromJson(stream, shouldAbort, advancement), 1e-9, true);
        }

        beginTest("load json points");
        {
            auto const result = std::string(TestResultsData::Points_json);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkPoints(loadFromJson(stream, shouldAbort, advancement));
        }

        beginTest("load json points - optional");
        {
            auto const result = std::string(TestResultsData::PointsOptional_json);
            std::istringstream stream(result);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkPoints(loadFromJson(stream, shouldAbort, advancement), true);
        }

        beginTest("load binary error");
        {
            std::stringstream stream;
            stream.write(TestResultsData::Error_dat, TestResultsData::Error_datSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            expectEquals(loadFromBinary(stream, shouldAbort, advancement).index(), 1_z);
        }

        beginTest("load binary markers");
        {
            std::stringstream stream;
            stream.write(TestResultsData::Markers_dat, TestResultsData::Markers_datSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromBinary(stream, shouldAbort, advancement));
        }

        beginTest("load binary markers backup");
        {
            std::stringstream stream;
            stream.write(TestResultsData::Markersbackup_dat, TestResultsData::Markersbackup_datSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromBinary(stream, shouldAbort, advancement));
        }

        beginTest("load binary points");
        {
            std::stringstream stream;
            stream.write(TestResultsData::Points_dat, TestResultsData::Points_datSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkPoints(loadFromBinary(stream, shouldAbort, advancement));
        }

        beginTest("load binary points backup");
        {
            std::stringstream stream;
            stream.write(TestResultsData::Pointsbackup_dat, TestResultsData::Pointsbackup_datSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkPoints(loadFromBinary(stream, shouldAbort, advancement));
        }

        beginTest("load pd markers");
        {
            std::stringstream stream;
            stream.write(TestResultsData::MarkersPureData_txt, TestResultsData::MarkersPureData_txtSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromCsv(stream, ' ', false, ';', false, shouldAbort, advancement));
        }

        beginTest("load pd points");
        {
            std::stringstream stream;
            stream.write(TestResultsData::PointsPureData_txt, TestResultsData::PointsPureData_txtSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkPoints(loadFromCsv(stream, ' ', false, ';', false, shouldAbort, advancement), false, 0.01);
        }

        beginTest("load max markers");
        {
            std::stringstream stream;
            stream.write(TestResultsData::MarkersMax_txt, TestResultsData::MarkersMax_txtSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromCsv(stream, ' ', false, ';', true, shouldAbort, advancement));
        }

        beginTest("load max points");
        {
            std::stringstream stream;
            stream.write(TestResultsData::PointsMax_txt, TestResultsData::PointsMax_txtSize);
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkPoints(loadFromCsv(stream, ' ', false, ';', true, shouldAbort, advancement), false, 0.01);
        }

        beginTest("load file with non-ASCII path");
        {
            // On Windows, the standard streams can't open such files with the narrow strings
            juce::TemporaryFile const temporaryDirectory;
            auto const directory = temporaryDirectory.getFile().getChildFile(juce::String::fromUTF8("R\xc3\xa9sultats \xe2\x9c\x93"));
            expect(directory.createDirectory().wasOk());
            auto const file = directory.getChildFile("Markers.json");
            expect(file.replaceWithData(TestResultsData::Markers_json, std::strlen(TestResultsData::Markers_json)));
            auto const [result, fd] = getFileDescription(file, 44100.0);
            expect(result.wasOk(), result.getErrorMessage());
            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            checkMarkers(loadFromFile(fd, shouldAbort, advancement));
            expect(temporaryDirectory.getFile().deleteRecursively());
        }

        beginTest("save and load markers with line breaks");
        {
            using namespace std::string_literals;
            auto const labels = std::vector<std::string>{"A\nB"s, "C\r\nD\n"s, "E"s};
            Accessor accessor;
            accessor.setAttr<AttrType::results>(Results(std::vector<Results::Markers>{{{0.0, 0.0, labels.at(0_z), {}}, {1.0, 0.0, labels.at(1_z), {}}, {2.0, 0.0, labels.at(2_z), {}}}}), NotificationType::synchronous);

            auto const checkLabels = [&](std::variant<Results, juce::String> const& vResult)
            {
                auto const* results = std::get_if<Results>(&vResult);
                expect(results != nullptr, results == nullptr ? *std::get_if<juce::String>(&vResult) : juce::String());
                if(results == nullptr)
                {
                    return;
                }
                auto const access = results->getReadAccess();
                auto const markers = results->getMarkers();
                expect(markers != nullptr && markers->size() == 1_z);
                if(markers == nullptr || markers->size() != 1_z)
                {
                    return;
                }
                auto const& channel = markers->front();
                expectEquals(channel.size(), labels.size());
                for(auto index = 0_z; index < std::min(channel.size(), labels.size()); ++index)
                {
                    expectEquals(std::get<2_z>(channel.at(index)), labels.at(index));
                }
            };

            std::atomic<bool> shouldAbort{false};
            std::atomic<float> advancement{0.0f};
            {
                std::stringstream stream;
                expect(Exporter::toCue(accessor, {}, {}, stream, false, shouldAbort).wasOk());
                checkLabels(loadFromCue(stream, shouldAbort, advancement));
            }
            {
                std::stringstream stream;
                expect(Exporter::toCsv(accessor, {}, {}, stream, Exporter::CsvHeaderType::none, ',', false, false, "\n", false, false, shouldAbort).wasOk());
                checkLabels(loadFromCsv(stream, ',', false, '\n', false, shouldAbort, advancement));
            }
            {
                std::stringstream stream;
                expect(Exporter::toReaper(accessor, {}, {}, stream, true, false, shouldAbort).wasOk());
                checkLabels(loadFromReaper(stream, shouldAbort, advancement));
            }
            {
                std::stringstream stream;
                expect(Exporter::toJson(accessor, {}, {}, stream, false, false, shouldAbort).wasOk());
                checkLabels(loadFromJson(stream, shouldAbort, advancement));
            }
        }
    }
};

static Track::Loader::UnitTest trackLoaderUnitTest;

ANALYSE_FILE_END
