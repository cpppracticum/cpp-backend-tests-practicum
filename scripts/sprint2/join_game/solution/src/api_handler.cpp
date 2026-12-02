#include "api_handler.h"

#include <boost/json.hpp>
#include <cctype>
#include <optional>
#include <string>

namespace json = boost::json;
using namespace std::literals;

namespace http_handler {

namespace {

StringResponse MakeJsonResponse(http::status status, std::string_view body, unsigned http_version,
                                bool keep_alive, bool is_head = false) {
    StringResponse response(status, http_version);
    response.set(http::field::content_type, "application/json"sv);
    response.set(http::field::cache_control, "no-cache"sv);
    response.content_length(body.size());
    if (!is_head) {
        response.body() = std::string(body);
    }
    response.keep_alive(keep_alive);
    return response;
}

StringResponse MakeErrorResponse(http::status status, std::string_view code, std::string_view message,
                                 unsigned http_version, bool keep_alive, bool is_head = false) {
    json::object err;
    err["code"sv] = code;
    err["message"sv] = message;
    return MakeJsonResponse(status, json::serialize(err), http_version, keep_alive, is_head);
}

bool IsValidTokenFormat(std::string_view token) {
    if (token.size() != 32) {
        return false;
    }
    for (unsigned char c : token) {
        if (!std::isxdigit(c)) {
            return false;
        }
    }
    return true;
}

std::optional<app::Token> ExtractBearerToken(const StringRequest& req) {
    auto it = req.find(http::field::authorization);
    if (it == req.end()) {
        return std::nullopt;
    }

    std::string_view auth_val = it->value();
    constexpr std::string_view prefix = "Bearer "sv;
    if (!auth_val.starts_with(prefix)) {
        return std::nullopt;
    }

    std::string_view token_str = auth_val.substr(prefix.size());
    if (!IsValidTokenFormat(token_str)) {
        return std::nullopt;
    }

    return app::Token{std::string(token_str)};
}

json::value SerializeMapDetails(const model::Map& map) {
    json::object obj;
    obj["id"sv] = *map.GetId();
    obj["name"sv] = map.GetName();

    json::array roads;
    for (const auto& road : map.GetRoads()) {
        json::object r;
        r["x0"sv] = road.GetStart().x;
        r["y0"sv] = road.GetStart().y;
        if (road.IsHorizontal()) {
            r["x1"sv] = road.GetEnd().x;
        } else {
            r["y1"sv] = road.GetEnd().y;
        }
        roads.push_back(std::move(r));
    }
    obj["roads"sv] = std::move(roads);

    json::array buildings;
    for (const auto& bld : map.GetBuildings()) {
        json::object b;
        b["x"sv] = bld.GetBounds().position.x;
        b["y"sv] = bld.GetBounds().position.y;
        b["w"sv] = bld.GetBounds().size.width;
        b["h"sv] = bld.GetBounds().size.height;
        buildings.push_back(std::move(b));
    }
    obj["buildings"sv] = std::move(buildings);

    json::array offices;
    for (const auto& off : map.GetOffices()) {
        json::object o;
        o["id"sv] = *off.GetId();
        o["x"sv] = off.GetPosition().x;
        o["y"sv] = off.GetPosition().y;
        o["offsetX"sv] = off.GetOffset().dx;
        o["offsetY"sv] = off.GetOffset().dy;
        offices.push_back(std::move(o));
    }
    obj["offices"sv] = std::move(offices);

    return obj;
}

}  // namespace

StringResponse ApiHandler::HandleRequest(const StringRequest& req) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();
    const bool is_head = (req.method() == http::verb::head);
    std::string_view target = req.target();

    if (target == "/api/v1/game/join"sv) {
        return HandleJoinGame(req);
    }

    if (target == "/api/v1/game/players"sv) {
        return HandleGetPlayers(req);
    }

    if (target == "/api/v1/maps"sv || target.starts_with("/api/v1/maps/"sv)) {
        return HandleMapsRequest(req);
    }

    return MakeErrorResponse(http::status::bad_request, "badRequest"sv, "Bad request"sv, version,
                             keep_alive, is_head);
}

