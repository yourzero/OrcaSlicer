/**
 * OrcaSlicer AI Plugin Implementation
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#include "AIPlugin.hpp"

#include <boost/log/trivial.hpp>
#include <boost/filesystem.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <chrono>
#include <random>
#include <sstream>
#include <iomanip>
#include <fstream>

namespace OrcaPlugin {

// =============================================================================
// Constructor / Destructor
// =============================================================================

AIPlugin::AIPlugin()
    : m_http_client(std::make_unique<HttpClient>())
{
}

AIPlugin::~AIPlugin()
{
    shutdown();
}

// =============================================================================
// IPlugin Implementation
// =============================================================================

PluginInfo AIPlugin::getInfo() const
{
    PluginInfo info;
    info.id = "orcaslicer.ai.builtin";
    info.name = "OrcaSlicer AI Assistant";
    info.version = "1.0.0";
    info.author = "OrcaSlicer Team";
    info.description = "AI-powered print optimization suggestions";
    info.website = "https://github.com/yourzero/orca-slicer-plugin-ai";
    info.capabilities = PluginCapability::ModelAnalysis |
                        PluginCapability::SettingsOptimization |
                        PluginCapability::PreSliceHook |
                        PluginCapability::PostSliceHook;

    return info;
}

bool AIPlugin::initialize(const std::string& config_path)
{
    if (m_initialized) {
        return true;
    }

    BOOST_LOG_TRIVIAL(info) << "Initializing AI Plugin...";

    m_config_path = config_path;

    // Create config directory
    try {
        boost::filesystem::create_directories(config_path);
    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(warning) << "Failed to create AI plugin config directory: " << e.what();
    }

    // Load configuration
    loadConfig(config_path + "/config.json");

    // Initialize HTTP client
    m_http_client->setBaseUrl(m_config.server_url);
    m_http_client->setTimeout(m_config.timeout_ms);
    if (!m_config.api_key.empty()) {
        m_http_client->setHeader("Authorization", "Bearer " + m_config.api_key);
    }

    // Test server connection
    m_server_available = testConnection();
    if (!m_server_available) {
        BOOST_LOG_TRIVIAL(info) << "AI server not available, will use offline mode";
    }

    m_initialized = true;
    BOOST_LOG_TRIVIAL(info) << "AI Plugin initialized successfully";

    return true;
}

void AIPlugin::shutdown()
{
    if (!m_initialized) {
        return;
    }

    BOOST_LOG_TRIVIAL(info) << "Shutting down AI Plugin...";

    // Signal background thread to stop
    m_shutdown_requested = true;
    m_queue_cv.notify_all();

    // Wait for background thread
    if (m_background_thread.joinable()) {
        m_background_thread.join();
    }

    // Save configuration
    saveConfig(m_config_path + "/config.json");

    m_initialized = false;
}

PluginResult AIPlugin::onModelChanged(const PluginContext& ctx)
{
    if (!m_initialized || !m_config.enable_model_analysis) {
        return PluginResult{};
    }

    // Debounce rapid changes
    auto now = currentTimestampMs();
    if (now - m_last_model_analysis_ms < m_config.analysis_debounce_ms) {
        return PluginResult{};
    }
    m_last_model_analysis_ms = now;

    BOOST_LOG_TRIVIAL(debug) << "AI Plugin: Model changed, analyzing...";

    return analyzeModel(ctx);
}

PluginResult AIPlugin::onSettingsChanged(const PluginContext& ctx)
{
    if (!m_initialized || !m_config.enable_settings_optimization) {
        return PluginResult{};
    }

    // Debounce rapid changes
    auto now = currentTimestampMs();
    if (now - m_last_settings_analysis_ms < m_config.analysis_debounce_ms) {
        return PluginResult{};
    }
    m_last_settings_analysis_ms = now;

    BOOST_LOG_TRIVIAL(debug) << "AI Plugin: Settings changed, analyzing...";

    return analyzeSettings(ctx);
}

PluginResult AIPlugin::onPreSlice(const PluginContext& ctx)
{
    if (!m_initialized || !m_config.enable_pre_slice_check) {
        return PluginResult{};
    }

    BOOST_LOG_TRIVIAL(debug) << "AI Plugin: Pre-slice check...";

    return performPreSliceCheck(ctx);
}

PluginResult AIPlugin::onPostSlice(const PluginContext& ctx)
{
    if (!m_initialized || !m_config.enable_post_slice_analysis) {
        return PluginResult{};
    }

    BOOST_LOG_TRIVIAL(debug) << "AI Plugin: Post-slice analysis...";

    return analyzeSliceResult(ctx);
}

PluginResult AIPlugin::analyzeAndSuggest(const PluginContext& ctx, PrintGoal goal)
{
    if (!m_initialized) {
        PluginResult result;
        result.success = false;
        result.error_message = "AI Plugin not initialized";
        return result;
    }

    BOOST_LOG_TRIVIAL(info) << "AI Plugin: Full analysis requested with goal "
                            << static_cast<int>(goal);

    return requestAIAnalysis(ctx, goal);
}

// =============================================================================
// AI Plugin Specific Methods
// =============================================================================

bool AIPlugin::isServerAvailable() const
{
    return m_server_available;
}

void AIPlugin::setConfig(const AIPluginConfig& config)
{
    m_config = config;

    // Update HTTP client
    m_http_client->setBaseUrl(config.server_url);
    m_http_client->setTimeout(config.timeout_ms);

    // Re-test connection
    m_server_available = testConnection();
}

void AIPlugin::setApiKey(const std::string& api_key)
{
    m_config.api_key = api_key;
    if (!api_key.empty()) {
        m_http_client->setHeader("Authorization", "Bearer " + api_key);
    }
}

bool AIPlugin::testConnection()
{
    try {
        auto response = m_http_client->get("/health");
        return response.success && response.status_code == 200;
    } catch (...) {
        return false;
    }
}

// =============================================================================
// Analysis Methods
// =============================================================================

PluginResult AIPlugin::analyzeModel(const PluginContext& ctx)
{
    if (m_server_available) {
        try {
            std::string json_body = contextToJson(ctx);
            auto response = m_http_client->post("/api/v1/analyze/model", json_body);

            if (response.success && response.status_code == 200) {
                return parseAnalysisResponse(response.body);
            }
        } catch (const std::exception& e) {
            BOOST_LOG_TRIVIAL(warning) << "AI model analysis failed: " << e.what();
        }
    }

    // Fallback to offline analysis
    if (m_config.enable_offline_fallback) {
        return offlineModelAnalysis(ctx);
    }

    return PluginResult{};
}

PluginResult AIPlugin::analyzeSettings(const PluginContext& ctx)
{
    if (m_server_available) {
        try {
            std::string json_body = contextToJson(ctx);
            auto response = m_http_client->post("/api/v1/analyze/settings", json_body);

            if (response.success && response.status_code == 200) {
                return parseAnalysisResponse(response.body);
            }
        } catch (const std::exception& e) {
            BOOST_LOG_TRIVIAL(warning) << "AI settings analysis failed: " << e.what();
        }
    }

    // Fallback to offline analysis
    if (m_config.enable_offline_fallback) {
        return offlineSettingsAnalysis(ctx);
    }

    return PluginResult{};
}

PluginResult AIPlugin::performPreSliceCheck(const PluginContext& ctx)
{
    PluginResult result;

    // Basic pre-slice checks (offline)
    const auto& settings = ctx.current_settings;
    const auto& model = ctx.model_analysis;

    // Check for critical issues
    for (const auto& obj : model.objects) {
        // Check for overhangs without supports
        if (obj.features.max_overhang_angle_deg > 60 && !settings.supports_enabled) {
            PluginSuggestion suggestion;
            suggestion.id = generateSuggestionId();
            suggestion.title = "Steep overhangs detected without supports";
            suggestion.description = "Model '" + obj.name + "' has overhangs at " +
                std::to_string(static_cast<int>(obj.features.max_overhang_angle_deg)) +
                "° which may fail without support material.";
            suggestion.rationale = "Overhangs greater than 45-60° typically require support material.";
            suggestion.severity = SuggestionSeverity::Warning;
            suggestion.category = SuggestionCategory::Supports;
            suggestion.created_timestamp_ms = currentTimestampMs();

            SettingChange change;
            change.setting_key = "enable_support";
            change.display_name = "Enable Supports";
            change.current_value = "false";
            change.suggested_value = "true";
            suggestion.changes.push_back(change);

            result.suggestions.push_back(suggestion);
        }

        // Check for thin walls
        if (obj.features.thin_wall_count > 0 &&
            obj.features.min_wall_thickness_mm < settings.nozzle_diameter_mm * settings.perimeter_count) {
            PluginSuggestion suggestion;
            suggestion.id = generateSuggestionId();
            suggestion.title = "Thin walls may not print correctly";
            suggestion.description = "Model has " + std::to_string(obj.features.thin_wall_count) +
                " thin wall sections that may not be properly filled with current settings.";
            suggestion.rationale = "Wall thickness should be at least nozzle diameter × wall count.";
            suggestion.severity = SuggestionSeverity::Tip;
            suggestion.category = SuggestionCategory::Quality;
            suggestion.created_timestamp_ms = currentTimestampMs();

            result.suggestions.push_back(suggestion);
        }
    }

    return result;
}

PluginResult AIPlugin::analyzeSliceResult(const PluginContext& ctx)
{
    PluginResult result;

    if (!ctx.last_slice_result || !ctx.last_slice_result->success) {
        return result;
    }

    const auto& slice = *ctx.last_slice_result;
    const auto& settings = ctx.current_settings;

    // Analyze print time
    double print_hours = slice.stats.estimated_print_time_seconds / 3600.0;
    if (print_hours > 24 && settings.goal != PrintGoal::MaxQuality) {
        PluginSuggestion suggestion;
        suggestion.id = generateSuggestionId();
        suggestion.title = "Long print time detected";
        suggestion.description = "Print will take approximately " +
            std::to_string(static_cast<int>(print_hours)) + " hours. Consider optimizations.";
        suggestion.rationale = "Long prints have higher risk of failure and use more energy.";
        suggestion.severity = SuggestionSeverity::Info;
        suggestion.category = SuggestionCategory::PrintTime;
        suggestion.created_timestamp_ms = currentTimestampMs();

        // Suggest speed increase
        SettingChange change;
        change.setting_key = "perimeter_speed";
        change.display_name = "Perimeter Speed";
        change.current_value = std::to_string(static_cast<int>(settings.perimeter_speed_mm_s));
        change.suggested_value = std::to_string(static_cast<int>(settings.perimeter_speed_mm_s * 1.2));
        change.unit = "mm/s";
        suggestion.changes.push_back(change);

        suggestion.estimated_time_change_percent = -15;

        result.suggestions.push_back(suggestion);
    }

    // Analyze retraction count
    if (slice.stats.retraction_count > 10000) {
        PluginSuggestion suggestion;
        suggestion.id = generateSuggestionId();
        suggestion.title = "High retraction count";
        suggestion.description = "This print has " +
            std::to_string(slice.stats.retraction_count) +
            " retractions which may cause filament grinding issues.";
        suggestion.rationale = "Excessive retractions can wear the filament path and cause jams.";
        suggestion.severity = SuggestionSeverity::Tip;
        suggestion.category = SuggestionCategory::Reliability;
        suggestion.created_timestamp_ms = currentTimestampMs();

        result.suggestions.push_back(suggestion);
    }

    return result;
}

PluginResult AIPlugin::requestAIAnalysis(const PluginContext& ctx, PrintGoal goal)
{
    if (m_server_available) {
        try {
            std::string json_body = contextToJson(ctx);

            // Add goal to request
            boost::property_tree::ptree pt;
            std::istringstream iss(json_body);
            boost::property_tree::read_json(iss, pt);
            pt.put("goal", static_cast<int>(goal));

            std::ostringstream oss;
            boost::property_tree::write_json(oss, pt);

            auto response = m_http_client->post("/api/v1/analyze/full", oss.str());

            if (response.success && response.status_code == 200) {
                return parseAnalysisResponse(response.body);
            }
        } catch (const std::exception& e) {
            BOOST_LOG_TRIVIAL(warning) << "AI full analysis failed: " << e.what();
        }
    }

    // Combine offline analyses as fallback
    PluginResult result;
    if (m_config.enable_offline_fallback) {
        auto model_result = offlineModelAnalysis(ctx);
        auto settings_result = offlineSettingsAnalysis(ctx);

        result.suggestions.insert(result.suggestions.end(),
            model_result.suggestions.begin(), model_result.suggestions.end());
        result.suggestions.insert(result.suggestions.end(),
            settings_result.suggestions.begin(), settings_result.suggestions.end());
    }

    return result;
}

// =============================================================================
// Offline Fallback Analysis
// =============================================================================

PluginResult AIPlugin::offlineModelAnalysis(const PluginContext& ctx)
{
    PluginResult result;

    for (const auto& obj : ctx.model_analysis.objects) {
        // Check model complexity
        if (obj.features.geometric_complexity > 0.8) {
            PluginSuggestion suggestion;
            suggestion.id = generateSuggestionId();
            suggestion.title = "Complex geometry detected";
            suggestion.description = "Model '" + obj.name + "' has complex geometry. " +
                "Consider using slower speeds for better quality.";
            suggestion.severity = SuggestionSeverity::Info;
            suggestion.category = SuggestionCategory::Quality;
            suggestion.created_timestamp_ms = currentTimestampMs();
            result.suggestions.push_back(suggestion);
        }

        // Check for bridges
        if (obj.features.bridge_count > 0 && obj.features.max_bridge_length_mm > 20) {
            PluginSuggestion suggestion;
            suggestion.id = generateSuggestionId();
            suggestion.title = "Long bridges detected";
            suggestion.description = "Model has bridges up to " +
                std::to_string(static_cast<int>(obj.features.max_bridge_length_mm)) +
                "mm. Consider enabling bridge fan boost.";
            suggestion.severity = SuggestionSeverity::Tip;
            suggestion.category = SuggestionCategory::Quality;
            suggestion.created_timestamp_ms = currentTimestampMs();
            result.suggestions.push_back(suggestion);
        }
    }

    return result;
}

PluginResult AIPlugin::offlineSettingsAnalysis(const PluginContext& ctx)
{
    PluginResult result;
    const auto& settings = ctx.current_settings;

    // Layer height validation
    double max_layer_height = settings.nozzle_diameter_mm * 0.75;
    if (settings.layer_height_mm > max_layer_height) {
        PluginSuggestion suggestion;
        suggestion.id = generateSuggestionId();
        suggestion.title = "Layer height may be too high";
        suggestion.description = "Current layer height (" +
            std::to_string(settings.layer_height_mm) +
            "mm) exceeds recommended maximum for " +
            std::to_string(settings.nozzle_diameter_mm) + "mm nozzle.";
        suggestion.rationale = "Layer height should typically be ≤75% of nozzle diameter.";
        suggestion.severity = SuggestionSeverity::Warning;
        suggestion.category = SuggestionCategory::Quality;
        suggestion.created_timestamp_ms = currentTimestampMs();

        SettingChange change;
        change.setting_key = "layer_height";
        change.display_name = "Layer Height";
        change.current_value = std::to_string(settings.layer_height_mm);
        change.suggested_value = std::to_string(max_layer_height);
        change.unit = "mm";
        suggestion.changes.push_back(change);

        result.suggestions.push_back(suggestion);
    }

    // First layer height check
    if (settings.first_layer_height_mm < settings.layer_height_mm) {
        PluginSuggestion suggestion;
        suggestion.id = generateSuggestionId();
        suggestion.title = "First layer may be too thin";
        suggestion.description = "First layer height is less than regular layer height, " +
            "which may cause adhesion issues.";
        suggestion.severity = SuggestionSeverity::Tip;
        suggestion.category = SuggestionCategory::Reliability;
        suggestion.created_timestamp_ms = currentTimestampMs();
        result.suggestions.push_back(suggestion);
    }

    // Speed for first layer
    if (settings.first_layer_speed_mm_s > 30) {
        PluginSuggestion suggestion;
        suggestion.id = generateSuggestionId();
        suggestion.title = "First layer speed may be too fast";
        suggestion.description = "Slower first layer speeds improve bed adhesion.";
        suggestion.severity = SuggestionSeverity::Tip;
        suggestion.category = SuggestionCategory::Reliability;
        suggestion.created_timestamp_ms = currentTimestampMs();

        SettingChange change;
        change.setting_key = "first_layer_speed";
        change.display_name = "First Layer Speed";
        change.current_value = std::to_string(static_cast<int>(settings.first_layer_speed_mm_s));
        change.suggested_value = "20";
        change.unit = "mm/s";
        suggestion.changes.push_back(change);

        result.suggestions.push_back(suggestion);
    }

    return result;
}

// =============================================================================
// JSON Serialization
// =============================================================================

std::string AIPlugin::contextToJson(const PluginContext& ctx) const
{
    boost::property_tree::ptree pt;

    // Session info
    pt.put("session_id", ctx.session_id);
    pt.put("goal", static_cast<int>(ctx.user_goal));

    // Model analysis
    boost::property_tree::ptree model_pt;
    model_pt.put("object_count", ctx.model_analysis.total_object_count);
    model_pt.put("total_volume_mm3", ctx.model_analysis.total_print_volume_mm3);
    model_pt.put("total_surface_area_mm2", ctx.model_analysis.total_surface_area_mm2);

    boost::property_tree::ptree objects_pt;
    for (const auto& obj : ctx.model_analysis.objects) {
        boost::property_tree::ptree obj_pt;
        obj_pt.put("name", obj.name);
        obj_pt.put("volume_mm3", obj.features.total_volume_mm3);
        obj_pt.put("height_mm", obj.features.model_height_mm);
        obj_pt.put("overhang_area_mm2", obj.features.overhang_area_mm2);
        obj_pt.put("max_overhang_deg", obj.features.max_overhang_angle_deg);
        obj_pt.put("requires_supports", obj.features.requires_supports);
        obj_pt.put("complexity", obj.features.geometric_complexity);
        objects_pt.push_back(std::make_pair("", obj_pt));
    }
    model_pt.add_child("objects", objects_pt);
    pt.add_child("model", model_pt);

    // Settings
    boost::property_tree::ptree settings_pt;
    settings_pt.put("layer_height_mm", ctx.current_settings.layer_height_mm);
    settings_pt.put("perimeter_count", ctx.current_settings.perimeter_count);
    settings_pt.put("infill_density", ctx.current_settings.infill_density_percent);
    settings_pt.put("infill_pattern", ctx.current_settings.infill_pattern);
    settings_pt.put("supports_enabled", ctx.current_settings.supports_enabled);
    settings_pt.put("nozzle_diameter_mm", ctx.current_settings.nozzle_diameter_mm);
    settings_pt.put("filament_type", ctx.current_settings.filament_type);
    pt.add_child("settings", settings_pt);

    // Slice result if available
    if (ctx.last_slice_result) {
        boost::property_tree::ptree slice_pt;
        slice_pt.put("success", ctx.last_slice_result->success);
        slice_pt.put("print_time_s", ctx.last_slice_result->stats.estimated_print_time_seconds);
        slice_pt.put("filament_mm", ctx.last_slice_result->stats.filament_used_mm);
        slice_pt.put("layer_count", ctx.last_slice_result->stats.total_layers);
        pt.add_child("slice_result", slice_pt);
    }

    std::ostringstream oss;
    boost::property_tree::write_json(oss, pt);
    return oss.str();
}

PluginResult AIPlugin::parseAnalysisResponse(const std::string& json_response)
{
    PluginResult result;

    try {
        boost::property_tree::ptree pt;
        std::istringstream iss(json_response);
        boost::property_tree::read_json(iss, pt);

        result.success = pt.get<bool>("success", true);
        result.error_message = pt.get<std::string>("error", "");

        // Parse suggestions
        for (const auto& sugg_pair : pt.get_child("suggestions", boost::property_tree::ptree())) {
            const auto& sugg_pt = sugg_pair.second;

            PluginSuggestion suggestion;
            suggestion.id = sugg_pt.get<std::string>("id", generateSuggestionId());
            suggestion.title = sugg_pt.get<std::string>("title", "");
            suggestion.description = sugg_pt.get<std::string>("description", "");
            suggestion.rationale = sugg_pt.get<std::string>("rationale", "");

            int severity = sugg_pt.get<int>("severity", 1);
            suggestion.severity = static_cast<SuggestionSeverity>(severity);

            int category = sugg_pt.get<int>("category", 7);
            suggestion.category = static_cast<SuggestionCategory>(category);

            suggestion.created_timestamp_ms = currentTimestampMs();

            // Parse changes
            for (const auto& change_pair : sugg_pt.get_child("changes", boost::property_tree::ptree())) {
                const auto& change_pt = change_pair.second;

                SettingChange change;
                change.setting_key = change_pt.get<std::string>("key", "");
                change.display_name = change_pt.get<std::string>("name", "");
                change.current_value = change_pt.get<std::string>("current", "");
                change.suggested_value = change_pt.get<std::string>("suggested", "");
                change.unit = change_pt.get<std::string>("unit", "");

                suggestion.changes.push_back(change);
            }

            result.suggestions.push_back(suggestion);
        }

        // Parse metadata
        for (const auto& meta_pair : pt.get_child("metadata", boost::property_tree::ptree())) {
            result.metadata[meta_pair.first] = meta_pair.second.get_value<std::string>();
        }

    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(error) << "Failed to parse AI response: " << e.what();
        result.success = false;
        result.error_message = "Failed to parse server response";
    }

    return result;
}

// =============================================================================
// Configuration
// =============================================================================

void AIPlugin::loadConfig(const std::string& config_path)
{
    try {
        if (!boost::filesystem::exists(config_path)) {
            BOOST_LOG_TRIVIAL(info) << "AI Plugin config not found, using defaults";
            return;
        }

        boost::property_tree::ptree pt;
        boost::property_tree::read_json(config_path, pt);

        m_config.server_url = pt.get<std::string>("server_url", m_config.server_url);
        m_config.api_key = pt.get<std::string>("api_key", m_config.api_key);
        m_config.timeout_ms = pt.get<int>("timeout_ms", m_config.timeout_ms);
        m_config.enable_model_analysis = pt.get<bool>("enable_model_analysis", m_config.enable_model_analysis);
        m_config.enable_settings_optimization = pt.get<bool>("enable_settings_optimization", m_config.enable_settings_optimization);
        m_config.enable_pre_slice_check = pt.get<bool>("enable_pre_slice_check", m_config.enable_pre_slice_check);
        m_config.enable_post_slice_analysis = pt.get<bool>("enable_post_slice_analysis", m_config.enable_post_slice_analysis);
        m_config.auto_analyze_on_load = pt.get<bool>("auto_analyze_on_load", m_config.auto_analyze_on_load);
        m_config.analysis_debounce_ms = pt.get<int>("analysis_debounce_ms", m_config.analysis_debounce_ms);
        m_config.enable_offline_fallback = pt.get<bool>("enable_offline_fallback", m_config.enable_offline_fallback);

        BOOST_LOG_TRIVIAL(info) << "AI Plugin config loaded from " << config_path;

    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(warning) << "Failed to load AI Plugin config: " << e.what();
    }
}

void AIPlugin::saveConfig(const std::string& config_path)
{
    try {
        boost::property_tree::ptree pt;

        pt.put("server_url", m_config.server_url);
        pt.put("api_key", m_config.api_key);
        pt.put("timeout_ms", m_config.timeout_ms);
        pt.put("enable_model_analysis", m_config.enable_model_analysis);
        pt.put("enable_settings_optimization", m_config.enable_settings_optimization);
        pt.put("enable_pre_slice_check", m_config.enable_pre_slice_check);
        pt.put("enable_post_slice_analysis", m_config.enable_post_slice_analysis);
        pt.put("auto_analyze_on_load", m_config.auto_analyze_on_load);
        pt.put("analysis_debounce_ms", m_config.analysis_debounce_ms);
        pt.put("enable_offline_fallback", m_config.enable_offline_fallback);

        boost::property_tree::write_json(config_path, pt);
        BOOST_LOG_TRIVIAL(debug) << "AI Plugin config saved to " << config_path;

    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(warning) << "Failed to save AI Plugin config: " << e.what();
    }
}

// =============================================================================
// Helper Methods
// =============================================================================

std::string AIPlugin::generateSuggestionId() const
{
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()
    ).count();

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 0xFFFF);

    std::ostringstream oss;
    oss << "ai-" << std::hex << timestamp << "-" << dis(gen);
    return oss.str();
}

int64_t AIPlugin::currentTimestampMs() const
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}

} // namespace OrcaPlugin
