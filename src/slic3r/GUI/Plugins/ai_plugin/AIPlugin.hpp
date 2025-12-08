/**
 * OrcaSlicer AI Plugin
 *
 * Built-in AI plugin that provides intelligent print optimization suggestions.
 * Communicates with an AI backend service for analysis.
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#pragma once

#include "../plugin_system/PluginAPI.hpp"
#include "HttpClient.hpp"
#include <memory>
#include <string>
#include <atomic>
#include <thread>
#include <queue>
#include <mutex>
#include <condition_variable>

namespace OrcaPlugin {

/**
 * AI Plugin configuration
 */
struct AIPluginConfig {
    // Server settings
    std::string server_url = "http://localhost:8080";
    std::string api_key;
    int timeout_ms = 30000;

    // Feature flags
    bool enable_model_analysis = true;
    bool enable_settings_optimization = true;
    bool enable_pre_slice_check = true;
    bool enable_post_slice_analysis = true;

    // Analysis settings
    bool auto_analyze_on_load = true;
    int analysis_debounce_ms = 1000;

    // Offline mode settings
    bool enable_offline_fallback = true;
};

/**
 * Built-in AI plugin for OrcaSlicer
 */
class AIPlugin : public IPlugin {
public:
    AIPlugin();
    virtual ~AIPlugin();

    // ==========================================================================
    // IPlugin Implementation
    // ==========================================================================

    PluginInfo getInfo() const override;
    bool initialize(const std::string& config_path) override;
    void shutdown() override;

    // Hook implementations
    PluginResult onModelChanged(const PluginContext& ctx) override;
    PluginResult onSettingsChanged(const PluginContext& ctx) override;
    PluginResult onPreSlice(const PluginContext& ctx) override;
    PluginResult onPostSlice(const PluginContext& ctx) override;
    PluginResult analyzeAndSuggest(const PluginContext& ctx, PrintGoal goal) override;

    // ==========================================================================
    // AI Plugin Specific
    // ==========================================================================

    /**
     * Check if AI server is available
     */
    bool isServerAvailable() const;

    /**
     * Get current configuration
     */
    const AIPluginConfig& getConfig() const { return m_config; }

    /**
     * Update configuration
     */
    void setConfig(const AIPluginConfig& config);

    /**
     * Set API key for authentication
     */
    void setApiKey(const std::string& api_key);

    /**
     * Test connection to AI server
     */
    bool testConnection();

private:
    // Analysis methods
    PluginResult analyzeModel(const PluginContext& ctx);
    PluginResult analyzeSettings(const PluginContext& ctx);
    PluginResult performPreSliceCheck(const PluginContext& ctx);
    PluginResult analyzeSliceResult(const PluginContext& ctx);
    PluginResult requestAIAnalysis(const PluginContext& ctx, PrintGoal goal);

    // Offline fallback analysis
    PluginResult offlineModelAnalysis(const PluginContext& ctx);
    PluginResult offlineSettingsAnalysis(const PluginContext& ctx);

    // JSON serialization
    std::string contextToJson(const PluginContext& ctx) const;
    PluginResult parseAnalysisResponse(const std::string& json_response);

    // Configuration
    void loadConfig(const std::string& config_path);
    void saveConfig(const std::string& config_path);

    // Helper methods
    std::string generateSuggestionId() const;
    int64_t currentTimestampMs() const;

    // Member variables
    AIPluginConfig m_config;
    std::string m_config_path;
    std::unique_ptr<HttpClient> m_http_client;

    std::atomic<bool> m_initialized{false};
    std::atomic<bool> m_server_available{false};

    // Background processing
    std::atomic<bool> m_shutdown_requested{false};
    std::thread m_background_thread;
    std::mutex m_queue_mutex;
    std::condition_variable m_queue_cv;
    std::queue<std::function<void()>> m_task_queue;

    // Debouncing
    int64_t m_last_model_analysis_ms = 0;
    int64_t m_last_settings_analysis_ms = 0;
};

} // namespace OrcaPlugin
