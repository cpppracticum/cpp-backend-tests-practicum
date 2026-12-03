#pragma once
#include <boost/beast/http.hpp>
#include <string_view>

#include "application.h"

namespace http_handler {

namespace beast = boost::beast;
namespace http = beast::http;

using StringRequest = http::request<http::string_body>;
using StringResponse = http::response<http::string_body>;

class ApiHandler {
public:
    explicit ApiHandler(app::Application& app)
        : app_{app} {
    }

    StringResponse HandleRequest(const StringRequest& req);

private:
    StringResponse HandleMapsRequest(const StringRequest& req);
    StringResponse HandleJoinGame(const StringRequest& req);
    StringResponse HandleGetPlayers(const StringRequest& req);
    StringResponse HandleGetState(const StringRequest& req);
    StringResponse HandlePlayerAction(const StringRequest& req);

    template <typename Fn>
    StringResponse ExecuteAuthorized(const StringRequest& req, Fn&& action);

    app::Application& app_;
};

}  // namespace http_handler
