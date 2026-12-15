#include "api_handler.h"

#include <boost/json.hpp>
#include <chrono>
#include <limits>
#include <sstream>

namespace http_handler {
namespace json = boost::json;

namespace {

std::string DirectionToString(model::Direction dir) {
    switch (dir) {
        case model::Direction::NORTH:
            return "U";
        case model::Direction::SOUTH:
            return "D";
        case model::Direction::WEST:
            return "L";
        case model::Direction::EAST:
            return "R";
    }
    return "U";
}

json::array SerializeRoads(const model::Map::Roads& roads) {
    json::array roads_arr;
    for (const auto& road : roads) {
        json::object r;
        r["x0"] = road.GetStart().x;
        r["y0"] = road.GetStart().y;
        if (road.IsHorizontal()) {
            r["x1"] = road.GetEnd().x;
        } else {
            r["y1"] = road.GetEnd().y;
        }
        roads_arr.push_back(std::move(r));
    }
    return roads_arr;
}

json::array SerializeBuildings(const model::Map::Buildings& buildings) {
    json::array buildings_arr;
    for (const auto& building : buildings) {
        json::object b;
        const auto& bounds = building.GetBounds();
        b["x"] = bounds.position.x;
        b["y"] = bounds.position.y;
        b["w"] = bounds.size.width;
        b["h"] = bounds.size.height;
        buildings_arr.push_back(std::move(b));
    }
    return buildings_arr;
}

json::array SerializeOffices(const model::Map::Offices& offices) {
    json::array offices_arr;
    for (const auto& office : offices) {
        json::object o;
        o["id"] = *office.GetId();
        o["x"] = office.GetPosition().x;
        o["y"] = office.GetPosition().y;
        o["offsetX"] = office.GetOffset().dx;
        o["offsetY"] = office.GetOffset().dy;
        offices_arr.push_back(std::move(o));
    }
    return offices_arr;
}

}  // namespace

bool ApiHandler::IsApiRequest(const StringRequest& req) const {
    return req.target().starts_with("/api/");
}

StringResponse ApiHandler::HandleRequest(const StringRequest& req) {
    std::string_view target = req.target();
    if (auto q_pos = target.find('?'); q_pos != std::string_view::npos) {
        target = target.substr(0, q_pos);
    }

    if (target == "/api/v1/maps" || target.starts_with("/api/v1/maps/")) {
        return HandleMapsRequest(req, target);
    }

    if (target == "/api/v1/game/join") {
        return HandleJoinGame(req);
    }

    if (target == "/api/v1/game/players") {
        return HandleGetPlayers(req);
    }

    if (target == "/api/v1/game/state") {
        return HandleGetState(req);
    }

    if (target == "/api/v1/game/player/action") {
        return HandlePlayerAction(req);
    }

    if (target == "/api/v1/game/tick") {
        if (!allow_manual_tick_) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson("badRequest", "Invalid endpoint"),
                                    req.version(), req.keep_alive());
        }
        return HandleTick(req);
    }

    return MakeJsonResponse(http::status::bad_request,
                            MakeErrorJson("badRequest", "Bad request"),
                            req.version(), req.keep_alive());
}

StringResponse ApiHandler::HandleMapsRequest(const StringRequest& req, std::string_view target) {
    if (req.method() != http::verb::get && req.method() != http::verb::head) {
        return MakeMethodNotAllowed("GET, HEAD", req.version(), req.keep_alive());
    }
    bool is_head = (req.method() == http::verb::head);

    if (target == "/api/v1/maps") {
        json::array arr;
        for (const auto& map : app_.GetMaps()) {
            json::object obj;
            obj["id"] = *map.GetId();
            obj["name"] = map.GetName();
            arr.push_back(std::move(obj));
        }
        return MakeJsonResponse(http::status::ok, json::serialize(arr),
                                req.version(), req.keep_alive(), is_head);
    }

    constexpr std::string_view prefix = "/api/v1/maps/";
    std::string_view map_id_str = target.substr(prefix.size());
    const model::Map* map = app_.FindMap(model::Map::Id{std::string(map_id_str)});
    if (!map) {
        return MakeJsonResponse(http::status::not_found,
                                MakeErrorJson("mapNotFound", "Map not found"),
                                req.version(), req.keep_alive(), is_head);
    }

    json::object map_obj;
    map_obj["id"] = *map->GetId();
    map_obj["name"] = map->GetName();
    map_obj["roads"] = SerializeRoads(map->GetRoads());
    map_obj["buildings"] = SerializeBuildings(map->GetBuildings());
    map_obj["offices"] = SerializeOffices(map->GetOffices());

    if (const auto* loot_types = app_.GetLootTypes(map->GetId())) {
        map_obj["lootTypes"] = *loot_types;
    } 
	//else {map_obj["lootTypes"] = json::array{};}

    return MakeJsonResponse(http::status::ok, json::serialize(map_obj),
                            req.version(), req.keep_alive(), is_head);
}

