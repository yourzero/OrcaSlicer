/**
 * OrcaSlicer Integration Hooks
 *
 * Provides the bridge between OrcaSlicer's core functionality and the plugin system.
 * This class handles event routing and context building for plugins.
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#pragma once

#include "PluginAPI.hpp"
#include "PluginManager.hpp"
#include <memory>
#include <vector>
#include <functional>
#include <mutex>
#include <atomic>

namespace OrcaPlugin {

/**
 * Configuration for the integration layer
 */
struct IntegrationConfig {
    // Whether to automatically show suggestions when available
    bool auto_show_suggestions = true;

    // Whether to block slicing on critical suggestions
    bool block_on_critical = false;

    // Maximum number of suggestions to show in UI
    int max_visible_suggestions = 10;

    // Debounce time for rapid events (ms)
    int event_debounce_ms = 500;

    // Enable async processing
    bool async_processing = true;
};

/**
 * Callback for suggestion updates
 */
using SuggestionCallback = std::function<void(const std::vector<PluginSuggestion>& suggestions)>;

/**
 * Main integration class - bridges OrcaSlicer and the plugin system
 */
class OrcaSlicerIntegration {
public:
    /**
     * Get the singleton instance
     */
    static OrcaSlicerIntegration& instance();

    // Disable copying
    OrcaSlicerIntegration(const OrcaSlicerIntegration&) = delete;
    OrcaSlicerIntegration& operator=(const OrcaSlicerIntegration&) = delete;

    // ==========================================================================
    // Lifecycle
    // ==========================================================================

    /**
     * Initialize the integration layer
     * @param data_dir OrcaSlicer data directory path
     * @param config Integration configuration
     * @return true if initialization succeeded
     */
    bool initialize(const std::string& data_dir, const IntegrationConfig& config = {});

    /**
     * Shutdown the integration layer
     */
    void shutdown();

    /**
     * Check if initialized
     */
    bool isInitialized() const { return m_initialized; }

    // ==========================================================================
    // OrcaSlicer Event Hooks
    // ==========================================================================

    /**
     * Called when model(s) are loaded into the scene
     * @param objects Information about loaded objects
     * @param settings Current print settings
     */
    void onModelLoaded(const std::vector<ModelObjectInfo>& objects, const PrintSettings& settings);

    /**
     * Called when print settings change
     * @param settings Updated print settings
     */
    void onSettingsChanged(const PrintSettings& settings);

    /**
     * Called just before slicing begins
     * @param settings Current print settings
     * @return true if slicing should proceed, false to block (if critical issues)
     */
    bool onPreSlice(const PrintSettings& settings);

    /**
     * Called after slicing completes
     * @param result Slice result with statistics
     */
    void onPostSlice(const SliceResult& result);

    /**
     * Called when user explicitly requests AI analysis
     * @param goal User's optimization goal
     */
    void requestAnalysis(PrintGoal goal = PrintGoal::Balanced);

    // ==========================================================================
    // Suggestion Management
    // ==========================================================================

    /**
     * Get current suggestions
     */
    std::vector<PluginSuggestion> getSuggestions() const;

    /**
     * Get suggestions by severity
     */
    std::vector<PluginSuggestion> getSuggestionsBySeverity(SuggestionSeverity severity) const;

    /**
     * Get suggestions by category
     */
    std::vector<PluginSuggestion> getSuggestionsByCategory(SuggestionCategory category) const;

    /**
     * Dismiss a suggestion
     * @param suggestion_id ID of the suggestion to dismiss
     */
    void dismissSuggestion(const std::string& suggestion_id);

    /**
     * Apply a suggestion (mark as applied)
     * @param suggestion_id ID of the suggestion
     * @return The setting changes to apply, or empty if not found
     */
    std::vector<SettingChange> applySuggestion(const std::string& suggestion_id);

    /**
     * Clear all suggestions
     */
    void clearSuggestions();

    /**
     * Check if there are any critical suggestions
     */
    bool hasCriticalSuggestions() const;

    // ==========================================================================
    // Callbacks
    // ==========================================================================

    /**
     * Set callback for suggestion updates
     */
    void setSuggestionCallback(SuggestionCallback callback);

    /**
     * Clear suggestion callback
     */
    void clearSuggestionCallback();

    // ==========================================================================
    // Context Access
    // ==========================================================================

    /**
     * Get current plugin context
     */
    PluginContext getCurrentContext() const;

    /**
     * Update model analysis in context
     */
    void updateModelAnalysis(const ModelAnalysis& analysis);

    /**
     * Update settings in context
     */
    void updateSettings(const PrintSettings& settings);

    // ==========================================================================
    // Configuration
    // ==========================================================================

    /**
     * Get current configuration
     */
    const IntegrationConfig& getConfig() const { return m_config; }

    /**
     * Update configuration
     */
    void setConfig(const IntegrationConfig& config);

private:
    OrcaSlicerIntegration() = default;
    ~OrcaSlicerIntegration();

    // Helper methods
    void processPluginResults(const std::vector<PluginResult>& results);
    void notifySuggestionUpdate();
    PluginContext buildContext() const;
    std::string generateSessionId() const;

    // State
    std::atomic<bool> m_initialized{false};
    IntegrationConfig m_config;
    std::string m_data_dir;
    std::string m_session_id;
    int64_t m_session_start_ms = 0;

    // Current context
    mutable std::mutex m_context_mutex;
    ModelAnalysis m_model_analysis;
    PrintSettings m_current_settings;
    std::optional<SliceResult> m_last_slice_result;

    // Suggestions
    mutable std::mutex m_suggestions_mutex;
    std::vector<PluginSuggestion> m_suggestions;

    // Callbacks
    SuggestionCallback m_suggestion_callback;
};

} // namespace OrcaPlugin
