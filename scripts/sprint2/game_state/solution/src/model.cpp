#include "model.h"

#include <algorithm>
#include <stdexcept>

namespace model {
using namespace std::literals;

void Map::AddOffice(Office office) {
    if (warehouse_id_to_index_.contains(office.GetId())) {
        throw std::invalid_argument("Duplicate warehouse");
    }

    const size_t index = offices_.size();
    Office& o = offices_.emplace_back(std::move(office));
    try {
        warehouse_id_to_index_.emplace(o.GetId(), index);
    } catch (...) {
        offices_.pop_back();
        throw;
    }
}

Position GameSession::GenerateRandomPosition() {
    const auto& roads = map_.GetRoads();
    if (roads.empty()) {
        return {0.0, 0.0};
    }

    std::uniform_int_distribution<size_t> road_dist(0, roads.size() - 1);
    const auto& road = roads[road_dist(gen_)];

    if (road.IsHorizontal()) {
        auto [min_x, max_x] = std::minmax(road.GetStart().x, road.GetEnd().x);
        std::uniform_real_distribution<double> coord_dist(static_cast<double>(min_x), static_cast<double>(max_x));
        return {coord_dist(gen_), static_cast<double>(road.GetStart().y)};
    } else {
        auto [min_y, max_y] = std::minmax(road.GetStart().y, road.GetEnd().y);
        std::uniform_real_distribution<double> coord_dist(static_cast<double>(min_y), static_cast<double>(max_y));
        return {static_cast<double>(road.GetStart().x), coord_dist(gen_)};
    }
}

std::shared_ptr<Dog> GameSession::AddDog(std::string name) {
    auto dog = std::make_shared<Dog>(Dog::Id{next_dog_id_++}, std::move(name), GenerateRandomPosition());
    dogs_.push_back(dog);
    return dog;
}

void Game::AddMap(Map map) {
    const size_t index = maps_.size();
    if (auto [it, inserted] = map_id_to_index_.emplace(map.GetId(), index); !inserted) {
        throw std::invalid_argument("Map with id "s + *map.GetId() + " already exists"s);
    } else {
        try {
            maps_.emplace_back(std::move(map));
        } catch (...) {
            map_id_to_index_.erase(it);
            throw;
        }
    }
}

std::shared_ptr<GameSession> Game::FindOrCreateSession(const Map::Id& map_id) {
    const Map* map = FindMap(map_id);
    if (!map) {
        return nullptr;
    }

    if (auto it = sessions_.find(map_id); it != sessions_.end()) {
        return it->second;
    }

    auto session = std::make_shared<GameSession>(*map);
    sessions_.emplace(map_id, session);
    return session;
}

}  // namespace model
