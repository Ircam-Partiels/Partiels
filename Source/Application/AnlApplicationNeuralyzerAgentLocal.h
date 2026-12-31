#pragma once

#include "AnlApplicationNeuralyzerAgent.h"
#include "AnlApplicationNeuralyzerEngineLocal.h"
#include "AnlApplicationNeuralyzerRag.h"

ANALYSE_FILE_BEGIN

namespace Application
{
    namespace Neuralyzer
    {
        //! @brief The agent that runs a local model.
        //! @details The agent manages the conversation (the history, the tool calls, the summary and the sessions) and
        //! uses the local engine to generate the responses. It also manages the model files (the discovery and the
        //! download of the models).
        class AgentLocal
        : public Agent
        {
        public:
            //! @brief Creates an agent without model.
            //! @param mcpDispatcher The dispatcher of the MCP tools.
            //! @param ragEngine The engine that searches the documentation.
            AgentLocal(Mcp::Dispatcher& mcpDispatcher, Rag::Engine& ragEngine);
            ~AgentLocal() override = default;

            //! @brief Gets the dispatcher of the MCP tools.
            Mcp::Dispatcher& getMcpDispatcher();

            //! @brief Loads the model with its multimodal projector and its MTP model (found next to the model file).
            //! @details The history is cleared. The initialization fails if the context cannot contain the system prompt.
            juce::Result initializeModel(ModelInfo const& info) override;

            //! @brief Gets if only the sampling parameters differ from the ones of the initialized model.
            bool canUpdateModel(ModelInfo const& info) const override;

            //! @brief Updates the sampling parameters without reloading the model.
            //! @details The history and the context memory are kept. The model is initialized if it cannot be updated.
            juce::Result updateModel(ModelInfo const& info) override;

            //! @brief Releases the model and clears the history.
            juce::Result resetModel() override;

            //! @brief Sends a query and calls the tools requested by the model until the model responds.
            //! @details The session is summarized beforehand if the context is almost full and if the summary would
            //! free a significant part of the context. During the query, the results of the previous tool calls are
            //! removed if the context is almost full, and the results that don't fit in the context are replaced by
            //! errors. The empty responses are generated again. The history is restored if the query fails.
            juce::Result sendQuery(juce::String const& prompt) override;

            //! @brief Starts a new session with the instructions of the MCP dispatcher.
            //! @details The system prompt is evaluated with the reasoning of the model information or restored from the
            //! cache directory (see EngineLocal::prepareSystemPrompt()) so the first query only evaluates the user
            //! message.
            juce::Result startSession() override;

            //! @brief Loads a session file and the state of the context memory saved next to it (if valid).
            //! @details If the state of the context memory cannot be restored, the system prompt is evaluated or
            //! restored from the cache directory (see EngineLocal::prepareSystemPrompt()).
            juce::Result loadSession(juce::File const& sessionFile) override;

            //! @brief Saves the session to a file and the state of the context memory next to it.
            juce::Result saveSession(juce::File const& sessionFile) override;

            //! @brief Adds a media file (image or audio) to the history.
            //! @param file The media file.
            //! @return The result of the operation.
            juce::Result addMedia(juce::File const& file);

            //! @brief Gets the messages of the conversation (thread-safe).
            std::vector<common_chat_msg> getHistory() const override;

            //! @brief Gets the raw response during the generation (thread-safe).
            juce::String getTemporaryResponse() const override;

            //! @brief Gets the ratio of the context capacity used by the context memory (thread-safe).
            float getContextCapacityUsage() const override;

            //! @brief Gets the model information with the parameters resolved during the initialization (thread-safe).
            ModelInfo getModelInfo() const override;

            //! @brief Sets whether the loading of the model or the query should be aborted (thread-safe).
            void setShouldQuit(bool state) override;

            //! @brief Gets whether the loading of the model or the query should be aborted (thread-safe).
            bool shouldQuit() const override;

            //! @brief Sets the callback called when the history or the state of the agent changes.
            void setNotifyCallback(std::function<void()> callback) override;

            //! @brief Sets the callback called by the MCP tool elicit to ask a question to the user.
            void setElicitCallback(Mcp::DynamicToolMethods::elicit_fn_t callback) override;

            //! @brief Gets the directory where the default models are downloaded.
            static juce::File getDefaultModelDirectory();

            //! @brief Gets the model files available in the Partiels and Hugging Face directories.
            static std::set<juce::File> getAvailableModels();

            //! @brief Gets the multimodal projector file next to a model file (or an empty file).
            static juce::File getProjectorForModel(juce::File const& modelFile);

            //! @brief Gets the MTP model file next to a model file (or an empty file).
            static juce::File getMtpForModel(juce::File const& modelFile);

            //! @brief Gets the name of a model from its file name (without the extension and the suffix of a split model).
            static juce::String getModelName(juce::File const& modelFile);

            //! @brief The files and the URLs of a model, its multimodal projector and its optional MTP model.
            //! @details The model file of a split model is its first file: the other files are downloaded next to it
            //! from the same remote directory (see getModelBundleFiles()).
            struct ModelBundle
            {
                juce::URL modelUrl;       //!< The URL of the model (of the first file of a split model)
                juce::File modelFile;     //!< The model file (the first file of a split model)
                juce::URL projectorUrl;   //!< The URL of the multimodal projector
                juce::File projectorFile; //!< The multimodal projector file
                juce::URL mtpUrl;         //!< The URL of the MTP model (optional)
                juce::File mtpFile;       //!< The MTP model file (optional)
                juce::int64 size;         //!< The approximate size of all the files in bytes
            };

            //! @brief Gets the bundles of the models that can be downloaded.
            static std::vector<ModelBundle> getDefaultModelBundles();

            //! @brief Gets the files of a model bundle with their URLs.
            //! @param bundle The model bundle.
            //! @return The files of the model (all the files of a split model), the multimodal projector and the
            //! optional MTP model with their URLs.
            static std::vector<std::pair<juce::File, juce::URL>> getModelBundleFiles(ModelBundle const& bundle);

            //! @brief Downloads the files of a model bundle that are not available locally.
            //! @details Once all the downloads end, the user is notified that the model has been downloaded or that
            //! some files cannot be downloaded (with the possibility to retry the download).
            //! @param bundle The model bundle.
            //! @param warnIfFailed Whether a message is shown if the download fails.
            static void downloadModelBundle(ModelBundle const& bundle, bool warnIfFailed);

            //! @brief Gets whether a model is too large to be used by the agent with a given amount of memory.
            //! @param modelSize The size of all the files of the model in bytes.
            //! @param memorySize The size of the main memory and of the memory of the discrete GPUs in bytes (or 0 if unknown).
            static bool isModelTooLarge(juce::int64 modelSize, juce::int64 memorySize);

            //! @brief Asks the user to confirm the use of a model if it is too large for the memory of the computer.
            //! @details The memory of the computer includes the memory of the discrete GPUs, as the model is distributed
            //! between the GPUs and the CPU.
            //! @param modelName The name of the model.
            //! @param modelSize The size of all the files of the model in bytes.
            //! @param callback The function called if the user confirms, or directly if the model is not too large.
            static void confirmModelSize(juce::String const& modelName, juce::int64 modelSize, std::function<void()> callback);

            //! @brief Asks the user whether one of the default model bundles should be downloaded.
            //! @details The user is asked if the user has not decided yet and if none of the default models is
            //! available locally. The choice is saved in the accessor of the agent.
            static void askToDownloadModelBundle();

        private:
            //! @brief Calls the notify callback.
            void notifyStateChanged();

            //! @brief Generates the response of the model to the history.
            //! @throw juce::String The error message if the generation fails.
            common_chat_msg performInference();

            //! @brief Replaces the history by a summary of the conversation.
            //! @details The history is restored if the summary fails.
            juce::Result summarizeSession();

            //! @brief Reads the files requested by the MCP tool (the media files are added to the history).
            nlohmann::json readFiles(std::vector<std::string> const& filePaths);

            std::atomic<bool> mShouldQuit{false};
            Mcp::Dispatcher& mMcpDispatcher;
            Rag::Engine& mRagEngine;
            Mcp::Dispatcher::DynamicToolMethods mMcpMethods;
            std::vector<common_chat_tool> mTools;
            EngineLocal mEngine{mShouldQuit, getCacheDirectory()};

            mutable std::mutex mMessagesMutex;
            std::vector<common_chat_msg> mMessages;

            mutable std::mutex mTemporaryMutex;
            std::string mTempResponse;

            mutable std::mutex mNotifyMutex;
            std::function<void()> mNotifyCallback;
            Mcp::DynamicToolMethods::elicit_fn_t mElicitCallback;

            JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AgentLocal)
        };
    } // namespace Neuralyzer
} // namespace Application

ANALYSE_FILE_END
