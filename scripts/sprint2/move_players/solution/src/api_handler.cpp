#include "api_handler.h"

#include <boost/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace json = boost::json;
using namespace std::literals;

namespace http_handler {

namespace {

StringResponse MakeStringResponse(http::status status, std::string_view body, unsigned http_version,
                                  bool keep_alive, std::string_view content_type,
                                  bool is_head = false, bool no_cache = false) {
    StringResponse response(status, http_version);
    response.set(http::field::content_type, content_type);
    if (no_cache) {
        response.set(http::field::cache_control, "no-cache");
    }
    response.content_length(body.size());
    if (!is_head) {
        response.body() = std::string(body);
    }
    response.keep_alive(keep_alive);
    return response;
}

StringResponse MakeJsonResponse(http::status status, std::string_view body, unsigned http_version,
                                bool keep_alive, bool is_head = false) {
    return MakeStringResponse(status, body, http_version, keep_alive, "application/json", is_head, true);
}

StringResponse MakeErrorResponse(http::status status, std::string_view code, std::string_view message,
                                 unsigned http_version, bool keep_alive, bool is_head = false) {
    json::object err;
    err["code"] = json::string_view(code.data(), code.size());
    err["message"] = json::string_view(message.data(), message.size());
    return MakeJsonResponse(status, json::serialize(err), http_version, keep_alive, is_head);
}

std::optional<app::Token> ExtractToken(const StringRequest& req) {
    auto auth_it = req.find(http::field::authorization);
    if (auth_it == req.end()) {
        return std::nullopt;
    }

    std::string_view auth_header = auth_it->value();
    constexpr std::string_view bearer_prefix = "Bearer "sv;
    if (!auth_header.starts_with(bearer_prefix)) {
        return std::nullopt;
    }

    std::string_view token_str = auth_header.substr(bearer_prefix.size());
    if (token_str.size() != 32) {
        return std::nullopt;
    }

    for (char c : token_str) {
        bool is_hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!is_hex) {
            return std::nullopt;
        }
    }

    return app::Token{std::string(token_str)};
}

std::string_view DirectionToString(model::Direction dir) {
    switch (dir) {
        case model::Direction::NORTH:
            return "U"sv;
        case model::Direction::SOUTH:
            return "D"sv;
        case model::Direction::WEST:
            return "L"sv;
        case model::Direction::EAST:
            return "R"sv;
    }
    return "U"sv;
}

json::value SerializeMapDetails(const model::Map& map) {
    json::object obj;
    obj["id"] = *map.GetId();
    obj["name"] = map.GetName();

    json::array roads;
    for (const auto& road : map.GetRoads()) {
        json::object r;
        r["x0"] = road.GetStart().x;
        r["y0"] = road.GetStart().y;
        if (road.IsHorizontal()) {
            r["x1"] = road.GetEnd().x;
        } else {
            r["y1"] = road.GetEnd().y;
        }
        roads.push_back(std::move(r));
    }
    obj["roads"] = std::move(roads);

    json::array buildings;
    for (const auto& bld : map.GetBuildings()) {
        json::object b;
        b["x"] = bld.GetBounds().position.x;
        b["y"] = bld.GetBounds().position.y;
        b["w"] = bld.GetBounds().size.width;
        b["h"] = bld.GetBounds().size.height;
        buildings.push_back(std::move(b));
    }
    obj["buildings"] = std::move(buildings);

    json::array offices;
    for (const auto& off : map.GetOffices()) {
        json::object o;
        o["id"] = *off.GetId();
        o["x"] = off.GetPosition().x;
        o["y"] = off.GetPosition().y;
        o["offsetX"] = off.GetOffset().dx;
        o["offsetY"] = off.GetOffset().dy;
        offices.push_back(std::move(o));
    }
    obj["offices"] = std::move(offices);

    return obj;
}

bool IsJsonContentType(const StringRequest& req) {
    auto it = req.find(http::field::content_type);
    if (it == req.end()) {
        return false;
    }
    std::string_view ct = it->value();
    if (auto semi = ct.find(';'); semi != std::string_view::npos) {
        ct = ct.substr(0, semi);
    }
    while (!ct.empty() && (ct.back() == ' ' || ct.back() == '\t')) {
        ct.remove_suffix(1);
    }
    return ct == "application/json"sv;
}

}  // namespace

