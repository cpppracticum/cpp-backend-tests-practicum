#include "api_handler.h"
#include <charconv>

#include <boost/json.hpp>
#include <chrono>
#include <limits>
#include <sstream>

namespace http_handler {
namespace json = boost::json;

namespace {

namespace endpoints {
constexpr std::string_view API_PREFIX = "/api/";
constexpr std::string_view MAPS = "/api/v1/maps";
constexpr std::string_view MAPS_PREFIX = "/api/v1/maps/";
constexpr std::string_view GAME_JOIN = "/api/v1/game/join";
constexpr std::string_view GAME_PLAYERS = "/api/v1/game/players";
constexpr std::string_view GAME_STATE = "/api/v1/game/state";
constexpr std::string_view GAME_PLAYER_ACTION = "/api/v1/game/player/action";
constexpr std::string_view GAME_TICK = "/api/v1/game/tick";
constexpr std::string_view GAME_RECORDS = "/api/v1/game/records";


}  // namespace endpoints

namespace json_keys {
constexpr json::string_view ID = "id";
constexpr json::string_view NAME = "name";
constexpr json::string_view X = "x";
constexpr json::string_view Y = "y";
constexpr json::string_view W = "w";
constexpr json::string_view H = "h";
constexpr json::string_view X0 = "x0";
constexpr json::string_view Y0 = "y0";
constexpr json::string_view X1 = "x1";
constexpr json::string_view Y1 = "y1";
constexpr json::string_view OFFSET_X = "offsetX";
constexpr json::string_view OFFSET_Y = "offsetY";
constexpr json::string_view ROADS = "roads";
constexpr json::string_view BUILDINGS = "buildings";
constexpr json::string_view OFFICES = "offices";
constexpr json::string_view LOOT_TYPES = "lootTypes";
constexpr json::string_view USER_NAME = "userName";
constexpr json::string_view MAP_ID = "mapId";
constexpr json::string_view AUTH_TOKEN = "authToken";
constexpr json::string_view PLAYER_ID = "playerId";
constexpr json::string_view POS = "pos";
constexpr json::string_view SPEED = "speed";
constexpr json::string_view DIR = "dir";
constexpr json::string_view BAG = "bag";
constexpr json::string_view TYPE = "type";
constexpr json::string_view SCORE = "score";
constexpr json::string_view PLAYERS = "players";
constexpr json::string_view LOST_OBJECTS = "lostObjects";
constexpr json::string_view MOVE = "move";
constexpr json::string_view TIME_DELTA = "timeDelta";
constexpr json::string_view CODE = "code";
constexpr json::string_view MESSAGE = "message";
constexpr json::string_view PLAY_TIME = "playTime";

}  // namespace json_keys



namespace error_codes {
constexpr std::string_view BAD_REQUEST = "badRequest";
constexpr std::string_view MAP_NOT_FOUND = "mapNotFound";
constexpr std::string_view INVALID_ARGUMENT = "invalidArgument";
constexpr std::string_view INVALID_METHOD = "invalidMethod";
}  // namespace error_codes


namespace http_constants {
constexpr std::string_view CONTENT_TYPE_JSON = "application/json";
constexpr std::string_view CACHE_CONTROL_NO_CACHE = "no-cache";
constexpr std::string_view BEARER_PREFIX = "Bearer ";
constexpr std::string_view ALLOW_GET_HEAD = "GET, HEAD";
constexpr std::string_view ALLOW_POST = "POST";

constexpr std::string_view EMPTY_JSON_OBJECT = "{}";
}  // namespace http_constants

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
        r[json_keys::X0] = road.GetStart().x;
        r[json_keys::Y0] = road.GetStart().y;
        if (road.IsHorizontal()) {
            r[json_keys::X1] = road.GetEnd().x;
        } else {
            r[json_keys::Y1] = road.GetEnd().y;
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
        b[json_keys::X] = bounds.position.x;
        b[json_keys::Y] = bounds.position.y;
        b[json_keys::W] = bounds.size.width;
        b[json_keys::H] = bounds.size.height;
        buildings_arr.push_back(std::move(b));
    }
    return buildings_arr;
}

json::array SerializeOffices(const model::Map::Offices& offices) {
    json::array offices_arr;
    for (const auto& office : offices) {
        json::object o;
        o[json_keys::ID] = *office.GetId();
        o[json_keys::X] = office.GetPosition().x;
        o[json_keys::Y] = office.GetPosition().y;
        o[json_keys::OFFSET_X] = office.GetOffset().dx;
        o[json_keys::OFFSET_Y] = office.GetOffset().dy;
        offices_arr.push_back(std::move(o));
    }
    return offices_arr;
}

std::optional<std::pair<size_t, size_t>> ParseRecordsParams(std::string_view full_target) {
    size_t start = 0;
    size_t max_items = 100;

    auto q_pos = full_target.find('?');
    if (q_pos == std::string_view::npos) {
        return std::make_pair(start, max_items);
    }

    std::string_view query = full_target.substr(q_pos + 1);
    while (!query.empty()) {
        auto amp_pos = query.find('&');
        std::string_view param = query.substr(0, amp_pos);
        auto eq_pos = param.find('=');
        if (eq_pos != std::string_view::npos) {
            std::string_view key = param.substr(0, eq_pos);
            std::string_view val = param.substr(eq_pos + 1);

            if (key == "start") {
                size_t parsed = 0;
                auto [ptr, ec] = std::from_chars(val.data(), val.data() + val.size(), parsed);
                if (ec != std::errc{} || ptr != val.data() + val.size()) {
                    return std::nullopt;
                }
                start = parsed;
            } else if (key == "maxItems") {
                size_t parsed = 0;
                auto [ptr, ec] = std::from_chars(val.data(), val.data() + val.size(), parsed);
                if (ec != std::errc{} || ptr != val.data() + val.size() || parsed > 100) {
                    return std::nullopt;
                }
                max_items = parsed;
            }
        }
        if (amp_pos == std::string_view::npos) {
            break;
        }
        query.remove_prefix(amp_pos + 1);
    }

    return std::make_pair(start, max_items);
}


}  // namespace

