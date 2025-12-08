/**
 * OrcaSlicer Integration Hooks Implementation
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#include "OrcaSlicerHooks.hpp"

#include <boost/log/trivial.hpp>
#include <boost/filesystem.hpp>
#include <chrono>
#include <random>
#include <sstream>
#include <iomanip>
#include <algorithm>

// OrcaSlicer GUI includes for notifications
#include "slic3r/GUI/GUI_App.hpp"
#include "slic3r/GUI/NotificationManager.hpp"

namespace OrcaPlugin {

// Helper to safely push notifications on the main thread
static void pushNotification(const std::string& text, bool is_warning = false)
{
    try {
        if (Slic3r::GUI::wxGetApp().notification_manager()) {
            auto level = is_warning
                ? Slic3r::GUI::NotificationManager::NotificationLevel::WarningNotificationLevel
                : Slic3r::GUI::NotificationManager::NotificationLevel::RegularNotificationLevel;
            Slic3r::GUI::wxGetApp().notification_manager()->push_notification(
                Slic3r::GUI::NotificationType::CustomNotification,
                level,
                text
            );
        }
    } catch (...) {
        // Ignore notification errors
    }
}

// =============================================================================
// Singleton Instance
// =============================================================================

OrcaSlicerIntegration& OrcaSlicerIntegration::instance()
{
    static OrcaSlicerIntegration instance;
    return instance;
}

OrcaSlicerIntegration::~OrcaSlicerIntegration()
{
    shutdown();
}

// =============================================================================
// Lifecycle
// =============================================================================

bool OrcaSlicerIntegration::initialize(const std::string& data_dir, const IntegrationConfig& config)
{
    if (m_initialized) {
        BOOST_LOG_TRIVIAL(warning) << "OrcaSlicerIntegration already initialized";
        return true;
    }

    BOOST_LOG_TRIVIAL(info) << "Initializing OrcaSlicer plugin integration...";

    m_data_dir = data_dir;
    m_config = config;
    m_session_id = generateSessionId();
    m_session_start_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();

    // Initialize Plugin Manager
    PluginManagerConfig pm_config;
    pm_config.config_directory = data_dir + "/plugins";
    pm_config.plugin_directories = {
        data_dir + "/plugins/external"
    };
    pm_config.auto_load = true;
    pm_config.enable_builtin_plugins = true;

    // Create plugin directories if they don't exist
    try {
        boost::filesystem::create_directories(pm_config.config_directory);
        for (const auto& dir : pm_config.plugin_directories) {
            boost::filesystem::create_directories(dir);
        }
    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(warning) << "Failed to create plugin directories: " << e.what();
    }

    auto errors = PluginManager::instance().initialize(pm_config);
    if (!errors.empty()) {
        for (const auto& error : errors) {
            BOOST_LOG_TRIVIAL(warning) << "Plugin load error: " << error.plugin_path << " - " << error.error_message;
        }
    }

    // Set up result callback
    PluginManager::instance().setResultCallback(
        [this](const std::string& plugin_id, const PluginResult& result) {
            BOOST_LOG_TRIVIAL(debug) << "Received " << result.suggestions.size()
                                     << " suggestions from plugin: " << plugin_id;
            processPluginResults({result});
        }
    );

    m_initialized = true;
    BOOST_LOG_TRIVIAL(info) << "OrcaSlicer plugin integration initialized (session: " << m_session_id << ")";

    return true;
}

void OrcaSlicerIntegration::shutdown()
{
    if (!m_initialized) {
        return;
    }

    BOOST_LOG_TRIVIAL(info) << "Shutting down OrcaSlicer plugin integration...";

    PluginManager::instance().clearResultCallback();
    clearSuggestions();

    m_initialized = false;
}

// =============================================================================
// OrcaSlicer Event Hooks
// =============================================================================

void OrcaSlicerIntegration::onModelLoaded(const std::vector<ModelObjectInfo>& objects, const PrintSettings& settings)
{
    if (!m_initialized) {
        return;
    }

    BOOST_LOG_TRIVIAL(debug) << "Model loaded event: " << objects.size() << " objects";
    pushNotification("[AI] Analyzing " + std::to_string(objects.size()) + " loaded model(s)...");

    // Update internal state
    {
        std::lock_guard<std::mutex> lock(m_context_mutex);

        m_model_analysis.objects = objects;
        m_model_analysis.total_object_count = static_cast<int>(objects.size());
        m_model_analysis.total_print_volume_mm3 = 0;
        m_model_analysis.total_surface_area_mm2 = 0;

        for (const auto& obj : objects) {
            m_model_analysis.total_print_volume_mm3 += obj.features.total_volume_mm3;
            m_model_analysis.total_surface_area_mm2 += obj.features.surface_area_mm2;
        }

        m_model_analysis.analysis_timestamp_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count();

        m_current_settings = settings;
    }

    // Dispatch to plugins
    auto ctx = buildContext();
    auto results = PluginManager::instance().dispatchModelChanged(ctx);
    processPluginResults(results);

    // Notification for completion
    auto suggestions = getSuggestions();
    if (!suggestions.empty()) {
        pushNotification("[AI] Analysis complete: " + std::to_string(suggestions.size()) + " suggestion(s) available");
    }
}

void OrcaSlicerIntegration::onSettingsChanged(const PrintSettings& settings)
{
    if (!m_initialized) {
        return;
    }

    BOOST_LOG_TRIVIAL(debug) << "Settings changed event";

    // Update internal state
    {
        std::lock_guard<std::mutex> lock(m_context_mutex);
        m_current_settings = settings;
    }

    // Dispatch to plugins
    auto ctx = buildContext();
    auto results = PluginManager::instance().dispatchSettingsChanged(ctx);
    processPluginResults(results);
}

bool OrcaSlicerIntegration::onPreSlice(const PrintSettings& settings)
{
    if (!m_initialized) {
        return true;  // Allow slicing if not initialized
    }

    BOOST_LOG_TRIVIAL(debug) << "Pre-slice event";

    // Update settings
    {
        std::lock_guard<std::mutex> lock(m_context_mutex);
        m_current_settings = settings;
    }

    // Dispatch to plugins
    auto ctx = buildContext();
    auto results = PluginManager::instance().dispatchPreSlice(ctx);
    processPluginResults(results);

    // Check for blocking critical issues
    if (m_config.block_on_critical && hasCriticalSuggestions()) {
        BOOST_LOG_TRIVIAL(warning) << "Blocking slice due to critical suggestions";
        return false;
    }

    return true;
}

void OrcaSlicerIntegration::onPostSlice(const SliceResult& result)
{
    if (!m_initialized) {
        return;
    }

    BOOST_LOG_TRIVIAL(debug) << "Post-slice event: " << (result.success ? "success" : "failed");
    pushNotification("[AI] Analyzing slice results...");

    // Update internal state
    {
        std::lock_guard<std::mutex> lock(m_context_mutex);
        m_last_slice_result = result;
    }

    // Dispatch to plugins
    auto ctx = buildContext();
    auto results = PluginManager::instance().dispatchPostSlice(ctx);
    processPluginResults(results);

    // Notification for completion
    auto suggestions = getSuggestions();
    if (!suggestions.empty()) {
        bool has_critical = hasCriticalSuggestions();
        if (has_critical) {
            pushNotification("[AI] Post-slice: " + std::to_string(suggestions.size()) +
                " suggestion(s) - CRITICAL issues found!", true);
        } else {
            pushNotification("[AI] Post-slice complete: " + std::to_string(suggestions.size()) +
                " suggestion(s) available");
        }
    }
}

void OrcaSlicerIntegration::requestAnalysis(PrintGoal goal)
{
    if (!m_initialized) {
        return;
    }

    BOOST_LOG_TRIVIAL(info) << "Analysis requested with goal: " << static_cast<int>(goal);

    // Show notification with goal name
    std::string goal_name;
    switch (goal) {
        case PrintGoal::Quality: goal_name = "Quality"; break;
        case PrintGoal::Speed: goal_name = "Speed"; break;
        case PrintGoal::Strength: goal_name = "Strength"; break;
        case PrintGoal::MaterialSaving: goal_name = "Material Saving"; break;
        default: goal_name = "General"; break;
    }
    pushNotification("[AI] Running analysis (goal: " + goal_name + ")...");

    // Update goal in settings
    {
        std::lock_guard<std::mutex> lock(m_context_mutex);
        m_current_settings.goal = goal;
    }

    // Request analysis from all plugins
    auto ctx = buildContext();
    auto results = PluginManager::instance().requestAnalysis(ctx, goal);
    processPluginResults(results);

    // Notification for completion
    auto suggestions = getSuggestions();
    pushNotification("[AI] Analysis complete: " + std::to_string(suggestions.size()) + " suggestion(s)");
}

// =============================================================================
// Suggestion Management
// =============================================================================

std::vector<PluginSuggestion> OrcaSlicerIntegration::getSuggestions() const
{
    std::lock_guard<std::mutex> lock(m_suggestions_mutex);
    return m_suggestions;
}

std::vector<PluginSuggestion> OrcaSlicerIntegration::getSuggestionsBySeverity(SuggestionSeverity severity) const
{
    std::lock_guard<std::mutex> lock(m_suggestions_mutex);
    std::vector<PluginSuggestion> result;

    for (const auto& s : m_suggestions) {
        if (s.severity == severity && !s.dismissed) {
            result.push_back(s);
        }
    }

    return result;
}

std::vector<PluginSuggestion> OrcaSlicerIntegration::getSuggestionsByCategory(SuggestionCategory category) const
{
    std::lock_guard<std::mutex> lock(m_suggestions_mutex);
    std::vector<PluginSuggestion> result;

    for (const auto& s : m_suggestions) {
        if (s.category == category && !s.dismissed) {
            result.push_back(s);
        }
    }

    return result;
}

void OrcaSlicerIntegration::dismissSuggestion(const std::string& suggestion_id)
{
    std::lock_guard<std::mutex> lock(m_suggestions_mutex);

    for (auto& s : m_suggestions) {
        if (s.id == suggestion_id) {
            s.dismissed = true;
            BOOST_LOG_TRIVIAL(debug) << "Dismissed suggestion: " << suggestion_id;
            break;
        }
    }

    notifySuggestionUpdate();
}

std::vector<SettingChange> OrcaSlicerIntegration::applySuggestion(const std::string& suggestion_id)
{
    std::lock_guard<std::mutex> lock(m_suggestions_mutex);

    for (auto& s : m_suggestions) {
        if (s.id == suggestion_id) {
            s.applied = true;
            BOOST_LOG_TRIVIAL(info) << "Applied suggestion: " << suggestion_id
                                    << " (" << s.changes.size() << " changes)";
            return s.changes;
        }
    }

    return {};
}

void OrcaSlicerIntegration::clearSuggestions()
{
    {
        std::lock_guard<std::mutex> lock(m_suggestions_mutex);
        m_suggestions.clear();
    }
    notifySuggestionUpdate();
}

bool OrcaSlicerIntegration::hasCriticalSuggestions() const
{
    std::lock_guard<std::mutex> lock(m_suggestions_mutex);

    for (const auto& s : m_suggestions) {
        if (s.severity == SuggestionSeverity::Critical && !s.dismissed) {
            return true;
        }
    }

    return false;
}

// =============================================================================
// Callbacks
// =============================================================================

void OrcaSlicerIntegration::setSuggestionCallback(SuggestionCallback callback)
{
    m_suggestion_callback = std::move(callback);
}

void OrcaSlicerIntegration::clearSuggestionCallback()
{
    m_suggestion_callback = nullptr;
}

// =============================================================================
// Context Access
// =============================================================================

PluginContext OrcaSlicerIntegration::getCurrentContext() const
{
    return buildContext();
}

void OrcaSlicerIntegration::updateModelAnalysis(const ModelAnalysis& analysis)
{
    std::lock_guard<std::mutex> lock(m_context_mutex);
    m_model_analysis = analysis;
}

void OrcaSlicerIntegration::updateSettings(const PrintSettings& settings)
{
    std::lock_guard<std::mutex> lock(m_context_mutex);
    m_current_settings = settings;
}

// =============================================================================
// Configuration
// =============================================================================

void OrcaSlicerIntegration::setConfig(const IntegrationConfig& config)
{
    m_config = config;
}

// =============================================================================
// Private Helper Methods
// =============================================================================

void OrcaSlicerIntegration::processPluginResults(const std::vector<PluginResult>& results)
{
    bool has_new_suggestions = false;

    {
        std::lock_guard<std::mutex> lock(m_suggestions_mutex);

        for (const auto& result : results) {
            if (!result.success) {
                BOOST_LOG_TRIVIAL(warning) << "Plugin error: " << result.error_message;
                continue;
            }

            for (const auto& suggestion : result.suggestions) {
                // Check for duplicate suggestions
                bool is_duplicate = false;
                for (const auto& existing : m_suggestions) {
                    if (existing.id == suggestion.id) {
                        is_duplicate = true;
                        break;
                    }
                }

                if (!is_duplicate) {
                    m_suggestions.push_back(suggestion);
                    has_new_suggestions = true;

                    BOOST_LOG_TRIVIAL(debug) << "New suggestion: " << suggestion.title
                                             << " (severity: " << static_cast<int>(suggestion.severity) << ")";
                }
            }
        }

        // Sort by severity (critical first)
        std::sort(m_suggestions.begin(), m_suggestions.end(),
            [](const PluginSuggestion& a, const PluginSuggestion& b) {
                return static_cast<int>(a.severity) > static_cast<int>(b.severity);
            });

        // Limit to max visible
        if (static_cast<int>(m_suggestions.size()) > m_config.max_visible_suggestions) {
            m_suggestions.resize(m_config.max_visible_suggestions);
        }
    }

    if (has_new_suggestions) {
        notifySuggestionUpdate();
    }
}

void OrcaSlicerIntegration::notifySuggestionUpdate()
{
    if (m_suggestion_callback) {
        auto suggestions = getSuggestions();
        m_suggestion_callback(suggestions);
    }
}

PluginContext OrcaSlicerIntegration::buildContext() const
{
    std::lock_guard<std::mutex> lock(m_context_mutex);

    PluginContext ctx;
    ctx.model_analysis = m_model_analysis;
    ctx.current_settings = m_current_settings;
    ctx.last_slice_result = m_last_slice_result;
    ctx.user_goal = m_current_settings.goal;
    ctx.session_id = m_session_id;
    ctx.session_start_ms = m_session_start_ms;

    return ctx;
}

std::string OrcaSlicerIntegration::generateSessionId() const
{
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        now.time_since_epoch()
    ).count();

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 0xFFFF);

    std::ostringstream oss;
    oss << std::hex << std::setfill('0')
        << std::setw(8) << timestamp
        << "-"
        << std::setw(4) << dis(gen);

    return oss.str();
}

} // namespace OrcaPlugin
