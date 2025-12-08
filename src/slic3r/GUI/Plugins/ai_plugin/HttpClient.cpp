/**
 * HTTP Client Implementation
 *
 * Uses Boost.Beast for HTTP communication.
 *
 * Part of the OrcaSlicer AI Plugin Project
 */

#include "HttpClient.hpp"

#include <boost/log/trivial.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/version.hpp>
#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <regex>
#include <thread>
#include <future>

namespace beast = boost::beast;
namespace http = beast::http;
namespace net = boost::asio;
using tcp = net::ip::tcp;

namespace OrcaPlugin {

// =============================================================================
// Implementation Class
// =============================================================================

class HttpClient::Impl {
public:
    Impl() : m_ioc(), m_resolver(m_ioc) {}

    HttpResponse performRequest(
        const std::string& method,
        const std::string& host,
        const std::string& port,
        const std::string& target,
        const std::string& body,
        const std::string& content_type,
        const std::map<std::string, std::string>& headers,
        int timeout_ms)
    {
        HttpResponse response;

        try {
            // Create socket
            beast::tcp_stream stream(m_ioc);

            // Set timeout
            stream.expires_after(std::chrono::milliseconds(timeout_ms));

            // Resolve host
            auto const results = m_resolver.resolve(host, port);

            // Connect
            stream.connect(results);

            // Build HTTP request
            http::verb verb = http::verb::get;
            if (method == "POST") verb = http::verb::post;
            else if (method == "PUT") verb = http::verb::put;
            else if (method == "DELETE") verb = http::verb::delete_;

            http::request<http::string_body> req{verb, target, 11};
            req.set(http::field::host, host);
            req.set(http::field::user_agent, "OrcaSlicer-AI-Plugin/1.0");

            // Set custom headers
            for (const auto& [key, value] : headers) {
                req.set(key, value);
            }

            // Set body if present
            if (!body.empty()) {
                req.set(http::field::content_type, content_type);
                req.body() = body;
                req.prepare_payload();
            }

            // Send request
            http::write(stream, req);

            // Receive response
            beast::flat_buffer buffer;
            http::response<http::string_body> res;
            http::read(stream, buffer, res);

            // Parse response
            response.success = true;
            response.status_code = static_cast<int>(res.result_int());
            response.body = res.body();

            // Copy response headers
            for (const auto& field : res) {
                response.headers[std::string(field.name_string())] =
                    std::string(field.value());
            }

            // Gracefully close connection
            beast::error_code ec;
            stream.socket().shutdown(tcp::socket::shutdown_both, ec);

            // Ignore not_connected error (happens with some servers)
            if (ec && ec != beast::errc::not_connected) {
                BOOST_LOG_TRIVIAL(debug) << "HTTP socket close error: " << ec.message();
            }

        } catch (const std::exception& e) {
            response.success = false;
            response.error_message = e.what();
            BOOST_LOG_TRIVIAL(warning) << "HTTP request failed: " << e.what();
        }

        return response;
    }

private:
    net::io_context m_ioc;
    tcp::resolver m_resolver;
};

// =============================================================================
// HttpClient Implementation
// =============================================================================

HttpClient::HttpClient()
    : m_impl(std::make_unique<Impl>())
{
    // Set default headers
    m_default_headers["Accept"] = "application/json";
}

HttpClient::~HttpClient() = default;

void HttpClient::setBaseUrl(const std::string& url)
{
    m_base_url = url;

    // Remove trailing slash
    if (!m_base_url.empty() && m_base_url.back() == '/') {
        m_base_url.pop_back();
    }
}

void HttpClient::setTimeout(int timeout_ms)
{
    m_timeout_ms = timeout_ms;
}

void HttpClient::setHeader(const std::string& key, const std::string& value)
{
    m_default_headers[key] = value;
}

void HttpClient::removeHeader(const std::string& key)
{
    m_default_headers.erase(key);
}

void HttpClient::clearHeaders()
{
    m_default_headers.clear();
}

HttpResponse HttpClient::get(const std::string& endpoint)
{
    return performRequest("GET", endpoint, "", "");
}

HttpResponse HttpClient::post(const std::string& endpoint, const std::string& body,
                              const std::string& content_type)
{
    return performRequest("POST", endpoint, body, content_type);
}

HttpResponse HttpClient::put(const std::string& endpoint, const std::string& body,
                             const std::string& content_type)
{
    return performRequest("PUT", endpoint, body, content_type);
}

HttpResponse HttpClient::del(const std::string& endpoint)
{
    return performRequest("DELETE", endpoint, "", "");
}

void HttpClient::getAsync(const std::string& endpoint, HttpCallback callback)
{
    std::thread([this, endpoint, callback]() {
        auto response = get(endpoint);
        if (callback) {
            callback(response);
        }
    }).detach();
}

void HttpClient::postAsync(const std::string& endpoint, const std::string& body,
                           HttpCallback callback, const std::string& content_type)
{
    std::thread([this, endpoint, body, content_type, callback]() {
        auto response = post(endpoint, body, content_type);
        if (callback) {
            callback(response);
        }
    }).detach();
}

std::string HttpClient::urlEncode(const std::string& str)
{
    std::ostringstream encoded;
    encoded.fill('0');
    encoded << std::hex;

    for (char c : str) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            encoded << c;
        } else {
            encoded << std::uppercase;
            encoded << '%' << std::setw(2) << int(static_cast<unsigned char>(c));
            encoded << std::nouppercase;
        }
    }

    return encoded.str();
}

