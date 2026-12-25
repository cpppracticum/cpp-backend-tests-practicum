#pragma once

#include <chrono>
#include <deque>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "collision_detector.h"
#include "geom.h"
#include "loot_generator.h"
#include "tagged.h"

namespace model {

using Dimension = int;
using Coord = Dimension;

struct Point {
    Coord x = 0;
    Coord y = 0;
};

struct Size {
    Dimension width = 0;
    Dimension height = 0;
};

struct Rectangle {
    Point position;
    Size size;
};

struct Offset {
    Dimension dx = 0;
    Dimension dy = 0;
};

struct Position {
    double x = 0.0;
    double y = 0.0;
};

struct Speed {
    double vx = 0.0;
    double vy = 0.0;
};

enum class Direction {
    NORTH,
    SOUTH,
    WEST,
    EAST
};

struct LootGeneratorConfig {
    std::chrono::milliseconds period{0};
    double probability = 0.0;
};

struct LostObject {
    using Id = util::Tagged<std::size_t, LostObject>;
    Id id{0};
    std::size_t type = 0;
    Position pos{0.0, 0.0};
};

class Road {
    struct HorizontalTag {
        explicit HorizontalTag() = default;
    };

    struct VerticalTag {
        explicit VerticalTag() = default;
    };

public:
    constexpr static HorizontalTag HORIZONTAL{};
    constexpr static VerticalTag VERTICAL{};

    Road(HorizontalTag, Point start, Coord end_x) noexcept
        : start_{start}
        , end_{end_x, start.y} {
    }

    Road(VerticalTag, Point start, Coord end_y) noexcept
        : start_{start}
        , end_{start.x, end_y} {
    }

    bool IsHorizontal() const noexcept {
        return start_.y == end_.y;
    }

    bool IsVertical() const noexcept {
        return start_.x == end_.x;
    }

    Point GetStart() const noexcept {
        return start_;
    }

    Point GetEnd() const noexcept {
        return end_;
    }

private:
    Point start_;
    Point end_;
};

class Building {
public:
    explicit Building(Rectangle bounds) noexcept
        : bounds_{bounds} {
    }

    const Rectangle& GetBounds() const noexcept {
        return bounds_;
    }

private:
    Rectangle bounds_;
};

class Office {
public:
    using Id = util::Tagged<std::string, Office>;

    Office(Id id, Point position, Offset offset) noexcept
        : id_{std::move(id)}
        , position_{position}
        , offset_{offset} {
    }

    const Id& GetId() const noexcept {
        return id_;
    }

    Point GetPosition() const noexcept {
        return position_;
    }

    Offset GetOffset() const noexcept {
        return offset_;
    }

private:
    Id id_;
    Point position_;
    Offset offset_;
};

class Map {
public:
    using Id = util::Tagged<std::string, Map>;
    using Roads = std::vector<Road>;
    using Buildings = std::vector<Building>;
    using Offices = std::vector<Office>;

    Map(Id id, std::string name) noexcept
        : id_(std::move(id))
        , name_(std::move(name)) {
    }

    const Id& GetId() const noexcept {
        return id_;
    }

    const std::string& GetName() const noexcept {
        return name_;
    }

    const Buildings& GetBuildings() const noexcept {
        return buildings_;
    }

    const Roads& GetRoads() const noexcept {
        return roads_;
    }

    const Offices& GetOffices() const noexcept {
        return offices_;
    }

    void AddRoad(const Road& road) {
        roads_.emplace_back(road);
    }

    void AddBuilding(const Building& building) {
        buildings_.emplace_back(building);
    }

    void AddOffice(Office office);

    void SetDogSpeed(double speed) noexcept {
        dog_speed_ = speed;
    }

    double GetDogSpeed() const noexcept {
        return dog_speed_;
    }

    void SetBagCapacity(std::size_t capacity) noexcept {
        bag_capacity_ = capacity;
    }

    std::size_t GetBagCapacity() const noexcept {
        return bag_capacity_;
    }

    void SetLootValues(std::vector<int> values) noexcept {
        loot_values_ = std::move(values);
    }

    std::size_t GetLootTypesCount() const noexcept {
        return loot_values_.size();
    }