StringResponse ApiHandler::HandleJoinGame(const StringRequest& req) {
    if (req.method() != http::verb::post) {
        return MakeMethodNotAllowed("POST", req.version(), req.keep_alive());
    }

    json::value parsed;
    try {
        parsed = json::parse(req.body());
    } catch (const std::exception&) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson("invalidArgument", "Join game request parse error"),
                                req.version(), req.keep_alive());
    }

    if (!parsed.is_object()) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson("invalidArgument", "Join game request parse error"),
                                req.version(), req.keep_alive());
    }

    const auto& obj = parsed.as_object();
    const auto* name_val = obj.if_contains("userName");
    const auto* map_val = obj.if_contains("mapId");
    if (!name_val || !name_val->is_string() || !map_val || !map_val->is_string()) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson("invalidArgument", "Join game request parse error"),
                                req.version(), req.keep_alive());
    }

    std::string user_name(name_val->as_string());
    std::string map_id(map_val->as_string());

    try {
        auto result = app_.JoinGame(std::move(user_name), std::move(map_id));
        json::object resp_obj;
        resp_obj["authToken"] = *result.token;
        resp_obj["playerId"] = *result.player_id;
        return MakeJsonResponse(http::status::ok, json::serialize(resp_obj),
                                req.version(), req.keep_alive());
    } catch (const app::ApplicationError& err) {
        if (err.GetReason() == app::ApplicationErrorReason::InvalidName) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson("invalidArgument", "Invalid name"),
                                    req.version(), req.keep_alive());
        }
        if (err.GetReason() == app::ApplicationErrorReason::UnknownMap) {
            return MakeJsonResponse(http::status::not_found,
                                    MakeErrorJson("mapNotFound", "Map not found"),
                                    req.version(), req.keep_alive());
        }
        throw;
    }
}

StringResponse ApiHandler::HandleGetPlayers(const StringRequest& req) {
    if (req.method() != http::verb::get && req.method() != http::verb::head) {
        return MakeMethodNotAllowed("GET, HEAD", req.version(), req.keep_alive());
    }
    bool is_head = (req.method() == http::verb::head);

    return ExecuteAuthorized(req, [this, &req, is_head](const std::shared_ptr<app::Player>& player) {
        auto players = app_.GetPlayersInSession(player->GetSession());
        json::object players_obj;
        for (const auto& p : players) {
            json::object info;
            info["name"] = p->GetName();
            players_obj[std::to_string(*p->GetId())] = std::move(info);
        }
        return MakeJsonResponse(http::status::ok, json::serialize(players_obj),
                                req.version(), req.keep_alive(), is_head);
    });
}

StringResponse ApiHandler::HandleGetState(const StringRequest& req) {
    if (req.method() != http::verb::get && req.method() != http::verb::head) {
        return MakeMethodNotAllowed("GET, HEAD", req.version(), req.keep_alive());
    }
    bool is_head = (req.method() == http::verb::head);

    return ExecuteAuthorized(req, [this, &req, is_head](const std::shared_ptr<app::Player>& player) {
        const auto& session = player->GetSession();
        auto players = app_.GetPlayersInSession(session);
        json::object players_obj;
        for (const auto& p : players) {
            const auto& dog = p->GetDog();
            json::object dog_obj;

            json::array pos_arr;
            pos_arr.push_back(dog->GetPosition().x);
            pos_arr.push_back(dog->GetPosition().y);
            dog_obj["pos"] = std::move(pos_arr);

            json::array speed_arr;
            speed_arr.push_back(dog->GetSpeed().vx);
            speed_arr.push_back(dog->GetSpeed().vy);
            dog_obj["speed"] = std::move(speed_arr);

            dog_obj["dir"] = DirectionToString(dog->GetDirection());

            json::array bag_arr;
            for (const auto& item : dog->GetBag()) {
                json::object item_obj;
                item_obj["id"] = *item.id;
                item_obj["type"] = item.type;
                bag_arr.push_back(std::move(item_obj));
            }
            dog_obj["bag"] = std::move(bag_arr);
            dog_obj["score"] = dog->GetScore();

            players_obj[std::to_string(*p->GetId())] = std::move(dog_obj);
        }

        json::object lost_objects_obj;
        for (const auto& obj : session->GetLostObjects()) {
            json::object item_obj;
            item_obj["type"] = obj.type;

            json::array pos_arr;
            pos_arr.push_back(obj.pos.x);
            pos_arr.push_back(obj.pos.y);
            item_obj["pos"] = std::move(pos_arr);

            lost_objects_obj[std::to_string(*obj.id)] = std::move(item_obj);
        }

        json::object root;
        root["players"] = std::move(players_obj);
        root["lostObjects"] = std::move(lost_objects_obj);
        return MakeJsonResponse(http::status::ok, json::serialize(root),
                                req.version(), req.keep_alive(), is_head);
    });
}

