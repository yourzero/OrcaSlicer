# OrcaSlicer AI Plugin Integration Instructions

## For LLM Integration

These instructions describe how to integrate the AI plugin system into OrcaSlicer. The integration consists of:
1. Creating new plugin system files
2. Modifying OrcaSlicer's build system (CMakeLists.txt)
3. Modifying OrcaSlicer's core files (MainFrame, Plater, BackgroundSlicingProcess)

---

## Part 1: Create New Files

### Directory Structure

Create the following directory structure inside `src/slic3r/GUI/`:

```
src/slic3r/GUI/Plugins/
├── plugin_system/
│   ├── PluginAPI.hpp
│   ├── PluginManager.hpp
│   ├── PluginManager.cpp
│   ├── OrcaSlicerHooks.hpp
│   ├── OrcaSlicerHooks.cpp
│   ├── SuggestionPanel.hpp
│   └── SuggestionPanel.cpp
└── ai_plugin/
    ├── AIPlugin.hpp
    ├── AIPlugin.cpp
    ├── HttpClient.hpp
    └── HttpClient.cpp
```

### File Contents

#### 1. `src/slic3r/GUI/Plugins/plugin_system/PluginAPI.hpp`

This is the core API defining the plugin interface, data structures, and capabilities.

```cpp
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
```

---

#### 2. `src/slic3r/GUI/Plugins/plugin_system/PluginManager.hpp`

```cpp
/**
 * OrcaSlicer Plugin Manager
 *
 * Handles plugin lifecycle, loading, and event dispatch.
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#pragma once

#include "PluginAPI.hpp"
#include <memory>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <functional>

namespace OrcaPlugin {

/**
 * Plugin loading error information
 */
struct PluginLoadError {
    std::string plugin_path;
    std::string error_message;
};

/**
 * Plugin state tracking
 */
enum class PluginState {
    Unloaded,
    Loaded,
    Initialized,
    Error,
    Disabled,
};

/**
 * Wrapper for loaded plugin with metadata
 */
struct LoadedPlugin {
    std::string path;
    PluginInfo info;
    PluginState state = PluginState::Unloaded;
    std::string error_message;

    // Plugin instance (owned by PluginManager)
    IPlugin* instance = nullptr;

    // Dynamic library handle
    void* library_handle = nullptr;
    PluginDestroyFunc destroy_func = nullptr;
};

/**
 * Callback for plugin events
 */
using PluginEventCallback = std::function<void(const std::string& plugin_id, const PluginResult& result)>;

/**
 * Configuration for the plugin manager
 */
struct PluginManagerConfig {
    // Directories to search for plugins
    std::vector<std::string> plugin_directories;

    // Path to store plugin configurations
    std::string config_directory;

    // Whether to auto-load plugins on startup
    bool auto_load = true;

    // Whether to enable built-in plugins
    bool enable_builtin_plugins = true;

    // Timeout for plugin operations (ms)
    int operation_timeout_ms = 5000;

    // Maximum concurrent plugin operations
    int max_concurrent_ops = 4;
};

/**
 * Central manager for all plugins
 */
class PluginManager {
public:
    /**
     * Get the singleton instance
     */
    static PluginManager& instance();

    // Disable copying
    PluginManager(const PluginManager&) = delete;
    PluginManager& operator=(const PluginManager&) = delete;

    // ==========================================================================
    // Lifecycle Management
    // ==========================================================================

    std::vector<PluginLoadError> initialize(const PluginManagerConfig& config);
    void shutdown();
    bool isInitialized() const { return m_initialized; }

    // ==========================================================================
    // Plugin Loading
    // ==========================================================================

    bool loadPlugin(const std::string& plugin_path);
    bool unloadPlugin(const std::string& plugin_id);
    bool reloadPlugin(const std::string& plugin_id);
    std::vector<PluginLoadError> loadAllPlugins();
    bool registerBuiltinPlugin(std::unique_ptr<IPlugin> plugin);

    // ==========================================================================
    // Plugin Queries
    // ==========================================================================

    std::vector<PluginInfo> getLoadedPlugins() const;
    std::vector<PluginInfo> getPluginsWithCapability(PluginCapability cap) const;
    const LoadedPlugin* getPlugin(const std::string& plugin_id) const;
    bool isPluginActive(const std::string& plugin_id) const;
    bool setPluginEnabled(const std::string& plugin_id, bool enabled);

    // ==========================================================================
    // Event Dispatch
    // ==========================================================================

    std::vector<PluginResult> dispatchModelChanged(const PluginContext& ctx);
    std::vector<PluginResult> dispatchSettingsChanged(const PluginContext& ctx);
    std::vector<PluginResult> dispatchPreSlice(const PluginContext& ctx);
    std::vector<PluginResult> dispatchPostSlice(const PluginContext& ctx);
    std::vector<PluginResult> requestAnalysis(const PluginContext& ctx, PrintGoal goal);

    // ==========================================================================
    // Event Callbacks
    // ==========================================================================

    void setResultCallback(PluginEventCallback callback);
    void clearResultCallback();

    // ==========================================================================
    // Configuration
    // ==========================================================================

    const PluginManagerConfig& getConfig() const { return m_config; }
    void updateConfig(const PluginManagerConfig& config);

private:
    PluginManager() = default;
    ~PluginManager();

    // Plugin loading helpers
    bool loadPluginFromLibrary(const std::string& path);
    void unloadPluginInternal(LoadedPlugin& plugin);
    std::vector<std::string> scanPluginDirectories() const;

    // Event dispatch helper
    template<typename Func>
    std::vector<PluginResult> dispatchToPlugins(
        PluginCapability required_cap,
        Func&& func
    );

    // Member variables
    bool m_initialized = false;
    PluginManagerConfig m_config;

    mutable std::mutex m_plugins_mutex;
    std::unordered_map<std::string, LoadedPlugin> m_plugins;

    // Built-in plugins (owned)
    std::vector<std::unique_ptr<IPlugin>> m_builtin_plugins;

    PluginEventCallback m_result_callback;
};

} // namespace OrcaPlugin
```

