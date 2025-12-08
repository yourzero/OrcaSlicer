/**
 * OrcaSlicer Plugin API
 *
 * This header defines the plugin interface for extending OrcaSlicer with
 * custom functionality. Plugins can hook into various stages of the
 * slicing workflow to provide analysis, suggestions, and modifications.
 *
 * Part of the OrcaSlicer AI Plugin Project
 * https://github.com/yourzero/orca-slicer-plugin-ai
 */

#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <optional>
#include <variant>
#include <map>

namespace OrcaPlugin {

// Forward declarations
struct ModelAnalysis;
struct PrintSettings;
struct SliceResult;
struct PluginSuggestion;

// =============================================================================
// Version and Capability Definitions
// =============================================================================

constexpr int PLUGIN_API_VERSION_MAJOR = 1;
constexpr int PLUGIN_API_VERSION_MINOR = 0;
constexpr int PLUGIN_API_VERSION_PATCH = 0;

/**
 * Plugin capabilities that can be queried
 */
enum class PluginCapability : uint32_t {
    None                = 0,
    ModelAnalysis       = 1 << 0,   // Can analyze model geometry
    SettingsOptimization = 1 << 1,  // Can suggest settings changes
    PreSliceHook        = 1 << 2,   // Wants to be called before slicing
    PostSliceHook       = 1 << 3,   // Wants to be called after slicing
    UIPanel             = 1 << 4,   // Provides a UI panel
    GCodeModification   = 1 << 5,   // Can modify generated G-code
    RealTimeAnalysis    = 1 << 6,   // Supports real-time analysis during editing
};

inline PluginCapability operator|(PluginCapability a, PluginCapability b) {
    return static_cast<PluginCapability>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

inline PluginCapability operator&(PluginCapability a, PluginCapability b) {
    return static_cast<PluginCapability>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}

inline bool hasCapability(PluginCapability caps, PluginCapability query) {
    return (static_cast<uint32_t>(caps) & static_cast<uint32_t>(query)) != 0;
}

// =============================================================================
// Geometry Data Structures
// =============================================================================

struct Vec3 {
    double x, y, z;

    Vec3() : x(0), y(0), z(0) {}
    Vec3(double x, double y, double z) : x(x), y(y), z(z) {}
};

struct BoundingBox3 {
    Vec3 min;
    Vec3 max;

    Vec3 size() const { return Vec3(max.x - min.x, max.y - min.y, max.z - min.z); }
    Vec3 center() const {
        return Vec3((min.x + max.x) / 2, (min.y + max.y) / 2, (min.z + max.z) / 2);
    }
    double volume() const {
        auto s = size();
        return s.x * s.y * s.z;
    }
};

struct Triangle {
    Vec3 v0, v1, v2;
    Vec3 normal;
};

// =============================================================================
// Model Analysis Structures
// =============================================================================

/**
 * Geometric features detected in the model
 */
struct GeometricFeatures {
    // Basic metrics
    double total_volume_mm3 = 0;
    double surface_area_mm2 = 0;
    double bounding_volume_mm3 = 0;

    // Structural analysis
    double min_wall_thickness_mm = 0;
    double avg_wall_thickness_mm = 0;
    int thin_wall_count = 0;              // Walls thinner than 2 perimeters

    // Overhang analysis
    double overhang_area_mm2 = 0;
    double max_overhang_angle_deg = 0;
    int critical_overhang_count = 0;      // Overhangs > 45 degrees

    // Bridge detection
    int bridge_count = 0;
    double max_bridge_length_mm = 0;

    // Support requirements
    double estimated_support_volume_mm3 = 0;
    bool requires_supports = false;

    // Complexity metrics
    int hole_count = 0;
    int island_count = 0;                 // Disconnected parts per layer
    double geometric_complexity = 0;       // 0-1 scale

    // Height analysis
    double model_height_mm = 0;
    int estimated_layer_count = 0;
};

/**
 * Information about a single model/object in the scene
 */
struct ModelObjectInfo {
    std::string name;
    std::string source_file;
    int object_id = -1;

    BoundingBox3 bounding_box;
    GeometricFeatures features;

    // Per-volume breakdown (for multi-part objects)
    std::vector<std::string> volume_names;
    std::vector<double> volume_sizes_mm3;
};

/**
 * Complete analysis of all models on the build plate
 */
struct ModelAnalysis {
    std::vector<ModelObjectInfo> objects;

    // Build plate utilization
    double build_plate_area_mm2 = 0;
    double used_area_mm2 = 0;
    double utilization_percent = 0;

    // Aggregate metrics
    double total_print_volume_mm3 = 0;
    double total_surface_area_mm2 = 0;
    int total_object_count = 0;

    // Timestamp for caching
    int64_t analysis_timestamp_ms = 0;
};

// =============================================================================
// Print Settings Structures
// =============================================================================

/**
 * Print quality/speed goal for optimization
 */
enum class PrintGoal {
    Balanced,           // Default balanced settings
    MaxSpeed,           // Minimize print time
    MaxQuality,         // Best surface finish
    MaxStrength,        // Structural integrity
    MinMaterial,        // Minimize filament usage
    MinSupports,        // Reduce support requirements
};

/**
 * Current print settings (read from OrcaSlicer)
 */
struct PrintSettings {
    // Layer settings
    double layer_height_mm = 0.2;
    double first_layer_height_mm = 0.2;

    // Perimeter/wall settings
    int perimeter_count = 2;              // "walls" in OrcaSlicer UI
    double perimeter_speed_mm_s = 60;
    double external_perimeter_speed_mm_s = 30;

    // Infill settings
    double infill_density_percent = 15;
    std::string infill_pattern = "grid";  // grid, gyroid, honeycomb, etc.
    double infill_speed_mm_s = 80;

    // Top/bottom settings
    int top_solid_layers = 4;
    int bottom_solid_layers = 3;
    double top_solid_infill_speed_mm_s = 50;

    // Support settings
    bool supports_enabled = false;
    std::string support_type = "normal";  // normal, tree, organic
    double support_density_percent = 15;

    // Speed settings
    double travel_speed_mm_s = 150;
    double first_layer_speed_mm_s = 20;

    // Temperature settings
    double nozzle_temp_c = 200;
    double bed_temp_c = 60;

    // Retraction
    double retraction_length_mm = 0.8;
    double retraction_speed_mm_s = 30;

    // Material info
    std::string filament_type = "PLA";
    double filament_diameter_mm = 1.75;
    double filament_density_g_cm3 = 1.24;

    // Printer info
    std::string printer_model;
    double nozzle_diameter_mm = 0.4;
    Vec3 build_volume;

    // Current optimization goal
    PrintGoal goal = PrintGoal::Balanced;

    // Raw settings map for advanced access
    std::map<std::string, std::string> raw_settings;
};

// =============================================================================
// Slice Result Structures
// =============================================================================

/**
 * Statistics from a completed slice
 */
struct SliceStatistics {
    // Time estimates
    double estimated_print_time_seconds = 0;
    double estimated_print_time_silent_seconds = 0;  // Silent/stealth mode

    // Filament usage
    double filament_used_mm = 0;
    double filament_used_g = 0;
    double filament_cost = 0;

    // Layer breakdown
    int total_layers = 0;
    double total_extrusion_length_mm = 0;

    // Feature breakdown (time per feature type)
    double time_perimeters_s = 0;
    double time_infill_s = 0;
    double time_supports_s = 0;
    double time_travel_s = 0;
    double time_retractions_s = 0;

    // Quality indicators
    int seam_count = 0;
    int retraction_count = 0;
    int tool_change_count = 0;
};

/**
 * Per-layer analysis data
 */
struct LayerInfo {
    int layer_index = 0;
    double z_height_mm = 0;
    double layer_height_mm = 0;

    double perimeter_length_mm = 0;
    double infill_length_mm = 0;
    double support_length_mm = 0;

    int island_count = 0;
    double print_time_s = 0;
};

/**
 * Complete slice result data
 */
struct SliceResult {
    bool success = false;
    std::string error_message;

    SliceStatistics stats;
    std::vector<LayerInfo> layers;

    // G-code info
    std::string gcode_path;
    size_t gcode_size_bytes = 0;

    // Warnings detected during slicing
    std::vector<std::string> warnings;
};

// =============================================================================
// Plugin Suggestion System
// =============================================================================

/**
 * Severity/priority of a suggestion
 */
enum class SuggestionSeverity {
    Info,       // Informational, no action needed
    Tip,        // Helpful optimization tip
    Warning,    // Something that might cause issues
    Critical,   // Likely to cause print failure
};

/**
 * Category of optimization
 */
enum class SuggestionCategory {
    PrintTime,      // Speed optimization
    Quality,        // Surface finish / accuracy
    Strength,       // Structural integrity
    Material,       // Filament usage
    Supports,       // Support optimization
    Reliability,    // Print success rate
    Temperature,    // Thermal optimization
    General,        // Other
};

/**
 * A setting change recommendation
 */
struct SettingChange {
    std::string setting_key;      // Internal setting name
    std::string display_name;     // Human-readable name
    std::string current_value;
    std::string suggested_value;
    std::string unit;             // mm, %, degrees, etc.
};

/**
 * A single suggestion from the AI/plugin
 */
struct PluginSuggestion {
    std::string id;               // Unique identifier for tracking
    std::string title;            // Short title
    std::string description;      // Detailed explanation
    std::string rationale;        // Why this suggestion is being made

    SuggestionSeverity severity = SuggestionSeverity::Tip;
    SuggestionCategory category = SuggestionCategory::General;

    // Setting changes this suggestion would make
    std::vector<SettingChange> changes;

    // Estimated impact
    std::optional<double> estimated_time_change_percent;
    std::optional<double> estimated_material_change_percent;
    std::optional<double> estimated_quality_impact;  // -1 to 1 scale

    // For UI
    bool dismissed = false;
    bool applied = false;
    int64_t created_timestamp_ms = 0;
};

// =============================================================================
// Plugin Interface
// =============================================================================

/**
 * Plugin metadata returned during registration
 */
struct PluginInfo {
    std::string id;               // Unique plugin identifier
    std::string name;             // Display name
    std::string version;
    std::string author;
    std::string description;
    std::string website;

    int api_version_major = PLUGIN_API_VERSION_MAJOR;
    int api_version_minor = PLUGIN_API_VERSION_MINOR;

    PluginCapability capabilities = PluginCapability::None;
};

/**
 * Context passed to plugin hooks
 */
struct PluginContext {
    // Current state
    ModelAnalysis model_analysis;
    PrintSettings current_settings;
    std::optional<SliceResult> last_slice_result;

    // User's current goal
    PrintGoal user_goal = PrintGoal::Balanced;

    // Session info
    std::string session_id;
    int64_t session_start_ms = 0;
};

/**
 * Result returned from plugin analysis
 */
struct PluginResult {
    bool success = true;
    std::string error_message;

    std::vector<PluginSuggestion> suggestions;

    // Optional: structured data for UI
    std::map<std::string, std::string> metadata;
};

/**
 * Base interface that all plugins must implement
 */
class IPlugin {
public:
    virtual ~IPlugin() = default;

    // ==========================================================================
    // Required Methods
    // ==========================================================================

    /**
     * Get plugin metadata
     */
    virtual PluginInfo getInfo() const = 0;

    /**
     * Initialize the plugin
     * @param config_path Path to plugin configuration directory
     * @return true if initialization succeeded
     */
    virtual bool initialize(const std::string& config_path) = 0;

    /**
     * Shutdown the plugin, release resources
     */
    virtual void shutdown() = 0;

    // ==========================================================================
    // Hook Methods (implement based on capabilities)
    // ==========================================================================

    /**
     * Called when model(s) are loaded or modified
     * Capability: ModelAnalysis
     */
    virtual PluginResult onModelChanged(const PluginContext& ctx) {
        return PluginResult{};
    }

    /**
     * Called when print settings are modified
     * Capability: SettingsOptimization
     */
    virtual PluginResult onSettingsChanged(const PluginContext& ctx) {
        return PluginResult{};
    }

    /**
     * Called just before slicing begins
     * Capability: PreSliceHook
     * @return Suggestions that should be shown before proceeding
     */
    virtual PluginResult onPreSlice(const PluginContext& ctx) {
        return PluginResult{};
    }

    /**
     * Called after slicing completes
     * Capability: PostSliceHook
     */
    virtual PluginResult onPostSlice(const PluginContext& ctx) {
        return PluginResult{};
    }

    /**
     * Request full analysis with given goal
     * Called when user explicitly asks for suggestions
     */
    virtual PluginResult analyzeAndSuggest(const PluginContext& ctx, PrintGoal goal) {
        return PluginResult{};
    }

    // ==========================================================================
    // UI Methods (optional)
    // ==========================================================================

    /**
     * Called to render plugin UI panel
     * Capability: UIPanel
     * Uses ImGui for rendering
     */
    virtual void renderUI(/* ImGui context would go here */) {}

    /**
     * Get custom CSS/styling for web-based UI
     */
    virtual std::string getUIStyles() const { return ""; }
};

// =============================================================================
// Plugin Factory Function Types
// =============================================================================

/**
 * Function signature for plugin creation
 * Plugins must export: extern "C" IPlugin* createPlugin()
 */
using PluginCreateFunc = IPlugin* (*)();

/**
 * Function signature for plugin destruction
 * Plugins must export: extern "C" void destroyPlugin(IPlugin*)
 */
using PluginDestroyFunc = void (*)(IPlugin*);

} // namespace OrcaPlugin