bool ApiHandler::IsApiRequest(const StringRequest& req) const {
    return req.target().starts_with(endpoints::API_PREFIX);
}

StringResponse ApiHandler::HandleRequest(const StringRequest& req) {
    std::string_view target = req.target();
    if (auto q_pos = target.find('?'); q_pos != std::string_view::npos) {
        target = target.substr(0, q_pos);
    }

    if (target == endpoints::MAPS || target.starts_with(endpoints::MAPS_PREFIX)) {
        return HandleMapsRequest(req, target);
    }

    if (target == endpoints::GAME_JOIN) {
        return HandleJoinGame(req);
    }

    if (target == endpoints::GAME_PLAYERS) {
        return HandleGetPlayers(req);
    }

    if (target == endpoints::GAME_STATE) {
        return HandleGetState(req);
    }

    if (target == endpoints::GAME_PLAYER_ACTION) {
        return HandlePlayerAction(req);
    }
	
	if (target == endpoints::GAME_RECORDS) {
        return HandleGetRecords(req);
    }


    if (target == endpoints::GAME_TICK) {
        if (!allow_manual_tick_) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson(error_codes::BAD_REQUEST, "Invalid endpoint"),
                                    req.version(), req.keep_alive());
        }
        return HandleTick(req);
    }

    return MakeJsonResponse(http::status::bad_request,
                            MakeErrorJson(error_codes::BAD_REQUEST, "Bad request"),
                            req.version(), req.keep_alive());
}

StringResponse ApiHandler::HandleGetRecords(const StringRequest& req) {
    if (req.method() != http::verb::get && req.method() != http::verb::head) {
        return MakeMethodNotAllowed(http_constants::ALLOW_GET_HEAD, req.version(), req.keep_alive());
    }
    bool is_head = (req.method() == http::verb::head);

    auto params = ParseRecordsParams(req.target());
    if (!params) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson(error_codes::INVALID_ARGUMENT, "Invalid query parameters"),
                                req.version(), req.keep_alive(), is_head);
    }

    auto [start, max_items] = *params;
    auto records = app_.GetRecords(start, max_items);

    json::array arr;
    for (const auto& rec : records) {
        json::object obj;
        obj[json_keys::NAME] = rec.name;
        obj[json_keys::SCORE] = rec.score;
        obj[json_keys::PLAY_TIME] = static_cast<double>(rec.play_time_ms) / 1000.0;
        arr.push_back(std::move(obj));
    }

    return MakeJsonResponse(http::status::ok, json::serialize(arr),
                            req.version(), req.keep_alive(), is_head);
}