---

**NOTE**: The remaining header and implementation files (PluginManager.cpp, OrcaSlicerHooks.hpp/cpp, SuggestionPanel.hpp/cpp, AIPlugin.hpp/cpp, HttpClient.hpp/cpp) follow the same pattern. They should be copied from the reference repository at: https://github.com/yourzero/orca-slicer-plugin-ai

For brevity, I'll describe the key modifications needed to OrcaSlicer core files.

---

## Part 2: Modify OrcaSlicer Build System

### `src/slic3r/CMakeLists.txt`

Find the `SLIC3R_GUI_SOURCES` variable (it's a long list of source files). Add the following entries **before the closing `)` of the list**:

```cmake
    # AI Plugin System
    GUI/Plugins/plugin_system/PluginAPI.hpp
    GUI/Plugins/plugin_system/PluginManager.hpp
    GUI/Plugins/plugin_system/PluginManager.cpp
    GUI/Plugins/plugin_system/OrcaSlicerHooks.hpp
    GUI/Plugins/plugin_system/OrcaSlicerHooks.cpp
    GUI/Plugins/plugin_system/SuggestionPanel.hpp
    GUI/Plugins/plugin_system/SuggestionPanel.cpp
    GUI/Plugins/ai_plugin/AIPlugin.hpp
    GUI/Plugins/ai_plugin/AIPlugin.cpp
    GUI/Plugins/ai_plugin/HttpClient.hpp
    GUI/Plugins/ai_plugin/HttpClient.cpp
```

Then, find the `target_include_directories` call for `libslic3r_gui` and add:

```cmake
target_include_directories(libslic3r_gui PRIVATE GUI/Plugins)
```

---

## Part 3: Modify OrcaSlicer Core Files

### A. `src/slic3r/GUI/MainFrame.hpp`

**Location**: Find the `shutdown()` method declaration (around line 255)

**Add after `shutdown()`**:

```cpp
    // AI Plugin System
    void        initializePluginSystem();
```

---

### B. `src/slic3r/GUI/MainFrame.cpp`

**1. Add includes near the top of the file (after other includes)**:

```cpp
// AI Plugin System
#include "Plugins/plugin_system/OrcaSlicerHooks.hpp"
#include "Plugins/plugin_system/PluginManager.hpp"
#include "Plugins/ai_plugin/AIPlugin.hpp"
```

**2. Find where `m_loaded = true;` is set in the MainFrame constructor**:

Look for a line like:
```cpp
m_loaded = true;
```

**Add immediately after that line**:
```cpp
    // Initialize AI Plugin System
    initializePluginSystem();
```

**3. Find the `MainFrame::shutdown()` method and add at the BEGINNING**:

```cpp
void MainFrame::shutdown()
{
    // Shutdown AI Plugin System
    try {
        OrcaPlugin::OrcaSlicerIntegration::instance().shutdown();
        OrcaPlugin::PluginManager::instance().shutdown();
    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(warning) << "AI Plugin shutdown error: " << e.what();
    }

    // ... rest of existing shutdown code ...
```

**4. Add the implementation at the end of the file**:

```cpp
void MainFrame::initializePluginSystem()
{
    try {
        BOOST_LOG_TRIVIAL(info) << "Initializing AI Plugin System...";

        // Get OrcaSlicer data directory
        std::string data_dir = boost::filesystem::path(
            Slic3r::data_dir()).string();

        // Initialize the integration layer
        OrcaPlugin::IntegrationConfig config;
        config.auto_show_suggestions = true;
        config.block_on_critical = false;
        config.max_visible_suggestions = 10;

        if (!OrcaPlugin::OrcaSlicerIntegration::instance().initialize(data_dir, config)) {
            BOOST_LOG_TRIVIAL(warning) << "Failed to initialize AI Plugin integration";
            return;
        }

        // Register the built-in AI plugin
        auto ai_plugin = std::make_unique<OrcaPlugin::AIPlugin>();
        if (!OrcaPlugin::PluginManager::instance().registerBuiltinPlugin(std::move(ai_plugin))) {
            BOOST_LOG_TRIVIAL(warning) << "Failed to register AI plugin";
        }

        BOOST_LOG_TRIVIAL(info) << "AI Plugin System initialized successfully";

    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(error) << "AI Plugin initialization error: " << e.what();
    }
}
```

---

### C. `src/slic3r/GUI/Plater.cpp`

**1. Add include near other includes**:

```cpp
// AI Plugin System
#include "Plugins/plugin_system/OrcaSlicerHooks.hpp"
```

**2. Find the `load_model_objects()` function**:

This function loads model objects. Look for a function with a signature like:
```cpp
std::vector<size_t> Plater::priv::load_model_objects(...)
```

**At the END of this function, just before the final `return` statement**, add:

```cpp
    // Notify AI Plugin System about model changes
    try {
        std::vector<OrcaPlugin::ModelObjectInfo> plugin_objects;
        for (const auto idx : obj_idxs) {
            if (idx < model.objects.size()) {
                const auto* obj = model.objects[idx];
                OrcaPlugin::ModelObjectInfo info;
                info.name = obj->name;
                info.object_id = static_cast<int>(idx);

                // Get bounding box
                auto bb = obj->bounding_box_exact();
                info.bounding_box.min = OrcaPlugin::Vec3(bb.min.x(), bb.min.y(), bb.min.z());
                info.bounding_box.max = OrcaPlugin::Vec3(bb.max.x(), bb.max.y(), bb.max.z());

                // Get volume info
                for (const auto* vol : obj->volumes) {
                    info.features.total_volume_mm3 += vol->mesh().volume();
                }

                plugin_objects.push_back(info);
            }
        }

        if (!plugin_objects.empty()) {
            OrcaPlugin::PrintSettings settings;
            // Copy basic settings from current config
            // settings.layer_height_mm = config.layer_height.value;
            // ... etc

            OrcaPlugin::OrcaSlicerIntegration::instance().onModelLoaded(plugin_objects, settings);
        }
    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(warning) << "AI Plugin model notification error: " << e.what();
    }
```

---

### D. `src/slic3r/GUI/BackgroundSlicingProcess.cpp`

**1. Add include near other includes**:

```cpp
// AI Plugin System
#include "Plugins/plugin_system/OrcaSlicerHooks.hpp"
```

**2. Find where slicing completes successfully**:

Look for a section in `thread_proc()` that handles `STATE_FINISHED`. There should be a `wxQueueEvent` call.

**Add after the `wxQueueEvent` call**:

```cpp
    // Notify AI Plugin System about slice completion
    try {
        OrcaPlugin::SliceResult plugin_result;
        plugin_result.success = true;

        // Copy statistics if available
        // plugin_result.stats.estimated_print_time_seconds = ...
        // plugin_result.stats.filament_used_mm = ...

        OrcaPlugin::OrcaSlicerIntegration::instance().onPostSlice(plugin_result);
    } catch (const std::exception& e) {
        BOOST_LOG_TRIVIAL(warning) << "AI Plugin post-slice notification error: " << e.what();
    }
```

---

## Summary of Changes

| File | Change Type | Description |
|------|-------------|-------------|
| `src/slic3r/GUI/Plugins/**` | NEW | All plugin system files (10 files) |
| `src/slic3r/CMakeLists.txt` | MODIFY | Add plugin sources to build |
| `src/slic3r/GUI/MainFrame.hpp` | MODIFY | Add `initializePluginSystem()` declaration |
| `src/slic3r/GUI/MainFrame.cpp` | MODIFY | Add includes, init call, shutdown, and implementation |
| `src/slic3r/GUI/Plater.cpp` | MODIFY | Add include and model loading hook |
| `src/slic3r/GUI/BackgroundSlicingProcess.cpp` | MODIFY | Add include and post-slice hook |

---

## Notes for Implementation

1. **Finding the right locations**: The exact line numbers may vary between OrcaSlicer versions. Use the surrounding code context to find the correct locations.

2. **Error handling**: All plugin calls are wrapped in try-catch to prevent crashes if the plugin system has issues.

3. **Logging**: Uses OrcaSlicer's existing `BOOST_LOG_TRIVIAL` for consistent logging.

4. **Data conversion**: The model and settings conversion code is simplified. Full implementation would extract more data from OrcaSlicer's internal structures.

5. **Build dependencies**: The plugin system uses standard C++17 features and has minimal dependencies. libcurl is optional (used for HTTP if available).

---

## Testing the Integration

1. Build OrcaSlicer with the changes
2. Launch OrcaSlicer - check logs for "AI Plugin System initialized successfully"
3. Load a model - the plugin system should receive the model notification
4. Slice the model - the plugin system should receive the post-slice notification

The AI plugin will attempt to connect to `http://localhost:8080` by default for AI analysis. If no server is running, it will operate in offline mode.