#pragma once
#include <chrono>
#include <filesystem>
#include <string>
#include <variant>

#include "http_server.h"
#include "logger.h"
#include "model.h"

namespace http_handler {

namespace beast = boost::beast;
namespace http = beast::http;
namespace fs = std::filesystem;
using tcp = boost::asio::ip::tcp;

using StringRequest = http::request<http::string_body>;
using StringResponse = http::response<http::string_body>;
using FileResponse = http::response<http::file_body>;
using HttpResponse = std::variant<StringResponse, FileResponse>;

class RequestHandler {
public:
    explicit RequestHandler(model::Game& game, fs::path static_root)
        : game_{game}
        , static_root_{std::move(static_root)} {
    }

    RequestHandler(const RequestHandler&) = delete;
    RequestHandler& operator=(const RequestHandler&) = delete;

    template <typename Body, typename Allocator, typename Send>
    void operator()(http::request<Body, http::basic_fields<Allocator>>&& req, Send&& send) {
        HttpResponse response = HandleRequest(std::move(req));
        std::visit([&send](auto&& res) {
            send(std::forward<decltype(res)>(res));
        }, std::move(response));
    }

private:
    HttpResponse HandleRequest(StringRequest&& req);
    HttpResponse HandleApiRequest(StringRequest&& req);
    HttpResponse HandleStaticRequest(StringRequest&& req);

    model::Game& game_;
    fs::path static_root_;
};

template <class SomeRequestHandler>
class LoggingRequestHandler {
public:
    explicit LoggingRequestHandler(SomeRequestHandler& handler)
        : decorated_{handler} {
    }

    template <typename Body, typename Allocator, typename Send>
    void operator()(const tcp::endpoint& endpoint,
                    http::request<Body, http::basic_fields<Allocator>>&& req,
                    Send&& send) {
        std::string client_ip = endpoint.address().to_string();
        LogRequest(client_ip, req);

        const auto start_time = std::chrono::steady_clock::now();

        decorated_(std::move(req), [send = std::forward<Send>(send), client_ip, start_time](auto&& response) {
            const auto end_time = std::chrono::steady_clock::now();
            const auto duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time).count();
            LogResponse(client_ip, duration_ms, response);
            send(std::forward<decltype(response)>(response));
        });
    }

private:
    template <typename Body, typename Allocator>
    static void LogRequest(const std::string& client_ip,
                           const http::request<Body, http::basic_fields<Allocator>>& req) {
        boost::json::object data;
        data["ip"] = client_ip;
        data["URI"] = std::string(req.target());
        data["method"] = std::string(req.method_string());
        logger::LogJson("request received", data);
    }

    template <typename Body, typename Fields>
    static void LogResponse(const std::string& client_ip,
                            long long response_time_ms,
                            const http::response<Body, Fields>& res) {
        boost::json::object data;
        data["ip"] = client_ip;
        data["response_time"] = response_time_ms;
        data["code"] = res.result_int();
        if (auto it = res.find(http::field::content_type); it != res.end()) {
            data["content_type"] = std::string(it->value());
        } else {
            data["content_type"] = nullptr;
        }
        logger::LogJson("response sent", data);
    }

    SomeRequestHandler& decorated_;
};

}  // namespace http_handler