StringResponse ApiHandler::HandleMapsRequest(const StringRequest& req, std::string_view target) {
    if (req.method() != http::verb::get && req.method() != http::verb::head) {
        return MakeMethodNotAllowed(http_constants::ALLOW_GET_HEAD, req.version(), req.keep_alive());
    }
    bool is_head = (req.method() == http::verb::head);

    if (target == endpoints::MAPS) {
        json::array arr;
        for (const auto& map : app_.GetMaps()) {
            json::object obj;
            obj[json_keys::ID] = *map.GetId();
            obj[json_keys::NAME] = map.GetName();
            arr.push_back(std::move(obj));
        }
        return MakeJsonResponse(http::status::ok, json::serialize(arr),
                                req.version(), req.keep_alive(), is_head);
    }

			  
    std::string_view map_id_str = target.substr(endpoints::MAPS_PREFIX.size());
    const model::Map* map = app_.FindMap(model::Map::Id{std::string(map_id_str)});
    if (!map) {
        return MakeJsonResponse(http::status::not_found,
                                MakeErrorJson(error_codes::MAP_NOT_FOUND, "Map not found"),
                                req.version(), req.keep_alive(), is_head);
    }

    json::object map_obj;
    map_obj[json_keys::ID] = *map->GetId();
    map_obj[json_keys::NAME] = map->GetName();
    map_obj[json_keys::ROADS] = SerializeRoads(map->GetRoads());
    map_obj[json_keys::BUILDINGS] = SerializeBuildings(map->GetBuildings());
    map_obj[json_keys::OFFICES] = SerializeOffices(map->GetOffices());

    if (const auto* loot_types = app_.GetLootTypes(map->GetId())) {
        map_obj[json_keys::LOOT_TYPES] = *loot_types;
    }
			  

    return MakeJsonResponse(http::status::ok, json::serialize(map_obj),
                            req.version(), req.keep_alive(), is_head);
}

StringResponse ApiHandler::HandleJoinGame(const StringRequest& req) {
    if (req.method() != http::verb::post) {
        return MakeMethodNotAllowed(http_constants::ALLOW_POST, req.version(), req.keep_alive());
    }

    json::value parsed;
    try {
        parsed = json::parse(req.body());
    } catch (const std::exception&) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson(error_codes::INVALID_ARGUMENT, "Join game request parse error"),
                                req.version(), req.keep_alive());
    }

    if (!parsed.is_object()) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson(error_codes::INVALID_ARGUMENT, "Join game request parse error"),
                                req.version(), req.keep_alive());
    }

    const auto& obj = parsed.as_object();
    const auto* name_val = obj.if_contains(json_keys::USER_NAME);
    const auto* map_val = obj.if_contains(json_keys::MAP_ID);
    if (!name_val || !name_val->is_string() || !map_val || !map_val->is_string()) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson(error_codes::INVALID_ARGUMENT, "Join game request parse error"),
                                req.version(), req.keep_alive());
    }

    std::string user_name(name_val->as_string());
    std::string map_id(map_val->as_string());

    try {
        auto result = app_.JoinGame(std::move(user_name), std::move(map_id));
        json::object resp_obj;
        resp_obj[json_keys::AUTH_TOKEN] = *result.token;
        resp_obj[json_keys::PLAYER_ID] = *result.player_id;
        return MakeJsonResponse(http::status::ok, json::serialize(resp_obj),
                                req.version(), req.keep_alive());
    } catch (const app::ApplicationError& err) {
        if (err.GetReason() == app::ApplicationErrorReason::InvalidName) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson(error_codes::INVALID_ARGUMENT, "Invalid name"),
                                    req.version(), req.keep_alive());
        }
        if (err.GetReason() == app::ApplicationErrorReason::UnknownMap) {
            return MakeJsonResponse(http::status::not_found,
                                    MakeErrorJson(error_codes::MAP_NOT_FOUND, "Map not found"),
                                    req.version(), req.keep_alive());
        }
        throw;
    }
}

