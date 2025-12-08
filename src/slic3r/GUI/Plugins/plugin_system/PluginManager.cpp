/**
 * OrcaSlicer Plugin Manager Implementation
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#include "PluginManager.hpp"

#include <boost/log/trivial.hpp>
#include <boost/filesystem.hpp>
#include <algorithm>
#include <chrono>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace OrcaPlugin {

// =============================================================================
// Singleton Instance
// =============================================================================

PluginManager& PluginManager::instance()
{
    static PluginManager instance;
    return instance;
}

PluginManager::~PluginManager()
{
    shutdown();
}

// =============================================================================
// Lifecycle Management
// =============================================================================

std::vector<PluginLoadError> PluginManager::initialize(const PluginManagerConfig& config)
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);

    if (m_initialized) {
        BOOST_LOG_TRIVIAL(warning) << "PluginManager already initialized";
        return {};
    }

    m_config = config;
    std::vector<PluginLoadError> errors;

    BOOST_LOG_TRIVIAL(info) << "Initializing PluginManager...";
    BOOST_LOG_TRIVIAL(info) << "  Config directory: " << config.config_directory;
    BOOST_LOG_TRIVIAL(info) << "  Plugin directories: " << config.plugin_directories.size();
    BOOST_LOG_TRIVIAL(info) << "  Auto-load: " << (config.auto_load ? "yes" : "no");
    BOOST_LOG_TRIVIAL(info) << "  Built-in plugins: " << (config.enable_builtin_plugins ? "enabled" : "disabled");

    // Create config directory if it doesn't exist
    if (!config.config_directory.empty()) {
        boost::filesystem::path config_path(config.config_directory);
        if (!boost::filesystem::exists(config_path)) {
            try {
                boost::filesystem::create_directories(config_path);
            } catch (const std::exception& e) {
                BOOST_LOG_TRIVIAL(warning) << "Failed to create plugin config directory: " << e.what();
            }
        }
    }

    // Auto-load plugins if enabled
    if (config.auto_load) {
        errors = loadAllPlugins();
    }

    m_initialized = true;
    BOOST_LOG_TRIVIAL(info) << "PluginManager initialized with " << m_plugins.size() << " plugins";

    return errors;
}

void PluginManager::shutdown()
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);

    if (!m_initialized) {
        return;
    }

    BOOST_LOG_TRIVIAL(info) << "Shutting down PluginManager...";

    // Shutdown all plugins
    for (auto& [id, plugin] : m_plugins) {
        if (plugin.instance && plugin.state == PluginState::Initialized) {
            try {
                plugin.instance->shutdown();
            } catch (const std::exception& e) {
                BOOST_LOG_TRIVIAL(warning) << "Error shutting down plugin " << id << ": " << e.what();
            }
        }
        unloadPluginInternal(plugin);
    }
    m_plugins.clear();

    // Clear built-in plugins
    for (auto& plugin : m_builtin_plugins) {
        if (plugin) {
            try {
                plugin->shutdown();
            } catch (const std::exception& e) {
                BOOST_LOG_TRIVIAL(warning) << "Error shutting down built-in plugin: " << e.what();
            }
        }
    }
    m_builtin_plugins.clear();

    m_result_callback = nullptr;
    m_initialized = false;

    BOOST_LOG_TRIVIAL(info) << "PluginManager shutdown complete";
}

// =============================================================================
// Plugin Loading
// =============================================================================

bool PluginManager::loadPlugin(const std::string& plugin_path)
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);
    return loadPluginFromLibrary(plugin_path);
}

bool PluginManager::loadPluginFromLibrary(const std::string& path)
{
    BOOST_LOG_TRIVIAL(info) << "Loading plugin from: " << path;

#ifdef _WIN32
    HMODULE handle = LoadLibraryA(path.c_str());
    if (!handle) {
        BOOST_LOG_TRIVIAL(error) << "Failed to load plugin library: " << path;
        return false;
    }

    auto create_func = reinterpret_cast<PluginCreateFunc>(GetProcAddress(handle, "createPlugin"));
    auto destroy_func = reinterpret_cast<PluginDestroyFunc>(GetProcAddress(handle, "destroyPlugin"));
#else
    void* handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        BOOST_LOG_TRIVIAL(error) << "Failed to load plugin library: " << path << " - " << dlerror();
        return false;
    }

    auto create_func = reinterpret_cast<PluginCreateFunc>(dlsym(handle, "createPlugin"));
    auto destroy_func = reinterpret_cast<PluginDestroyFunc>(dlsym(handle, "destroyPlugin"));
#endif

    if (!create_func || !destroy_func) {
        BOOST_LOG_TRIVIAL(error) << "Plugin missing required exports: " << path;
#ifdef _WIN32
        FreeLibrary(handle);
#else
        dlclose(handle);
#endif
        return false;
    }

    // Create plugin instance
    IPlugin* instance = create_func();
    if (!instance) {
        BOOST_LOG_TRIVIAL(error) << "Failed to create plugin instance: " << path;
#ifdef _WIN32
        FreeLibrary(handle);
#else
        dlclose(handle);
#endif
        return false;
    }

    // Get plugin info
    PluginInfo info = instance->getInfo();

    // Check if plugin already loaded
    if (m_plugins.count(info.id)) {
        BOOST_LOG_TRIVIAL(warning) << "Plugin already loaded: " << info.id;
        destroy_func(instance);
#ifdef _WIN32
        FreeLibrary(handle);
#else
        dlclose(handle);
#endif
        return false;
    }

    // Initialize plugin
    std::string plugin_config_dir = m_config.config_directory + "/" + info.id;
    if (!instance->initialize(plugin_config_dir)) {
        BOOST_LOG_TRIVIAL(error) << "Failed to initialize plugin: " << info.id;
        destroy_func(instance);
#ifdef _WIN32
        FreeLibrary(handle);
#else
        dlclose(handle);
#endif
        return false;
    }

    // Register plugin
    LoadedPlugin loaded;
    loaded.path = path;
    loaded.info = info;
    loaded.state = PluginState::Initialized;
    loaded.instance = instance;
    loaded.library_handle = handle;
    loaded.destroy_func = destroy_func;

    m_plugins[info.id] = loaded;

    BOOST_LOG_TRIVIAL(info) << "Loaded plugin: " << info.name << " v" << info.version << " (" << info.id << ")";
    return true;
}

bool PluginManager::unloadPlugin(const std::string& plugin_id)
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);

    auto it = m_plugins.find(plugin_id);
    if (it == m_plugins.end()) {
        BOOST_LOG_TRIVIAL(warning) << "Plugin not found: " << plugin_id;
        return false;
    }

    unloadPluginInternal(it->second);
    m_plugins.erase(it);

    BOOST_LOG_TRIVIAL(info) << "Unloaded plugin: " << plugin_id;
    return true;
}

void PluginManager::unloadPluginInternal(LoadedPlugin& plugin)
{
    if (plugin.instance) {
        if (plugin.state == PluginState::Initialized) {
            try {
                plugin.instance->shutdown();
            } catch (...) {
                // Ignore shutdown errors
            }
        }

        if (plugin.destroy_func) {
            plugin.destroy_func(plugin.instance);
        }
        plugin.instance = nullptr;
    }

    if (plugin.library_handle) {
#ifdef _WIN32
        FreeLibrary(static_cast<HMODULE>(plugin.library_handle));
#else
        dlclose(plugin.library_handle);
#endif
        plugin.library_handle = nullptr;
    }

    plugin.state = PluginState::Unloaded;
}

bool PluginManager::reloadPlugin(const std::string& plugin_id)
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);

    auto it = m_plugins.find(plugin_id);
    if (it == m_plugins.end()) {
        return false;
    }

    std::string path = it->second.path;
    unloadPluginInternal(it->second);
    m_plugins.erase(it);

    return loadPluginFromLibrary(path);
}

std::vector<PluginLoadError> PluginManager::loadAllPlugins()
{
    std::vector<PluginLoadError> errors;
    auto plugin_paths = scanPluginDirectories();

    for (const auto& path : plugin_paths) {
        if (!loadPluginFromLibrary(path)) {
            errors.push_back({path, "Failed to load plugin"});
        }
    }

    return errors;
}

std::vector<std::string> PluginManager::scanPluginDirectories() const
{
    std::vector<std::string> plugins;

#ifdef _WIN32
    const std::string extension = ".dll";
#elif defined(__APPLE__)
    const std::string extension = ".dylib";
#else
    const std::string extension = ".so";
#endif

    for (const auto& dir : m_config.plugin_directories) {
        boost::filesystem::path plugin_dir(dir);
        if (!boost::filesystem::exists(plugin_dir)) {
            continue;
        }

        try {
            for (const auto& entry : boost::filesystem::directory_iterator(plugin_dir)) {
                if (entry.path().extension() == extension) {
                    plugins.push_back(entry.path().string());
                }
            }
        } catch (const std::exception& e) {
            BOOST_LOG_TRIVIAL(warning) << "Error scanning plugin directory " << dir << ": " << e.what();
        }
    }

    return plugins;
}

bool PluginManager::registerBuiltinPlugin(std::unique_ptr<IPlugin> plugin)
{
    if (!plugin) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_plugins_mutex);

    if (!m_config.enable_builtin_plugins) {
        BOOST_LOG_TRIVIAL(info) << "Built-in plugins are disabled, skipping registration";
        return false;
    }

    PluginInfo info = plugin->getInfo();

    // Check if plugin already registered
    if (m_plugins.count(info.id)) {
        BOOST_LOG_TRIVIAL(warning) << "Plugin already registered: " << info.id;
        return false;
    }

    // Initialize plugin
    std::string plugin_config_dir = m_config.config_directory + "/" + info.id;
    if (!plugin->initialize(plugin_config_dir)) {
        BOOST_LOG_TRIVIAL(error) << "Failed to initialize built-in plugin: " << info.id;
        return false;
    }

    // Register in plugins map (reference to owned plugin)
    LoadedPlugin loaded;
    loaded.path = "builtin";
    loaded.info = info;
    loaded.state = PluginState::Initialized;
    loaded.instance = plugin.get();
    loaded.library_handle = nullptr;
    loaded.destroy_func = nullptr;

    m_plugins[info.id] = loaded;
    m_builtin_plugins.push_back(std::move(plugin));

    BOOST_LOG_TRIVIAL(info) << "Registered built-in plugin: " << info.name << " v" << info.version;
    return true;
}

// =============================================================================
// Plugin Queries
// =============================================================================

std::vector<PluginInfo> PluginManager::getLoadedPlugins() const
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);
    std::vector<PluginInfo> result;

    for (const auto& [id, plugin] : m_plugins) {
        if (plugin.state == PluginState::Initialized) {
            result.push_back(plugin.info);
        }
    }

    return result;
}

std::vector<PluginInfo> PluginManager::getPluginsWithCapability(PluginCapability cap) const
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);
    std::vector<PluginInfo> result;

    for (const auto& [id, plugin] : m_plugins) {
        if (plugin.state == PluginState::Initialized &&
            hasCapability(plugin.info.capabilities, cap)) {
            result.push_back(plugin.info);
        }
    }

    return result;
}

const LoadedPlugin* PluginManager::getPlugin(const std::string& plugin_id) const
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);

    auto it = m_plugins.find(plugin_id);
    if (it != m_plugins.end()) {
        return &it->second;
    }
    return nullptr;
}

bool PluginManager::isPluginActive(const std::string& plugin_id) const
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);

    auto it = m_plugins.find(plugin_id);
    return it != m_plugins.end() && it->second.state == PluginState::Initialized;
}

bool PluginManager::setPluginEnabled(const std::string& plugin_id, bool enabled)
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);

    auto it = m_plugins.find(plugin_id);
    if (it == m_plugins.end()) {
        return false;
    }

    if (enabled && it->second.state == PluginState::Disabled) {
        // Re-initialize
        std::string plugin_config_dir = m_config.config_directory + "/" + plugin_id;
        if (it->second.instance->initialize(plugin_config_dir)) {
            it->second.state = PluginState::Initialized;
            return true;
        }
        return false;
    } else if (!enabled && it->second.state == PluginState::Initialized) {
        it->second.instance->shutdown();
        it->second.state = PluginState::Disabled;
        return true;
    }

    return true;
}

// =============================================================================
// Event Dispatch
// =============================================================================

template<typename Func>
std::vector<PluginResult> PluginManager::dispatchToPlugins(PluginCapability required_cap, Func&& func)
{
    std::vector<PluginResult> results;
    std::lock_guard<std::mutex> lock(m_plugins_mutex);

    for (auto& [id, plugin] : m_plugins) {
        if (plugin.state != PluginState::Initialized) {
            continue;
        }
        if (required_cap != PluginCapability::None &&
            !hasCapability(plugin.info.capabilities, required_cap)) {
            continue;
        }

        try {
            PluginResult result = func(plugin.instance);
            results.push_back(result);

            // Notify callback if set
            if (m_result_callback && !result.suggestions.empty()) {
                m_result_callback(id, result);
            }
        } catch (const std::exception& e) {
            BOOST_LOG_TRIVIAL(error) << "Plugin " << id << " threw exception: " << e.what();
            PluginResult error_result;
            error_result.success = false;
            error_result.error_message = e.what();
            results.push_back(error_result);
        }
    }

    return results;
}

std::vector<PluginResult> PluginManager::dispatchModelChanged(const PluginContext& ctx)
{
    BOOST_LOG_TRIVIAL(debug) << "Dispatching model changed event";
    return dispatchToPlugins(PluginCapability::ModelAnalysis,
        [&ctx](IPlugin* plugin) { return plugin->onModelChanged(ctx); });
}

std::vector<PluginResult> PluginManager::dispatchSettingsChanged(const PluginContext& ctx)
{
    BOOST_LOG_TRIVIAL(debug) << "Dispatching settings changed event";
    return dispatchToPlugins(PluginCapability::SettingsOptimization,
        [&ctx](IPlugin* plugin) { return plugin->onSettingsChanged(ctx); });
}

std::vector<PluginResult> PluginManager::dispatchPreSlice(const PluginContext& ctx)
{
    BOOST_LOG_TRIVIAL(debug) << "Dispatching pre-slice event";
    return dispatchToPlugins(PluginCapability::PreSliceHook,
        [&ctx](IPlugin* plugin) { return plugin->onPreSlice(ctx); });
}

std::vector<PluginResult> PluginManager::dispatchPostSlice(const PluginContext& ctx)
{
    BOOST_LOG_TRIVIAL(debug) << "Dispatching post-slice event";
    return dispatchToPlugins(PluginCapability::PostSliceHook,
        [&ctx](IPlugin* plugin) { return plugin->onPostSlice(ctx); });
}

std::vector<PluginResult> PluginManager::requestAnalysis(const PluginContext& ctx, PrintGoal goal)
{
    BOOST_LOG_TRIVIAL(debug) << "Requesting analysis from plugins";
    return dispatchToPlugins(PluginCapability::None,
        [&ctx, goal](IPlugin* plugin) { return plugin->analyzeAndSuggest(ctx, goal); });
}

// =============================================================================
// Event Callbacks
// =============================================================================

void PluginManager::setResultCallback(PluginEventCallback callback)
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);
    m_result_callback = std::move(callback);
}

void PluginManager::clearResultCallback()
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);
    m_result_callback = nullptr;
}

// =============================================================================
// Configuration
// =============================================================================

void PluginManager::updateConfig(const PluginManagerConfig& config)
{
    std::lock_guard<std::mutex> lock(m_plugins_mutex);
    m_config = config;
}

} // namespace OrcaPlugin