template <typename Fn>
StringResponse ApiHandler::ExecuteAuthorized(const StringRequest& req, Fn&& action) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();
    const bool is_head = (req.method() == http::verb::head);

    auto token = ExtractToken(req);
    if (!token) {
        return MakeErrorResponse(http::status::unauthorized, "invalidToken",
                                 "Authorization header is missing or invalid", version, keep_alive, is_head);
    }

    auto player = app_.FindPlayerByToken(*token);
    if (!player) {
        return MakeErrorResponse(http::status::unauthorized, "unknownToken",
                                 "Player token has not been found", version, keep_alive, is_head);
    }

    return action(player);
}

StringResponse ApiHandler::HandleRequest(const StringRequest& req) {
    std::string_view target = req.target();

    if (target == "/api/v1/maps"sv || target == "/api/v1/maps/"sv || target.starts_with("/api/v1/maps/"sv)) {
        return HandleMapsRequest(req);
    }

    if (target == "/api/v1/game/join"sv) {
        return HandleJoinGame(req);
    }

    if (target == "/api/v1/game/players"sv) {
        return HandleGetPlayers(req);
    }

    if (target == "/api/v1/game/state"sv) {
        return HandleGetState(req);
    }

    if (target == "/api/v1/game/player/action"sv) {
        return HandlePlayerAction(req);
    }

    return MakeErrorResponse(http::status::bad_request, "badRequest", "Bad request",
                             req.version(), req.keep_alive(), req.method() == http::verb::head);
}

StringResponse ApiHandler::HandleMapsRequest(const StringRequest& req) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();
    const bool is_head = (req.method() == http::verb::head);

    if (req.method() != http::verb::get && !is_head) {
        auto resp = MakeErrorResponse(http::status::method_not_allowed, "invalidMethod",
                                      "Only GET and HEAD methods are expected", version, keep_alive, is_head);
        resp.set(http::field::allow, "GET, HEAD");
        return resp;
    }

    std::string_view target = req.target();
    if (target == "/api/v1/maps"sv || target == "/api/v1/maps/"sv) {
        json::array maps_arr;
        for (const auto& map : app_.ListMaps()) {
            json::object m;
            m["id"] = *map.GetId();
            m["name"] = map.GetName();
            maps_arr.push_back(std::move(m));
        }
        return MakeJsonResponse(http::status::ok, json::serialize(maps_arr), version, keep_alive, is_head);
    }

    constexpr std::string_view map_prefix = "/api/v1/maps/"sv;
    std::string_view map_id_str = target.substr(map_prefix.size());
    if (map_id_str.empty() || map_id_str.find('/') != std::string_view::npos) {
        return MakeErrorResponse(http::status::bad_request, "badRequest", "Bad request",
                                 version, keep_alive, is_head);
    }

    const auto* map = app_.FindMap(model::Map::Id{std::string(map_id_str)});
    if (!map) {
        return MakeErrorResponse(http::status::not_found, "mapNotFound", "Map not found",
                                 version, keep_alive, is_head);
    }

    return MakeJsonResponse(http::status::ok, json::serialize(SerializeMapDetails(*map)),
                            version, keep_alive, is_head);
}

StringResponse ApiHandler::HandleJoinGame(const StringRequest& req) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();
    const bool is_head = (req.method() == http::verb::head);

    if (req.method() != http::verb::post) {
        auto resp = MakeErrorResponse(http::status::method_not_allowed, "invalidMethod",
                                      "Only POST method is expected", version, keep_alive, is_head);
        resp.set(http::field::allow, "POST");
        return resp;
    }

    json::error_code ec;
    json::value parsed = json::parse(req.body(), ec);
    if (ec || !parsed.is_object()) {
        return MakeErrorResponse(http::status::bad_request, "invalidArgument",
                                 "Join game request parse error", version, keep_alive);
    }

    const auto& obj = parsed.as_object();
    auto user_name_it = obj.find("userName");
    auto map_id_it = obj.find("mapId");

    if (user_name_it == obj.end() || !user_name_it->value().is_string() ||
        map_id_it == obj.end() || !map_id_it->value().is_string()) {
        return MakeErrorResponse(http::status::bad_request, "invalidArgument",
                                 "Invalid join game arguments", version, keep_alive);
    }

    std::string user_name = std::string(user_name_it->value().as_string());
    std::string map_id = std::string(map_id_it->value().as_string());

    try {
        auto join_res = app_.JoinGame(std::move(user_name), std::move(map_id));

        json::object resp_obj;
        resp_obj["authToken"] = *join_res.token;
        resp_obj["playerId"] = *join_res.player_id;

        return MakeJsonResponse(http::status::ok, json::serialize(resp_obj), version, keep_alive);
    } catch (const app::ApplicationError& err) {
        if (err.reason == app::ApplicationErrorReason::InvalidName) {
            return MakeErrorResponse(http::status::bad_request, "invalidArgument",
                                     err.message, version, keep_alive);
        }
        return MakeErrorResponse(http::status::not_found, "mapNotFound",
                                 err.message, version, keep_alive);
    }
}

