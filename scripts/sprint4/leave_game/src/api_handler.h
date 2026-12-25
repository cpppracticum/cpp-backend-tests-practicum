#pragma once
#include <boost/beast/http.hpp>
#include <optional>
#include <string>
#include <string_view>

#include "application.h"

namespace http_handler {
namespace beast = boost::beast;
namespace http = beast::http;

using StringRequest = http::request<http::string_body>;
using StringResponse = http::response<http::string_body>;

class ApiHandler {
public:
    explicit ApiHandler(app::Application& app, bool allow_manual_tick = true) noexcept
        : app_(app)
        , allow_manual_tick_(allow_manual_tick) {
    }

    bool IsApiRequest(const StringRequest& req) const;
    StringResponse HandleRequest(const StringRequest& req);

private:
    StringResponse HandleMapsRequest(const StringRequest& req, std::string_view target);
    StringResponse HandleJoinGame(const StringRequest& req);
    StringResponse HandleGetPlayers(const StringRequest& req);
    StringResponse HandleGetState(const StringRequest& req);
    StringResponse HandlePlayerAction(const StringRequest& req);
    StringResponse HandleTick(const StringRequest& req);
    StringResponse HandleGetRecords(const StringRequest& req);


    template <typename Fn>
    StringResponse ExecuteAuthorized(const StringRequest& req, Fn&& action) {
        auto token = TryExtractToken(req);
        if (!token) {
            return MakeJsonResponse(http::status::unauthorized,
                                    MakeErrorJson("invalidToken", "Authorization header is missing or invalid"),
                                    req.version(), req.keep_alive());
        }

        try {
            auto player = app_.GetPlayerByToken(*token);
            return action(player);
        } catch (const app::ApplicationError& err) {
            if (err.GetReason() == app::ApplicationErrorReason::UnknownToken) {
                return MakeJsonResponse(http::status::unauthorized,
                                        MakeErrorJson("unknownToken", "Player token has not been found"),
                                        req.version(), req.keep_alive());
            }
            throw;
        }
    }

    static std::optional<app::Token> TryExtractToken(const StringRequest& req);
    static StringResponse MakeJsonResponse(http::status status, std::string_view body,
                                           unsigned version, bool keep_alive, bool is_head = false);
    static StringResponse MakeMethodNotAllowed(std::string_view allow_methods,
                                               unsigned version, bool keep_alive);
    static std::string MakeErrorJson(std::string_view code, std::string_view message);

    app::Application& app_;
    bool allow_manual_tick_ = true;
};

}  // namespace http_handler
