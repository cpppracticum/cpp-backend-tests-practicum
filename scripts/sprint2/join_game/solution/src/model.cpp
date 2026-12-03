#include "model.h"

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

std::shared_ptr<Dog> GameSession::AddDog(std::string name) {
    auto dog = std::make_shared<Dog>(Dog::Id{next_dog_id_++}, std::move(name));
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
    if (auto it = map_id_to_session_.find(map_id); it != map_id_to_session_.end()) {
        return it->second;
    }
    auto session = std::make_shared<GameSession>(map);
    map_id_to_session_.emplace(map_id, session);
    return session;
}

}  // namespace model
