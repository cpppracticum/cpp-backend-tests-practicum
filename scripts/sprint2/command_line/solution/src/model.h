#pragma once
#include <chrono>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "tagged.h"

namespace model {

using Dimension = int;
using Coord = Dimension;

struct Point {
    Coord x, y;
};

struct Size {
    Dimension width, height;
};

struct Rectangle {
    Point position;
    Size size;
};

struct Offset {
    Dimension dx, dy;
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

    struct RoadBounds {
        double min_x;
        double max_x;
        double min_y;
        double max_y;
    };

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

    void AddRoad(const Road& road);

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

    std::vector<RoadBounds> FindRoadsContaining(Position pos) const;

private:
    using OfficeIdToIndex = std::unordered_map<Office::Id, size_t, util::TaggedHasher<Office::Id>>;

    Id id_;
    std::string name_;
    Roads roads_;
    Buildings buildings_;

    OfficeIdToIndex warehouse_id_to_index_;
    Offices offices_;
    double dog_speed_ = 1.0;

    std::unordered_map<Coord, std::vector<RoadBounds>> horizontal_roads_;
    std::unordered_map<Coord, std::vector<RoadBounds>> vertical_roads_;
};

class Dog {
public:
    using Id = util::Tagged<std::uint64_t, Dog>;

    Dog(Id id, std::string name, Position pos) noexcept
        : id_{std::move(id)}
        , name_{std::move(name)}
        , pos_{pos} {
    }

    const Id& GetId() const noexcept {
        return id_;
    }

    const std::string& GetName() const noexcept {
        return name_;
    }

    const Position& GetPosition() const noexcept {
        return pos_;
    }

    const Speed& GetSpeed() const noexcept {
        return speed_;
    }

    Direction GetDirection() const noexcept {
        return dir_;
    }

    void SetPosition(Position pos) noexcept {
        pos_ = pos;
    }

    void SetSpeed(Speed speed) noexcept {
        speed_ = speed;
    }

    void SetDirection(Direction dir) noexcept {
        dir_ = dir;
    }

private:
    Id id_;
    std::string name_;
    Position pos_;
    Speed speed_{0.0, 0.0};
    Direction dir_ = Direction::NORTH;
};

class GameSession {
public:
    using Dogs = std::vector<std::shared_ptr<Dog>>;

    explicit GameSession(const Map& map, bool randomize_spawn_points = false)
        : map_{map}
        , randomize_spawn_points_{randomize_spawn_points}
        , gen_{std::random_device{}()} {
    }

    std::shared_ptr<Dog> AddDog(std::string name);

    const Map& GetMap() const noexcept {
        return map_;
    }

    const Dogs& GetDogs() const noexcept {
        return dogs_;
    }

    void Tick(std::chrono::milliseconds delta);

private:
    Position GenerateStartPosition();
    void MoveDog(Dog& dog, double dt);

    const Map& map_;
    bool randomize_spawn_points_ = false;
    Dogs dogs_;
    std::uint64_t next_dog_id_ = 0;
    std::mt19937_64 gen_;
};

class Game {
public:
    using Maps = std::vector<Map>;

    void AddMap(Map map);

    const Maps& GetMaps() const noexcept {
        return maps_;
    }

    const Map* FindMap(const Map::Id& id) const noexcept {
        if (auto it = map_id_to_index_.find(id); it != map_id_to_index_.end()) {
            return &maps_.at(it->second);
        }
        return nullptr;
    }

    std::shared_ptr<GameSession> FindOrCreateSession(const Map::Id& map_id);

    void SetDefaultDogSpeed(double speed) noexcept {
        default_dog_speed_ = speed;
    }

    double GetDefaultDogSpeed() const noexcept {
        return default_dog_speed_;
    }

    void SetRandomizeSpawnPoints(bool randomize) noexcept {
        randomize_spawn_points_ = randomize;
    }

    void Tick(std::chrono::milliseconds delta);

private:
    using MapIdHasher = util::TaggedHasher<Map::Id>;
    using MapIdToIndex = std::unordered_map<Map::Id, size_t, MapIdHasher>;

    std::vector<Map> maps_;
    MapIdToIndex map_id_to_index_;
    std::unordered_map<Map::Id, std::shared_ptr<GameSession>, MapIdHasher> sessions_;
    double default_dog_speed_ = 1.0;
    bool randomize_spawn_points_ = false;
};

}  // namespace model
