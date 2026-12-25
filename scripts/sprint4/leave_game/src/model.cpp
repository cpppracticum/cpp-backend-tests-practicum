#include "model.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_set>

namespace model {

using namespace std::literals;

namespace {

constexpr double ROAD_HALF_WIDTH = 0.4;
constexpr double DOG_WIDTH = 0.6;
constexpr double ITEM_WIDTH = 0.0;
constexpr double OFFICE_WIDTH = 0.5;

class GameItemGathererProvider : public collision_detector::ItemGathererProvider {
public:
    GameItemGathererProvider(const std::vector<LostObject>& items,
                             const Map::Offices& offices,
                             const std::vector<collision_detector::Gatherer>& gatherers)
        : items_(items)
        , offices_(offices)
        , gatherers_(gatherers) {
    }

    std::size_t ItemsCount() const override {
        return items_.size() + offices_.size();
    }

    collision_detector::Item GetItem(std::size_t idx) const override {
        if (idx < items_.size()) {
            return {{items_[idx].pos.x, items_[idx].pos.y}, ITEM_WIDTH / 2.0};
        }
        const auto& office = offices_[idx - items_.size()];
        return {{static_cast<double>(office.GetPosition().x),
                 static_cast<double>(office.GetPosition().y)},
                OFFICE_WIDTH / 2.0};
    }

    std::size_t GatherersCount() const override {
        return gatherers_.size();
    }