    int GetLootValue(std::size_t type) const noexcept {
        return type < loot_values_.size() ? loot_values_[type] : 0;
    }

private:
    using OfficeIdToIndex = std::unordered_map<Office::Id, std::size_t, util::TaggedHasher<Office::Id>>;

    Id id_;
    std::string name_;
    Roads roads_;
    Buildings buildings_;
    Offices offices_;
    OfficeIdToIndex warehouse_id_to_index_;

    double dog_speed_ = 1.0;
    std::size_t bag_capacity_ = 3;
    std::vector<int> loot_values_;
};

class Dog {
public:
    using Id = util::Tagged<std::uint32_t, Dog>;
    using Bag = std::vector<LostObject>;

    Dog(Id id, std::string name, Position pos)
        : id_(id)
        , name_(std::move(name))
        , pos_(pos) {
    }

    const Id& GetId() const noexcept {
        return id_;
    }

    const std::string& GetName() const noexcept {
        return name_;
    }

    Position GetPosition() const noexcept {
        return pos_;
    }

    void SetPosition(Position pos) noexcept {
        pos_ = pos;
    }

    Speed GetSpeed() const noexcept {
        return speed_;
    }

    void SetSpeed(Speed speed) noexcept {
        speed_ = speed;
        if (speed_.vx != 0.0 || speed_.vy != 0.0) {
            idle_time_ = std::chrono::milliseconds{0};
        }
    }

    Direction GetDirection() const noexcept {
        return dir_;
    }

    void SetDirection(Direction dir) noexcept {
        dir_ = dir;
    }

    const Bag& GetBag() const noexcept {
        return bag_;
    }

    bool IsBagFull(std::size_t max_capacity) const noexcept {
        return bag_.size() >= max_capacity;
    }

    void AddToBag(LostObject item) {
        bag_.push_back(std::move(item));
    }

    void ClearBag() noexcept {
        bag_.clear();
    }

    int GetScore() const noexcept {
        return score_;
    }

    void AddScore(int points) noexcept {
        score_ += points;
    }

    std::chrono::milliseconds GetPlayTime() const noexcept {
        return play_time_;
    }

    std::chrono::milliseconds GetIdleTime() const noexcept {
        return idle_time_;
    }

    void SetPlayTime(std::chrono::milliseconds time) noexcept {
        play_time_ = time;
    }

    void SetIdleTime(std::chrono::milliseconds time) noexcept {
        idle_time_ = time;
    }

    void AddPlayTime(std::chrono::milliseconds delta) noexcept {
        play_time_ += delta;
    }

    void AddIdleTime(std::chrono::milliseconds delta) noexcept {
        idle_time_ += delta;
    }

    void ResetIdleTime() noexcept {
        idle_time_ = std::chrono::milliseconds{0};
    }

private:
    std::chrono::milliseconds play_time_{0};
    std::chrono::milliseconds idle_time_{0};
    Id id_;
    std::string name_;
    Position pos_{0.0, 0.0};
    Speed speed_{0.0, 0.0};
    Direction dir_ = Direction::NORTH;
    Bag bag_;
    int score_ = 0;
};

class GameSession {
public:
    using Dogs = std::deque<std::shared_ptr<Dog>>;
    using LostObjects = std::vector<LostObject>;

    GameSession(const Map& map, loot_gen::LootGenerator loot_gen,
                bool randomize_spawn = false,
                std::chrono::milliseconds dog_retirement_time = std::chrono::milliseconds{60000})
        : map_(map)
        , loot_generator_(std::move(loot_gen))
        , randomize_spawn_points_(randomize_spawn)
        , dog_retirement_time_(dog_retirement_time) {
    }

    std::shared_ptr<Dog> AddDog(std::string name);
    const Dogs& GetDogs() const noexcept {
        return dogs_;
    }

    const LostObjects& GetLostObjects() const noexcept {
        return lost_objects_;
    }

    const Map& GetMap() const noexcept {
        return map_;
    }

    std::uint32_t GetNextDogId() const noexcept {
        return next_dog_id_;
    }

    void SetNextDogId(std::uint32_t id) noexcept {
        next_dog_id_ = id;
    }

    std::size_t GetNextLostObjectId() const noexcept {
        return next_lost_object_id_;
    }

    void SetNextLostObjectId(std::size_t id) noexcept {
        next_lost_object_id_ = id;
    }