StringResponse ApiHandler::HandleGetPlayers(const StringRequest& req) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();
    const bool is_head = (req.method() == http::verb::head);

    if (req.method() != http::verb::get && !is_head) {
        auto resp = MakeErrorResponse(http::status::method_not_allowed, "invalidMethod",
                                      "Invalid method", version, keep_alive, is_head);
        resp.set(http::field::allow, "GET, HEAD");
        return resp;
    }

    return ExecuteAuthorized(req, [&](const std::shared_ptr<app::Player>& player) {
        json::object players_obj;
        for (const auto& p : app_.GetPlayersInSession(player)) {
            json::object p_info;
            p_info["name"] = p->GetName();
            players_obj[std::to_string(*p->GetId())] = std::move(p_info);
        }
        return MakeJsonResponse(http::status::ok, json::serialize(players_obj), version, keep_alive, is_head);
    });
}

StringResponse ApiHandler::HandleGetState(const StringRequest& req) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();
    const bool is_head = (req.method() == http::verb::head);

    if (req.method() != http::verb::get && !is_head) {
        auto resp = MakeErrorResponse(http::status::method_not_allowed, "invalidMethod",
                                      "Invalid method", version, keep_alive, is_head);
        resp.set(http::field::allow, "GET, HEAD");
        return resp;
    }

    return ExecuteAuthorized(req, [&](const std::shared_ptr<app::Player>& player) {
        json::object players_obj;
        for (const auto& p : app_.GetPlayersInSession(player)) {
            const auto& dog = p->GetDog();
            json::object dog_state;
            dog_state["pos"] = json::array{dog->GetPosition().x, dog->GetPosition().y};
            dog_state["speed"] = json::array{dog->GetSpeed().vx, dog->GetSpeed().vy};
            auto dir_sv = DirectionToString(dog->GetDirection());
            dog_state["dir"] = json::string_view(dir_sv.data(), dir_sv.size());
            players_obj[std::to_string(*p->GetId())] = std::move(dog_state);
        }
        json::object root;
        root["players"] = std::move(players_obj);
        return MakeJsonResponse(http::status::ok, json::serialize(root), version, keep_alive, is_head);
    });
}

StringResponse ApiHandler::HandlePlayerAction(const StringRequest& req) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();
    const bool is_head = (req.method() == http::verb::head);

    if (req.method() != http::verb::post) {
        auto resp = MakeErrorResponse(http::status::method_not_allowed, "invalidMethod",
                                      "Invalid method", version, keep_alive, is_head);
        resp.set(http::field::allow, "POST");
        return resp;
    }

    return ExecuteAuthorized(req, [&](const std::shared_ptr<app::Player>& player) {
        if (!IsJsonContentType(req)) {
            return MakeErrorResponse(http::status::bad_request, "invalidArgument",
                                     "Invalid content type", version, keep_alive);
        }

        json::error_code ec;
        json::value parsed = json::parse(req.body(), ec);
        if (ec || !parsed.is_object()) {
            return MakeErrorResponse(http::status::bad_request, "invalidArgument",
                                     "Failed to parse action", version, keep_alive);
        }

        const auto& obj = parsed.as_object();
        auto move_it = obj.find("move");
        if (move_it == obj.end() || !move_it->value().is_string()) {
            return MakeErrorResponse(http::status::bad_request, "invalidArgument",
                                     "Failed to parse action", version, keep_alive);
        }

        std::string_view move_cmd = move_it->value().as_string();
        try {
            app_.MovePlayer(player, move_cmd);
        } catch (const app::ApplicationError& err) {
            return MakeErrorResponse(http::status::bad_request, "invalidArgument",
                                     err.message, version, keep_alive);
        }

        return MakeJsonResponse(http::status::ok, "{}"sv, version, keep_alive);
    });
}

}  // namespace http_handler