    collision_detector::Gatherer GetGatherer(std::size_t idx) const override {
        return gatherers_[idx];
    }

private:
    const std::vector<LostObject>& items_;
    const Map::Offices& offices_;
    const std::vector<collision_detector::Gatherer>& gatherers_;
};

bool IsPointOnRoad(const Road& road, Position pos) {
    const auto start = road.GetStart();
    const auto end = road.GetEnd();
    const double min_x = std::min(static_cast<double>(start.x), static_cast<double>(end.x));
    const double max_x = std::max(static_cast<double>(start.x), static_cast<double>(end.x));
    const double min_y = std::min(static_cast<double>(start.y), static_cast<double>(end.y));
    const double max_y = std::max(static_cast<double>(start.y), static_cast<double>(end.y));

    return pos.x >= min_x - ROAD_HALF_WIDTH && pos.x <= max_x + ROAD_HALF_WIDTH &&
           pos.y >= min_y - ROAD_HALF_WIDTH && pos.y <= max_y + ROAD_HALF_WIDTH;
}

}  // namespace

void Map::AddOffice(Office office) {
    if (warehouse_id_to_index_.contains(office.GetId())) {
        throw std::invalid_argument("Duplicate warehouse");
    }

    const std::size_t index = offices_.size();
    Office& o = offices_.emplace_back(std::move(office));
    try {
        warehouse_id_to_index_.emplace(o.GetId(), index);
    } catch (...) {
        offices_.pop_back();
        throw;
    }
}

std::shared_ptr<Dog> GameSession::AddDog(std::string name) {
    const Position start_pos = GenerateStartPosition();
    auto dog = std::make_shared<Dog>(Dog::Id{next_dog_id_++}, std::move(name), start_pos);
    dogs_.push_back(dog);
    return dog;
}

Position GameSession::GenerateRandomRoadPosition() {
    const auto& roads = map_.GetRoads();
    if (roads.empty()) {
        return {0.0, 0.0};
    }

    std::uniform_int_distribution<std::size_t> road_dist(0, roads.size() - 1);
    const auto& road = roads[road_dist(gen_)];
    const auto start = road.GetStart();
    const auto end = road.GetEnd();

    if (road.IsHorizontal()) {
        const double min_x = std::min(static_cast<double>(start.x), static_cast<double>(end.x));
        const double max_x = std::max(static_cast<double>(start.x), static_cast<double>(end.x));
        std::uniform_real_distribution<double> x_dist(min_x, max_x);
        return {x_dist(gen_), static_cast<double>(start.y)};
    } else {
        const double min_y = std::min(static_cast<double>(start.y), static_cast<double>(end.y));
        const double max_y = std::max(static_cast<double>(start.y), static_cast<double>(end.y));
        std::uniform_real_distribution<double> y_dist(min_y, max_y);
        return {static_cast<double>(start.x), y_dist(gen_)};
    }
}

Position GameSession::GenerateStartPosition() {
    if (randomize_spawn_points_) {
        return GenerateRandomRoadPosition();
    }
    const auto& roads = map_.GetRoads();
    if (roads.empty()) {
        return {0.0, 0.0};
    }
    const auto start = roads.front().GetStart();
    return {static_cast<double>(start.x), static_cast<double>(start.y)};
}

void GameSession::MoveDog(Dog& dog, double dt_seconds) {
    const Speed speed = dog.GetSpeed();
    if (speed.vx == 0.0 && speed.vy == 0.0) {
        return;
    }

    const Position current = dog.GetPosition();
    Position target{
        current.x + speed.vx * dt_seconds,
        current.y + speed.vy * dt_seconds
    };

    const auto& roads = map_.GetRoads();
    Position best_pos = current;
    bool hit_wall = true;

    for (const auto& road : roads) {
        if (!IsPointOnRoad(road, current)) {
            continue;
        }

        if (IsPointOnRoad(road, target)) {
            best_pos = target;
            hit_wall = false;
            break;
        }

        const auto start = road.GetStart();
        const auto end = road.GetEnd();
        const double min_x = std::min(static_cast<double>(start.x), static_cast<double>(end.x));
        const double max_x = std::max(static_cast<double>(start.x), static_cast<double>(end.x));
        const double min_y = std::min(static_cast<double>(start.y), static_cast<double>(end.y));
        const double max_y = std::max(static_cast<double>(start.y), static_cast<double>(end.y));

        Position clamped{
            std::clamp(target.x, min_x - ROAD_HALF_WIDTH, max_x + ROAD_HALF_WIDTH),
            std::clamp(target.y, min_y - ROAD_HALF_WIDTH, max_y + ROAD_HALF_WIDTH)
        };

        const double best_dist = std::hypot(best_pos.x - current.x, best_pos.y - current.y);
        const double cand_dist = std::hypot(clamped.x - current.x, clamped.y - current.y);
        if (cand_dist > best_dist) {
            best_pos = clamped;
        }
    }

    dog.SetPosition(best_pos);
    if (hit_wall) {
        dog.SetSpeed({0.0, 0.0});
    }
}
std::vector<std::shared_ptr<Dog>> GameSession::Tick(std::chrono::milliseconds delta) {
    std::vector<collision_detector::Gatherer> gatherers;
    gatherers.reserve(dogs_.size());

    const double dt_seconds = std::chrono::duration<double>(delta).count();

    for (auto& dog : dogs_) {
        dog->AddPlayTime(delta);

        const Speed speed_before = dog->GetSpeed();
        const Position start_pos = dog->GetPosition();

        MoveDog(*dog, dt_seconds);

        const Position end_pos = dog->GetPosition();
        const Speed speed_after = dog->GetSpeed();
		
		/*
        if (speed_before.vx == 0.0 && speed_before.vy == 0.0) {
            dog->AddIdleTime(delta);
        } else if (speed_after.vx == 0.0 && speed_after.vy == 0.0) {
            const double dist = std::hypot(end_pos.x - start_pos.x, end_pos.y - start_pos.y);
            const double speed_val = std::hypot(speed_before.vx, speed_before.vy);
            const double move_time_sec = (speed_val > 0.0) ? (dist / speed_val) : 0.0;
            const auto move_time_ms = std::min(
                delta,
                std::chrono::milliseconds{static_cast<std::int64_t>(std::llround(move_time_sec * 1000.0))}
            );
            dog->AddIdleTime(delta - move_time_ms);
        }
		*/
		
		if (speed_before.vx == 0.0 && speed_before.vy == 0.0) {
            dog->AddIdleTime(delta);
        } else {
            dog->ResetIdleTime();
        }

        gatherers.push_back(collision_detector::Gatherer{
            .start_pos = {start_pos.x, start_pos.y},
            .end_pos = {end_pos.x, end_pos.y},
            .width = DOG_WIDTH / 2.0
        });
    }

    HandleCollisions(gatherers);
    SpawnLoot(delta);

    std::vector<std::shared_ptr<Dog>> retired_dogs;
    std::erase_if(dogs_, [this, &retired_dogs](const auto& dog) {
        if (dog->GetIdleTime() >= dog_retirement_time_) {
            retired_dogs.push_back(dog);
            return true;
        }
        return false;
    });

    return retired_dogs;
}

void GameSession::HandleCollisions(const std::vector<collision_detector::Gatherer>& gatherers) {
    const auto& offices = map_.GetOffices();
    GameItemGathererProvider provider(lost_objects_, offices, gatherers);
    const auto events = collision_detector::FindGatherEvents(provider);

    std::unordered_set<std::size_t> collected_indices;
    const std::size_t bag_capacity = map_.GetBagCapacity();

    for (const auto& event : events) {
        Dog& dog = *dogs_[event.gatherer_id];

        if (event.item_id < lost_objects_.size()) {
            if (collected_indices.contains(event.item_id) || dog.IsBagFull(bag_capacity)) {
                continue;
            }
            dog.AddToBag(lost_objects_[event.item_id]);
            collected_indices.insert(event.item_id);
        } else {
            int earned_points = 0;
            for (const auto& item : dog.GetBag()) {
                earned_points += map_.GetLootValue(item.type);
            }
            dog.AddScore(earned_points);
            dog.ClearBag();
        }
    }

    if (!collected_indices.empty()) {
        LostObjects remaining_objects;
        remaining_objects.reserve(lost_objects_.size() - collected_indices.size());
        for (std::size_t i = 0; i < lost_objects_.size(); ++i) {
            if (!collected_indices.contains(i)) {
                remaining_objects.push_back(std::move(lost_objects_[i]));
            }
        }
        lost_objects_ = std::move(remaining_objects);
    }
}

void GameSession::SpawnLoot(std::chrono::milliseconds delta) {
    if (map_.GetRoads().empty()) {
        return;
    }

    const unsigned generated_count = loot_generator_.Generate(
        delta,
        static_cast<unsigned>(lost_objects_.size()),
        static_cast<unsigned>(dogs_.size())
    );

    if (generated_count == 0) {
        return;
    }

    const std::size_t loot_types_count = map_.GetLootTypesCount();
    std::uniform_int_distribution<std::size_t> type_dist(
        0, loot_types_count > 0 ? loot_types_count - 1 : 0
    );

    for (unsigned i = 0; i < generated_count; ++i) {
        LostObject obj;
        obj.id = LostObject::Id{next_lost_object_id_++};
        obj.type = type_dist(gen_);
        obj.pos = GenerateRandomRoadPosition();
        lost_objects_.push_back(std::move(obj));
    }
}

void Game::AddMap(Map map) {
    const std::size_t index = maps_.size();
    if (auto [it, inserted] = map_id_to_index_.emplace(map.GetId(), index); !inserted) {
        throw std::invalid_argument("Map with id "s + *map.GetId() + " already exists");
    } else {
        try {
            maps_.emplace_back(std::move(map));
        } catch (...) {
            map_id_to_index_.erase(it);
            throw;
        }
    }
}

const Map* Game::FindMap(const Map::Id& id) const noexcept {
    if (auto it = map_id_to_index_.find(id); it != map_id_to_index_.end()) {
        return &maps_.at(it->second);
    }
    return nullptr;
}

std::shared_ptr<GameSession> Game::FindOrCreateSession(const Map::Id& id) {
    if (auto it = sessions_.find(id); it != sessions_.end()) {
        return it->second;
    }

    const Map* map = FindMap(id);
    if (!map) {
        return nullptr;
    }

    auto session = std::make_shared<GameSession>(
        *map,
        loot_gen::LootGenerator{loot_gen_period_, loot_gen_probability_},
        randomize_spawn_points_,
        dog_retirement_time_
    );
    sessions_.emplace(id, session);
    return session;
}

std::vector<std::shared_ptr<Dog>> Game::Tick(std::chrono::milliseconds delta) {
    std::vector<std::shared_ptr<Dog>> all_retired;
    for (auto& [_, session] : sessions_) {
        auto retired = session->Tick(delta);
        all_retired.insert(all_retired.end(),
                           std::make_move_iterator(retired.begin()),
                           std::make_move_iterator(retired.end()));
    }
    return all_retired;
}

}  // namespace model
