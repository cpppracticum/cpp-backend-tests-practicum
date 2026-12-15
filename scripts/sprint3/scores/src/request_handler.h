#pragma once
#include <boost/asio/dispatch.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/strand.hpp>
#include <boost/json.hpp>
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <variant>

#include "api_handler.h"
#include "application.h"
#include "http_server.h"
#include "logger.h"

namespace http_handler {

namespace beast = boost::beast;
namespace http = beast::http;
namespace fs = std::filesystem;
namespace net = boost::asio;
using tcp = net::ip::tcp;

using StringRequest = http::request<http::string_body>;
using StringResponse = http::response<http::string_body>;
using FileResponse = http::response<http::file_body>;
using HttpResponse = std::variant<StringResponse, FileResponse>;

class RequestHandler : public std::enable_shared_from_this<RequestHandler> {
public:
    using Strand = net::strand<net::io_context::executor_type>;

    explicit RequestHandler(app::Application& app, fs::path static_root, Strand api_strand, bool allow_manual_tick = true)
        : api_handler_{app, allow_manual_tick}
        , static_root_{std::move(static_root)}
        , api_strand_{std::move(api_strand)} {
    }

    RequestHandler(const RequestHandler&) = delete;
    RequestHandler& operator=(const RequestHandler&) = delete;

    template <typename Body, typename Allocator, typename Send>
    void operator()(http::request<Body, http::basic_fields<Allocator>>&& req, Send&& send) {
        std::string_view target = req.target();
        if (target.starts_with("/api/")) {
            auto self = shared_from_this();
            net::dispatch(api_strand_, [self, req = std::move(req), send = std::forward<Send>(send)]() mutable {
                StringResponse res = self->api_handler_.HandleRequest(req);
                send(std::move(res));
            });
            return;
        }

        HttpResponse response = HandleStaticRequest(std::move(req));
        std::visit([&send](auto&& res) {
            send(std::forward<decltype(res)>(res));
        }, std::move(response));
    }

private:
    HttpResponse HandleStaticRequest(StringRequest&& req);

    ApiHandler api_handler_;
    fs::path static_root_;
    Strand api_strand_;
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

        decorated_(std::move(req), [send = std::forward<Send>(send), client_ip, start_time](auto&& response) mutable {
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