    std::shared_ptr<Dog> RestoreDog(Dog::Id id, std::string name, Position pos,
                                    Speed speed, Direction dir, Dog::Bag bag, int score,
                                    std::chrono::milliseconds play_time = std::chrono::milliseconds{0},
                                    std::chrono::milliseconds idle_time = std::chrono::milliseconds{0}) {
        auto dog = std::make_shared<Dog>(id, std::move(name), pos);
        dog->SetSpeed(speed);
        dog->SetDirection(dir);
        for (auto& item : bag) {
            dog->AddToBag(std::move(item));
        }
        dog->AddScore(score);
        dog->SetPlayTime(play_time);
        dog->SetIdleTime(idle_time);
        dogs_.push_back(dog);
        return dog;
    }

    void RestoreLostObject(LostObject obj) {
        lost_objects_.push_back(std::move(obj));
    }

    std::vector<std::shared_ptr<Dog>> Tick(std::chrono::milliseconds delta);

private:
    Position GenerateRandomRoadPosition();
    Position GenerateStartPosition();
    void MoveDog(Dog& dog, double dt_seconds);
    void HandleCollisions(const std::vector<collision_detector::Gatherer>& gatherers);
    void SpawnLoot(std::chrono::milliseconds delta);

    const Map& map_;
    loot_gen::LootGenerator loot_generator_;
    bool randomize_spawn_points_ = false;
    std::chrono::milliseconds dog_retirement_time_{60000};
    Dogs dogs_;
    LostObjects lost_objects_;
    std::uint32_t next_dog_id_ = 0;
    std::size_t next_lost_object_id_ = 0;
    std::mt19937 gen_{std::random_device{}()};
};

class Game {
public:
    using Maps = std::vector<Map>;
    using MapIdHasher = util::TaggedHasher<Map::Id>;
    using SessionsMap = std::unordered_map<Map::Id, std::shared_ptr<GameSession>, MapIdHasher>;

    void AddMap(Map map);

    const Maps& GetMaps() const noexcept {
        return maps_;
    }

    const Map* FindMap(const Map::Id& id) const noexcept;

    void SetDefaultDogSpeed(double speed) noexcept {
        default_dog_speed_ = speed;
    }

    double GetDefaultDogSpeed() const noexcept {
        return default_dog_speed_;
    }

    void SetDefaultBagCapacity(std::size_t capacity) noexcept {
        default_bag_capacity_ = capacity;
    }

    std::size_t GetDefaultBagCapacity() const noexcept {
        return default_bag_capacity_;
    }

    void SetLootGeneratorConfig(LootGeneratorConfig cfg) noexcept {
        loot_gen_period_ = cfg.period;
        loot_gen_probability_ = cfg.probability;
    }

    void SetLootGeneratorConfig(double period, double probability) noexcept {
        loot_gen_period_ = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::duration<double>(period)
        );
        loot_gen_probability_ = probability;
    }

    void SetRandomizeSpawnPoints(bool randomize) noexcept {
        randomize_spawn_points_ = randomize;
    }

    std::shared_ptr<GameSession> FindOrCreateSession(const Map::Id& id);
    std::shared_ptr<GameSession> FindSession(const Map::Id& id) {
        return FindOrCreateSession(id);
    }

    const SessionsMap& GetSessions() const noexcept {
        return sessions_;
    }

    std::vector<std::shared_ptr<Dog>> Tick(std::chrono::milliseconds delta);

    void SetDogRetirementTime(std::chrono::milliseconds time) noexcept {
        dog_retirement_time_ = time;
    }

    std::chrono::milliseconds GetDogRetirementTime() const noexcept {
        return dog_retirement_time_;
    }

private:
    std::chrono::milliseconds dog_retirement_time_{60000};

    using MapIdToIndex = std::unordered_map<Map::Id, std::size_t, MapIdHasher>;

    Maps maps_;
    MapIdToIndex map_id_to_index_;

    SessionsMap sessions_;

    double default_dog_speed_ = 1.0;

    std::size_t default_bag_capacity_ = 3;
    std::chrono::milliseconds loot_gen_period_{1000};

    double loot_gen_probability_ = 0.0;
    bool randomize_spawn_points_ = false;
};

}  // namespace model
