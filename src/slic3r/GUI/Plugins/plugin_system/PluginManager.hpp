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