std::string HttpClient::urlDecode(const std::string& str)
{
    std::string decoded;
    decoded.reserve(str.size());

    for (size_t i = 0; i < str.size(); ++i) {
        if (str[i] == '%' && i + 2 < str.size()) {
            int value;
            std::istringstream iss(str.substr(i + 1, 2));
            if (iss >> std::hex >> value) {
                decoded += static_cast<char>(value);
                i += 2;
            } else {
                decoded += str[i];
            }
        } else if (str[i] == '+') {
            decoded += ' ';
        } else {
            decoded += str[i];
        }
    }

    return decoded;
}

HttpResponse HttpClient::performRequest(const std::string& method,
                                        const std::string& endpoint,
                                        const std::string& body,
                                        const std::string& content_type)
{
    std::string full_url = buildUrl(endpoint);

    // Parse URL
    std::regex url_regex(R"(^(https?://)?([^:/]+)(:(\d+))?(.*)$)");
    std::smatch match;

    if (!std::regex_match(full_url, match, url_regex)) {
        HttpResponse response;
        response.success = false;
        response.error_message = "Invalid URL: " + full_url;
        return response;
    }

    std::string protocol = match[1].str();
    std::string host = match[2].str();
    std::string port = match[4].str();
    std::string target = match[5].str();

    // Default port based on protocol
    if (port.empty()) {
        port = (protocol == "https://") ? "443" : "80";
    }

    // Default target
    if (target.empty()) {
        target = "/";
    }

    // Note: HTTPS not implemented in this simple version
    // A production implementation would use Boost.Beast SSL or libcurl
    if (protocol == "https://") {
        BOOST_LOG_TRIVIAL(warning) << "HTTPS not fully supported, falling back to HTTP behavior";
    }

    return m_impl->performRequest(method, host, port, target, body,
                                  content_type.empty() ? "application/json" : content_type,
                                  m_default_headers, m_timeout_ms);
}

std::string HttpClient::buildUrl(const std::string& endpoint) const
{
    if (endpoint.find("://") != std::string::npos) {
        // Endpoint is already a full URL
        return endpoint;
    }

    if (m_base_url.empty()) {
        return endpoint;
    }

    // Ensure endpoint starts with /
    if (!endpoint.empty() && endpoint[0] != '/') {
        return m_base_url + "/" + endpoint;
    }

    return m_base_url + endpoint;
}

} // namespace OrcaPlugin
