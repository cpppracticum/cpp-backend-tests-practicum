#include "json_loader.h"

#include <boost/json.hpp>
#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace json = boost::json;
using namespace std::literals;

namespace json_loader {

namespace {

model::Road ParseRoad(const json::object& road_obj) {
    model::Coord x0 = road_obj.at("x0").to_number<int>();
    model::Coord y0 = road_obj.at("y0").to_number<int>();
    if (auto it = road_obj.find("x1"); it != road_obj.end()) {
        model::Coord x1 = it->value().to_number<int>();
        return model::Road{model::Road::HORIZONTAL, {x0, y0}, x1};
    }
    model::Coord y1 = road_obj.at("y1").to_number<int>();
    return model::Road{model::Road::VERTICAL, {x0, y0}, y1};
}

model::Building ParseBuilding(const json::object& bld_obj) {
    model::Coord x = bld_obj.at("x").to_number<int>();
    model::Coord y = bld_obj.at("y").to_number<int>();
    model::Dimension w = bld_obj.at("w").to_number<int>();
    model::Dimension h = bld_obj.at("h").to_number<int>();
    return model::Building{model::Rectangle{{x, y}, {w, h}}};
}

model::Office ParseOffice(const json::object& off_obj) {
    std::string id = std::string(off_obj.at("id").as_string());
    model::Coord x = off_obj.at("x").to_number<int>();
    model::Coord y = off_obj.at("y").to_number<int>();
    model::Dimension offset_x = off_obj.at("offsetX").to_number<int>();
    model::Dimension offset_y = off_obj.at("offsetY").to_number<int>();
    return model::Office{model::Office::Id{std::move(id)}, {x, y}, {offset_x, offset_y}};
}

}  // namespace

LoadedGame LoadGame(const std::filesystem::path& json_path) {
    std::ifstream ifs(json_path);
    if (!ifs.is_open()) {
        throw std::runtime_error("Failed to open config file: "s + json_path.string());
    }

    std::stringstream ss;
    ss << ifs.rdbuf();

    json::value val;
    try {
        val = json::parse(ss.str());
    } catch (const std::exception& ex) {
        throw std::runtime_error("Failed to parse JSON in "s + json_path.string() + ": "s + ex.what());
    }

    const auto& root_obj = val.as_object();

    LoadedGame loaded;

    double default_dog_speed = 1.0;
    if (auto it = root_obj.find("defaultDogSpeed"); it != root_obj.end()) {
        default_dog_speed = it->value().to_number<double>();
    }
    loaded.game.SetDefaultDogSpeed(default_dog_speed);

    std::size_t default_bag_capacity = 3;
    if (auto it = root_obj.find("defaultBagCapacity"); it != root_obj.end()) {
        default_bag_capacity = static_cast<std::size_t>(it->value().to_number<std::int64_t>());
    }
    loaded.game.SetDefaultBagCapacity(default_bag_capacity);
	
	double dog_retirement_time_sec = 60.0;
    if (auto it = root_obj.find("dogRetirementTime"); it != root_obj.end()) {
        dog_retirement_time_sec = it->value().to_number<double>();
    }
    loaded.game.SetDogRetirementTime(std::chrono::milliseconds{
        static_cast<std::int64_t>(std::llround(dog_retirement_time_sec * 1000.0))
    });
	

    if (auto it = root_obj.find("lootGeneratorConfig"); it != root_obj.end()) {
        const auto& loot_cfg_obj = it->value().as_object();
        double period_sec = loot_cfg_obj.at("period").to_number<double>();
        double probability = loot_cfg_obj.at("probability").to_number<double>();

        auto period_ms = std::chrono::milliseconds{
            static_cast<std::int64_t>(std::llround(period_sec * 1000.0))
        };
        loaded.game.SetLootGeneratorConfig(model::LootGeneratorConfig{period_ms, probability});
    }

    const auto& maps_arr = root_obj.at("maps").as_array();

    for (const auto& map_val : maps_arr) {
        const auto& map_obj = map_val.as_object();
        std::string id = std::string(map_obj.at("id").as_string());
        std::string name = std::string(map_obj.at("name").as_string());

        model::Map::Id map_id{id};
        model::Map map{map_id, std::move(name)};

        double map_dog_speed = default_dog_speed;
        if (auto it = map_obj.find("dogSpeed"); it != map_obj.end()) {
            map_dog_speed = it->value().to_number<double>();
        }
        map.SetDogSpeed(map_dog_speed);

        std::size_t map_bag_capacity = default_bag_capacity;
        if (auto it = map_obj.find("bagCapacity"); it != map_obj.end()) {
            map_bag_capacity = static_cast<std::size_t>(it->value().to_number<std::int64_t>());
        }
        map.SetBagCapacity(map_bag_capacity);

        if (auto it = map_obj.find("lootTypes"); it != map_obj.end()) {
            const auto& loot_types_arr = it->value().as_array();
            if (loot_types_arr.empty()) {
                throw std::runtime_error("Map lootTypes cannot be empty"s);
            }

            std::vector<int> loot_values;
            loot_values.reserve(loot_types_arr.size());
            for (const auto& lt_val : loot_types_arr) {
                const auto& lt_obj = lt_val.as_object();
                int value = 0;
                if (auto val_it = lt_obj.find("value"); val_it != lt_obj.end()) {
                    value = static_cast<int>(val_it->value().to_number<std::int64_t>());
                }
                loot_values.push_back(value);
            }

            map.SetLootValues(std::move(loot_values));
            loaded.loot_types.AddLootTypes(map_id, loot_types_arr);
        }

        for (const auto& road_val : map_obj.at("roads").as_array()) {
            map.AddRoad(ParseRoad(road_val.as_object()));
        }

        if (auto it = map_obj.find("buildings"); it != map_obj.end()) {
            for (const auto& bld_val : it->value().as_array()) {
                map.AddBuilding(ParseBuilding(bld_val.as_object()));
            }
        }

        if (auto it = map_obj.find("offices"); it != map_obj.end()) {
            for (const auto& off_val : it->value().as_array()) {
                map.AddOffice(ParseOffice(off_val.as_object()));
            }
        }

        loaded.game.AddMap(std::move(map));
    }

    return loaded;
}

}  // namespace json_loader