StringResponse ApiHandler::HandleMapsRequest(const StringRequest& req) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();
    const bool is_head = (req.method() == http::verb::head);

    if (req.method() != http::verb::get && !is_head) {
        auto resp = MakeErrorResponse(http::status::method_not_allowed, "invalidMethod"sv,
                                      "Only GET and HEAD methods are expected"sv, version, keep_alive);
        resp.set(http::field::allow, "GET, HEAD"sv);
        return resp;
    }

    std::string_view target = req.target();
    constexpr std::string_view maps_endpoint = "/api/v1/maps"sv;

    if (target == maps_endpoint || target == "/api/v1/maps/"sv) {
        json::array maps_arr;
        for (const auto& map : game_.GetMaps()) {
            json::object m;
            m["id"sv] = *map.GetId();
            m["name"sv] = map.GetName();
            maps_arr.push_back(std::move(m));
        }
        return MakeJsonResponse(http::status::ok, json::serialize(maps_arr), version, keep_alive, is_head);
    }

    constexpr std::string_view map_prefix = "/api/v1/maps/"sv;
    if (target.starts_with(map_prefix)) {
        std::string_view map_id_str = target.substr(map_prefix.size());
        if (map_id_str.empty() || map_id_str.find('/') != std::string_view::npos) {
            return MakeErrorResponse(http::status::bad_request, "badRequest"sv, "Bad request"sv,
                                     version, keep_alive, is_head);
        }

        const auto* map = game_.FindMap(model::Map::Id{std::string(map_id_str)});
        if (!map) {
            return MakeErrorResponse(http::status::not_found, "mapNotFound"sv, "Map not found"sv,
                                     version, keep_alive, is_head);
        }
        return MakeJsonResponse(http::status::ok, json::serialize(SerializeMapDetails(*map)), version,
                                keep_alive, is_head);
    }

    return MakeErrorResponse(http::status::bad_request, "badRequest"sv, "Bad request"sv, version,
                             keep_alive, is_head);
}

StringResponse ApiHandler::HandleJoinGame(const StringRequest& req) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();

    if (req.method() != http::verb::post) {
        auto resp = MakeErrorResponse(http::status::method_not_allowed, "invalidMethod"sv,
                                      "Only POST method is expected"sv, version, keep_alive);
        resp.set(http::field::allow, "POST"sv);
        return resp;
    }

    auto ct_it = req.find(http::field::content_type);
    if (ct_it == req.end() || !ct_it->value().starts_with("application/json"sv)) {
        return MakeErrorResponse(http::status::bad_request, "invalidArgument"sv,
                                 "Invalid content type"sv, version, keep_alive);
    }

    json::value parsed_body;
    try {
        parsed_body = json::parse(req.body());
    } catch (...) {
        return MakeErrorResponse(http::status::bad_request, "invalidArgument"sv,
                                 "Join game request parse error"sv, version, keep_alive);
    }

    if (!parsed_body.is_object()) {
        return MakeErrorResponse(http::status::bad_request, "invalidArgument"sv,
                                 "Join game request parse error"sv, version, keep_alive);
    }

    const auto& obj = parsed_body.as_object();
    auto user_name_it = obj.find("userName"sv);
    auto map_id_it = obj.find("mapId"sv);

    if (user_name_it == obj.end() || !user_name_it->value().is_string() ||
        map_id_it == obj.end() || !map_id_it->value().is_string()) {
        return MakeErrorResponse(http::status::bad_request, "invalidArgument"sv,
                                 "Join game request parse error"sv, version, keep_alive);
    }

    std::string user_name = std::string(user_name_it->value().as_string());
    std::string map_id_str = std::string(map_id_it->value().as_string());

    if (user_name.empty()) {
        return MakeErrorResponse(http::status::bad_request, "invalidArgument"sv,
                                 "Invalid name"sv, version, keep_alive);
    }

    auto session = game_.FindOrCreateSession(model::Map::Id{std::move(map_id_str)});
    if (!session) {
        return MakeErrorResponse(http::status::not_found, "mapNotFound"sv,
                                 "Map not found"sv, version, keep_alive);
    }

    auto dog = session->AddDog(std::move(user_name));
    auto join_res = players_.Add(std::move(dog), std::move(session));

    json::object resp_obj;
    resp_obj["authToken"sv] = *join_res.token;
    resp_obj["playerId"sv] = *join_res.player_id;

    return MakeJsonResponse(http::status::ok, json::serialize(resp_obj), version, keep_alive);
}

StringResponse ApiHandler::HandleGetPlayers(const StringRequest& req) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();
    const bool is_head = (req.method() == http::verb::head);

    if (req.method() != http::verb::get && !is_head) {
        auto resp = MakeErrorResponse(http::status::method_not_allowed, "invalidMethod"sv,
                                      "Invalid method"sv, version, keep_alive);
        resp.set(http::field::allow, "GET, HEAD"sv);
        return resp;
    }

    auto token_opt = ExtractBearerToken(req);
    if (!token_opt) {
        return MakeErrorResponse(http::status::unauthorized, "invalidToken"sv,
                                 "Authorization header is missing"sv, version, keep_alive, is_head);
    }

    auto player = players_.FindByToken(*token_opt);
    if (!player) {
        return MakeErrorResponse(http::status::unauthorized, "unknownToken"sv,
                                 "Player token has not been found"sv, version, keep_alive, is_head);
    }

    auto session_players = players_.GetPlayersInSession(player->GetSession());
    json::object players_obj;
    for (const auto& p : session_players) {
        json::object p_info;
        p_info["name"sv] = p->GetName();
        players_obj[std::to_string(*p->GetId())] = std::move(p_info);
    }

    return MakeJsonResponse(http::status::ok, json::serialize(players_obj), version, keep_alive, is_head);
}

}  // namespace http_handler
