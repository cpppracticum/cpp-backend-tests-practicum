#pragma once
#include <boost/beast/http.hpp>
#include <string_view>

#include "model.h"
#include "players.h"

namespace http_handler {

namespace beast = boost::beast;
namespace http = beast::http;

using StringRequest = http::request<http::string_body>;
using StringResponse = http::response<http::string_body>;

class ApiHandler {
public:
    ApiHandler(model::Game& game, app::Players& players) noexcept
        : game_{game}
        , players_{players} {
    }

    StringResponse HandleRequest(const StringRequest& req);

private:
    StringResponse HandleMapsRequest(const StringRequest& req);
    StringResponse HandleJoinGame(const StringRequest& req);
    StringResponse HandleGetPlayers(const StringRequest& req);

    model::Game& game_;
    app::Players& players_;
};

}  // namespace http_handler
