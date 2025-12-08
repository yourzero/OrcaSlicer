/**
 * HTTP Client for AI Plugin
 *
 * Simple HTTP client for communicating with AI backend services.
 * Uses wxWidgets HTTP functionality or libcurl if available.
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#pragma once

#include <string>
#include <map>
#include <functional>
#include <memory>

namespace OrcaPlugin {

/**
 * HTTP response structure
 */
struct HttpResponse {
    bool success = false;
    int status_code = 0;
    std::string body;
    std::string error_message;
    std::map<std::string, std::string> headers;
};

/**
 * Callback for async HTTP operations
 */
using HttpCallback = std::function<void(const HttpResponse& response)>;

/**
 * Simple HTTP client for plugin communication
 */
class HttpClient {
public:
    HttpClient();
    ~HttpClient();

    // Disable copying
    HttpClient(const HttpClient&) = delete;
    HttpClient& operator=(const HttpClient&) = delete;

    // ==========================================================================
    // Configuration
    // ==========================================================================

    /**
     * Set base URL for all requests
     * @param url Base URL (e.g., "http://localhost:8080")
     */
    void setBaseUrl(const std::string& url);

    /**
     * Get base URL
     */
    const std::string& getBaseUrl() const { return m_base_url; }

    /**
     * Set request timeout
     * @param timeout_ms Timeout in milliseconds
     */
    void setTimeout(int timeout_ms);

    /**
     * Set a default header for all requests
     * @param key Header name
     * @param value Header value
     */
    void setHeader(const std::string& key, const std::string& value);

    /**
     * Remove a default header
     * @param key Header name to remove
     */
    void removeHeader(const std::string& key);

    /**
     * Clear all default headers
     */
    void clearHeaders();

    // ==========================================================================
    // Synchronous Requests
    // ==========================================================================

    /**
     * Perform GET request
     * @param endpoint Endpoint path (appended to base URL)
     * @return HTTP response
     */
    HttpResponse get(const std::string& endpoint);

    /**
     * Perform POST request
     * @param endpoint Endpoint path
     * @param body Request body (typically JSON)
     * @param content_type Content type (default: application/json)
     * @return HTTP response
     */
    HttpResponse post(const std::string& endpoint, const std::string& body,
                      const std::string& content_type = "application/json");

    /**
     * Perform PUT request
     * @param endpoint Endpoint path
     * @param body Request body
     * @param content_type Content type
     * @return HTTP response
     */
    HttpResponse put(const std::string& endpoint, const std::string& body,
                     const std::string& content_type = "application/json");

    /**
     * Perform DELETE request
     * @param endpoint Endpoint path
     * @return HTTP response
     */
    HttpResponse del(const std::string& endpoint);

    // ==========================================================================
    // Asynchronous Requests
    // ==========================================================================

    /**
     * Perform async GET request
     * @param endpoint Endpoint path
     * @param callback Callback function called when request completes
     */
    void getAsync(const std::string& endpoint, HttpCallback callback);

    /**
     * Perform async POST request
     * @param endpoint Endpoint path
     * @param body Request body
     * @param callback Callback function
     * @param content_type Content type
     */
    void postAsync(const std::string& endpoint, const std::string& body,
                   HttpCallback callback,
                   const std::string& content_type = "application/json");

    // ==========================================================================
    // Utility
    // ==========================================================================

    /**
     * URL encode a string
     */
    static std::string urlEncode(const std::string& str);

    /**
     * URL decode a string
     */
    static std::string urlDecode(const std::string& str);

private:
    // Internal request method
    HttpResponse performRequest(const std::string& method,
                               const std::string& endpoint,
                               const std::string& body = "",
                               const std::string& content_type = "");

    // Build full URL from endpoint
    std::string buildUrl(const std::string& endpoint) const;

    // Member variables
    std::string m_base_url;
    int m_timeout_ms = 30000;
    std::map<std::string, std::string> m_default_headers;

    // Implementation details (PIMPL for potential curl implementation)
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace OrcaPlugin
