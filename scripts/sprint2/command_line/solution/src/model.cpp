#include "model.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace model {
using namespace std::literals;

namespace {
constexpr double HALF_ROAD_WIDTH = 0.4;
constexpr double EPS = 1e-9;

bool ContainsPoint(const Map::RoadBounds& b, Position pos) noexcept {
    return pos.x >= b.min_x - EPS && pos.x <= b.max_x + EPS &&
           pos.y >= b.min_y - EPS && pos.y <= b.max_y + EPS;
}
}  // namespace

void Map::AddRoad(const Road& road) {
    roads_.emplace_back(road);
    if (road.IsHorizontal()) {
        auto [min_x, max_x] = std::minmax(road.GetStart().x, road.GetEnd().x);
        Coord y = road.GetStart().y;
        RoadBounds bounds{
            static_cast<double>(min_x) - HALF_ROAD_WIDTH,
            static_cast<double>(max_x) + HALF_ROAD_WIDTH,
            static_cast<double>(y) - HALF_ROAD_WIDTH,
            static_cast<double>(y) + HALF_ROAD_WIDTH
        };
        horizontal_roads_[y].push_back(bounds);
    } else {
        auto [min_y, max_y] = std::minmax(road.GetStart().y, road.GetEnd().y);
        Coord x = road.GetStart().x;
        RoadBounds bounds{
            static_cast<double>(x) - HALF_ROAD_WIDTH,
            static_cast<double>(x) + HALF_ROAD_WIDTH,
            static_cast<double>(min_y) - HALF_ROAD_WIDTH,
            static_cast<double>(max_y) + HALF_ROAD_WIDTH
        };
        vertical_roads_[x].push_back(bounds);
    }
}

std::vector<Map::RoadBounds> Map::FindRoadsContaining(Position pos) const {
    std::vector<RoadBounds> result;

    Coord base_y = static_cast<Coord>(std::round(pos.y));
    for (Coord y = base_y - 1; y <= base_y + 1; ++y) {
        if (auto it = horizontal_roads_.find(y); it != horizontal_roads_.end()) {
            for (const auto& b : it->second) {
                if (ContainsPoint(b, pos)) {
                    result.push_back(b);
                }
            }
        }
    }

    Coord base_x = static_cast<Coord>(std::round(pos.x));
    for (Coord x = base_x - 1; x <= base_x + 1; ++x) {
        if (auto it = vertical_roads_.find(x); it != vertical_roads_.end()) {
            for (const auto& b : it->second) {
                if (ContainsPoint(b, pos)) {
                    result.push_back(b);
                }
            }
        }
    }

    return result;
}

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

Position GameSession::GenerateStartPosition() {
    const auto& roads = map_.GetRoads();
    if (roads.empty()) {
        return {0.0, 0.0};
    }

    if (!randomize_spawn_points_) {
        const auto& start = roads.front().GetStart();
        return {static_cast<double>(start.x), static_cast<double>(start.y)};
    }

    std::uniform_int_distribution<size_t> road_dist(0, roads.size() - 1);
    const auto& road = roads[road_dist(gen_)];
    if (road.IsHorizontal()) {
        auto [min_x, max_x] = std::minmax(road.GetStart().x, road.GetEnd().x);
        std::uniform_real_distribution<double> pos_dist(min_x, max_x);
        return {pos_dist(gen_), static_cast<double>(road.GetStart().y)};
    } else {
        auto [min_y, max_y] = std::minmax(road.GetStart().y, road.GetEnd().y);
        std::uniform_real_distribution<double> pos_dist(min_y, max_y);
        return {static_cast<double>(road.GetStart().x), pos_dist(gen_)};
    }
}

std::shared_ptr<Dog> GameSession::AddDog(std::string name) {
    auto dog = std::make_shared<Dog>(Dog::Id{next_dog_id_++}, std::move(name), GenerateStartPosition());
    dogs_.push_back(dog);
    return dog;
}

void GameSession::Tick(std::chrono::milliseconds delta) {
    double dt = static_cast<double>(delta.count()) / 1000.0;
    if (dt <= 0.0) {
        return;
    }
    for (auto& dog : dogs_) {
        MoveDog(*dog, dt);
    }
}

void GameSession::MoveDog(Dog& dog, double dt) {
    Speed speed = dog.GetSpeed();
    if (speed.vx == 0.0 && speed.vy == 0.0) {
        return;
    }

    Position cur = dog.GetPosition();
    Position target{cur.x + speed.vx * dt, cur.y + speed.vy * dt};

    while (true) {
        auto roads = map_.FindRoadsContaining(cur);
        if (roads.empty()) {
            dog.SetPosition(cur);
            dog.SetSpeed({0.0, 0.0});
            return;
        }

        if (speed.vx > 0.0) {
            double max_x = cur.x;
            for (const auto& r : roads) {
                max_x = std::max(max_x, r.max_x);
            }
            if (max_x >= target.x - EPS) {
                dog.SetPosition(target);
                return;
            }
            if (max_x <= cur.x + EPS) {
                dog.SetPosition({max_x, cur.y});
                dog.SetSpeed({0.0, 0.0});
                return;
            }
            cur.x = max_x;
        } else if (speed.vx < 0.0) {
            double min_x = cur.x;
            for (const auto& r : roads) {
                min_x = std::min(min_x, r.min_x);
            }
            if (min_x <= target.x + EPS) {
                dog.SetPosition(target);
                return;
            }
            if (min_x >= cur.x - EPS) {
                dog.SetPosition({min_x, cur.y});
                dog.SetSpeed({0.0, 0.0});
                return;
            }
            cur.x = min_x;
        } else if (speed.vy > 0.0) {
            double max_y = cur.y;
            for (const auto& r : roads) {
                max_y = std::max(max_y, r.max_y);
            }
            if (max_y >= target.y - EPS) {
                dog.SetPosition(target);
                return;
            }
            if (max_y <= cur.y + EPS) {
                dog.SetPosition({cur.x, max_y});
                dog.SetSpeed({0.0, 0.0});
                return;
            }
            cur.y = max_y;
        } else if (speed.vy < 0.0) {
            double min_y = cur.y;
            for (const auto& r : roads) {
                min_y = std::min(min_y, r.min_y);
            }
            if (min_y <= target.y + EPS) {
                dog.SetPosition(target);
                return;
            }
            if (min_y >= cur.y - EPS) {
                dog.SetPosition({cur.x, min_y});
                dog.SetSpeed({0.0, 0.0});
                return;
            }
            cur.y = min_y;
        }
    }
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

    auto session = std::make_shared<GameSession>(*map, randomize_spawn_points_);
    sessions_.emplace(map_id, session);
    return session;
}

void Game::Tick(std::chrono::milliseconds delta) {
    for (auto& [id, session] : sessions_) {
        session->Tick(delta);
    }
}

}  // namespace model