StringResponse ApiHandler::HandlePlayerAction(const StringRequest& req) {
    if (req.method() != http::verb::post) {
        return MakeMethodNotAllowed("POST", req.version(), req.keep_alive());
    }

    return ExecuteAuthorized(req, [this, &req](const std::shared_ptr<app::Player>& player) {
        auto content_type_it = req.find(http::field::content_type);
        if (content_type_it == req.end() || content_type_it->value() != "application/json") {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson("invalidArgument", "Invalid content type"),
                                    req.version(), req.keep_alive());
        }

        json::value parsed;
        try {
            parsed = json::parse(req.body());
        } catch (const std::exception&) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson("invalidArgument", "Failed to parse action"),
                                    req.version(), req.keep_alive());
        }

        if (!parsed.is_object()) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson("invalidArgument", "Failed to parse action"),
                                    req.version(), req.keep_alive());
        }

        const auto* move_val = parsed.as_object().if_contains("move");
        if (!move_val || !move_val->is_string()) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson("invalidArgument", "Failed to parse action"),
                                    req.version(), req.keep_alive());
        }

        try {
            app_.MovePlayer(player, move_val->as_string());
        } catch (const app::ApplicationError& err) {
            if (err.GetReason() == app::ApplicationErrorReason::InvalidArgument) {
                return MakeJsonResponse(http::status::bad_request,
                                        MakeErrorJson("invalidArgument", "Failed to parse action"),
                                        req.version(), req.keep_alive());
            }
            throw;
        }

        return MakeJsonResponse(http::status::ok, "{}", req.version(), req.keep_alive());
    });
}

StringResponse ApiHandler::HandleTick(const StringRequest& req) {
    if (req.method() != http::verb::post) {
        return MakeMethodNotAllowed("POST", req.version(), req.keep_alive());
    }

    json::value parsed;
    try {
        parsed = json::parse(req.body());
    } catch (const std::exception&) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson("invalidArgument", "Failed to parse tick request JSON"),
                                req.version(), req.keep_alive());
    }

    if (!parsed.is_object()) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson("invalidArgument", "Failed to parse tick request JSON"),
                                req.version(), req.keep_alive());
    }

    const auto* delta_val = parsed.as_object().if_contains("timeDelta");
    if (!delta_val) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson("invalidArgument", "Failed to parse tick request JSON"),
                                req.version(), req.keep_alive());
    }

    std::int64_t delta_ms = 0;
    if (delta_val->is_int64()) {
        delta_ms = delta_val->as_int64();
        if (delta_ms < 0) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson("invalidArgument", "Failed to parse tick request JSON"),
                                    req.version(), req.keep_alive());
        }
    } else if (delta_val->is_uint64()) {
        std::uint64_t u_delta = delta_val->as_uint64();
        if (u_delta > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson("invalidArgument", "Failed to parse tick request JSON"),
                                    req.version(), req.keep_alive());
        }
        delta_ms = static_cast<std::int64_t>(u_delta);
    } else {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson("invalidArgument", "Failed to parse tick request JSON"),
                                req.version(), req.keep_alive());
    }

    app_.Tick(std::chrono::milliseconds{delta_ms});
    return MakeJsonResponse(http::status::ok, "{}", req.version(), req.keep_alive());
}

std::optional<app::Token> ApiHandler::TryExtractToken(const StringRequest& req) {
    auto it = req.find(http::field::authorization);
    if (it == req.end()) {
        return std::nullopt;
    }

    std::string_view auth = it->value();
    constexpr std::string_view prefix = "Bearer ";
    if (!auth.starts_with(prefix)) {
        return std::nullopt;
    }

    std::string_view token_str = auth.substr(prefix.size());
    if (token_str.size() != 32) {
        return std::nullopt;
    }

    for (char c : token_str) {
        bool is_hex = (c >= '0' && c <= '9') ||
                      (c >= 'a' && c <= 'f') ||
                      (c >= 'A' && c <= 'F');
        if (!is_hex) {
            return std::nullopt;
        }
    }

    return app::Token{std::string(token_str)};
}

StringResponse ApiHandler::MakeJsonResponse(http::status status, std::string_view body,
                                            unsigned version, bool keep_alive, bool is_head) {
    StringResponse res{status, version};
    res.set(http::field::content_type, "application/json");
    res.set(http::field::cache_control, "no-cache");
    res.keep_alive(keep_alive);
    res.content_length(body.size());
    if (!is_head) {
        res.body() = std::string(body);
    }
    return res;
}

StringResponse ApiHandler::MakeMethodNotAllowed(std::string_view allow_methods,
                                                unsigned version, bool keep_alive) {
    StringResponse res{http::status::method_not_allowed, version};
    res.set(http::field::content_type, "application/json");
    res.set(http::field::cache_control, "no-cache");
    res.set(http::field::allow, allow_methods);
    res.keep_alive(keep_alive);
    std::string body = MakeErrorJson("invalidMethod", "Invalid method");
    res.content_length(body.size());
    res.body() = std::move(body);
    return res;
}

std::string ApiHandler::MakeErrorJson(std::string_view code, std::string_view message) {
    json::object obj;
    obj["code"] = std::string(code);
    obj["message"] = std::string(message);
    return json::serialize(obj);
}

}  // namespace http_handler