StringResponse ApiHandler::HandleGetPlayers(const StringRequest& req) {
    if (req.method() != http::verb::get && req.method() != http::verb::head) {
        return MakeMethodNotAllowed(http_constants::ALLOW_GET_HEAD, req.version(), req.keep_alive());
    }
    bool is_head = (req.method() == http::verb::head);

    return ExecuteAuthorized(req, [this, &req, is_head](const std::shared_ptr<app::Player>& player) {
        auto players = app_.GetPlayersInSession(player->GetSession());
        json::object players_obj;
        for (const auto& p : players) {
            json::object info;
            info[json_keys::NAME] = p->GetName();
            players_obj[std::to_string(*p->GetId())] = std::move(info);
        }
        return MakeJsonResponse(http::status::ok, json::serialize(players_obj),
                                req.version(), req.keep_alive(), is_head);
    });
}

StringResponse ApiHandler::HandleGetState(const StringRequest& req) {
    if (req.method() != http::verb::get && req.method() != http::verb::head) {
        return MakeMethodNotAllowed(http_constants::ALLOW_GET_HEAD, req.version(), req.keep_alive());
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
            dog_obj[json_keys::POS] = std::move(pos_arr);

            json::array speed_arr;
            speed_arr.push_back(dog->GetSpeed().vx);
            speed_arr.push_back(dog->GetSpeed().vy);
            dog_obj[json_keys::SPEED] = std::move(speed_arr);

            dog_obj[json_keys::DIR] = DirectionToString(dog->GetDirection());

            json::array bag_arr;
            for (const auto& item : dog->GetBag()) {
                json::object item_obj;
                item_obj[json_keys::ID] = *item.id;
                item_obj[json_keys::TYPE] = item.type;
                bag_arr.push_back(std::move(item_obj));
            }
            dog_obj[json_keys::BAG] = std::move(bag_arr);
            dog_obj[json_keys::SCORE] = dog->GetScore();

            players_obj[std::to_string(*p->GetId())] = std::move(dog_obj);
        }

        json::object lost_objects_obj;
        for (const auto& obj : session->GetLostObjects()) {
            json::object item_obj;
            item_obj[json_keys::TYPE] = obj.type;

            json::array pos_arr;
            pos_arr.push_back(obj.pos.x);
            pos_arr.push_back(obj.pos.y);
            item_obj[json_keys::POS] = std::move(pos_arr);

            lost_objects_obj[std::to_string(*obj.id)] = std::move(item_obj);
        }

        json::object root;
        root[json_keys::PLAYERS] = std::move(players_obj);
        root[json_keys::LOST_OBJECTS] = std::move(lost_objects_obj);
        return MakeJsonResponse(http::status::ok, json::serialize(root),
                                req.version(), req.keep_alive(), is_head);
    });
}

StringResponse ApiHandler::HandlePlayerAction(const StringRequest& req) {
    if (req.method() != http::verb::post) {
        return MakeMethodNotAllowed(http_constants::ALLOW_POST, req.version(), req.keep_alive());
    }

    return ExecuteAuthorized(req, [this, &req](const std::shared_ptr<app::Player>& player) {
        auto content_type_it = req.find(http::field::content_type);
        if (content_type_it == req.end() || content_type_it->value() != http_constants::CONTENT_TYPE_JSON) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson(error_codes::INVALID_ARGUMENT, "Invalid content type"),
                                    req.version(), req.keep_alive());
        }

        json::value parsed;
        try {
            parsed = json::parse(req.body());
        } catch (const std::exception&) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson(error_codes::INVALID_ARGUMENT, "Failed to parse action"),
                                    req.version(), req.keep_alive());
        }

        if (!parsed.is_object()) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson(error_codes::INVALID_ARGUMENT, "Failed to parse action"),
                                    req.version(), req.keep_alive());
        }

        const auto* move_val = parsed.as_object().if_contains(json_keys::MOVE);
        if (!move_val || !move_val->is_string()) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson(error_codes::INVALID_ARGUMENT, "Failed to parse action"),
                                    req.version(), req.keep_alive());
        }

        try {
            app_.MovePlayer(player, move_val->as_string());
        } catch (const app::ApplicationError& err) {
            if (err.GetReason() == app::ApplicationErrorReason::InvalidArgument) {
                return MakeJsonResponse(http::status::bad_request,
                                        MakeErrorJson(error_codes::INVALID_ARGUMENT, "Failed to parse action"),
                                        req.version(), req.keep_alive());
            }
            throw;
        }

        return MakeJsonResponse(http::status::ok, http_constants::EMPTY_JSON_OBJECT, req.version(), req.keep_alive());
    });
}

StringResponse ApiHandler::HandleTick(const StringRequest& req) {
    if (req.method() != http::verb::post) {
        return MakeMethodNotAllowed(http_constants::ALLOW_POST, req.version(), req.keep_alive());
    }

    json::value parsed;
    try {
        parsed = json::parse(req.body());
    } catch (const std::exception&) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson(error_codes::INVALID_ARGUMENT, "Failed to parse tick request JSON"),
                                req.version(), req.keep_alive());
    }

    if (!parsed.is_object()) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson(error_codes::INVALID_ARGUMENT, "Failed to parse tick request JSON"),
                                req.version(), req.keep_alive());
    }

    const auto* delta_val = parsed.as_object().if_contains(json_keys::TIME_DELTA);
    if (!delta_val) {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson(error_codes::INVALID_ARGUMENT, "Failed to parse tick request JSON"),
                                req.version(), req.keep_alive());
    }

    std::int64_t delta_ms = 0;
    if (delta_val->is_int64()) {
        delta_ms = delta_val->as_int64();
        if (delta_ms < 0) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson(error_codes::INVALID_ARGUMENT, "Failed to parse tick request JSON"),
                                    req.version(), req.keep_alive());
        }
    } else if (delta_val->is_uint64()) {
        std::uint64_t u_delta = delta_val->as_uint64();
        if (u_delta > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return MakeJsonResponse(http::status::bad_request,
                                    MakeErrorJson(error_codes::INVALID_ARGUMENT, "Failed to parse tick request JSON"),
                                    req.version(), req.keep_alive());
        }
        delta_ms = static_cast<std::int64_t>(u_delta);
    } else {
        return MakeJsonResponse(http::status::bad_request,
                                MakeErrorJson(error_codes::INVALID_ARGUMENT, "Failed to parse tick request JSON"),
                                req.version(), req.keep_alive());
    }

    app_.Tick(std::chrono::milliseconds{delta_ms});
    return MakeJsonResponse(http::status::ok, http_constants::EMPTY_JSON_OBJECT, req.version(), req.keep_alive());
}

std::optional<app::Token> ApiHandler::TryExtractToken(const StringRequest& req) {
    auto it = req.find(http::field::authorization);
    if (it == req.end()) {
        return std::nullopt;
    }

    std::string_view auth = it->value();
			  
    if (!auth.starts_with(http_constants::BEARER_PREFIX)) {
        return std::nullopt;
    }



    std::string_view token_str = auth.substr(http_constants::BEARER_PREFIX.size());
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
    res.set(http::field::content_type, http_constants::CONTENT_TYPE_JSON);
    res.set(http::field::cache_control, http_constants::CACHE_CONTROL_NO_CACHE);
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
    res.set(http::field::content_type, http_constants::CONTENT_TYPE_JSON);
    res.set(http::field::cache_control, http_constants::CACHE_CONTROL_NO_CACHE);
    res.set(http::field::allow, allow_methods);
    res.keep_alive(keep_alive);
    std::string body = MakeErrorJson(error_codes::INVALID_METHOD, "Invalid method");
    res.content_length(body.size());
    res.body() = std::move(body);
    return res;
}

std::string ApiHandler::MakeErrorJson(std::string_view code, std::string_view message) {
    json::object obj;
    obj[json_keys::CODE] = std::string(code);
    obj[json_keys::MESSAGE] = std::string(message);
    return json::serialize(obj);
}

}  // namespace http_handler


