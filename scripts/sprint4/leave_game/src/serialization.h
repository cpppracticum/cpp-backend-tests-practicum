#pragma once

#include <boost/serialization/serialization.hpp>
#include <boost/serialization/string.hpp>
#include <boost/serialization/vector.hpp>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "model.h"
#include "players.h"

namespace serialization {

struct LostObjectRepr {
    std::size_t id = 0;
    std::size_t type = 0;
    double x = 0.0;
    double y = 0.0;

    template <typename Archive>
    void serialize(Archive& ar, [[maybe_unused]] const unsigned int version) {
        ar& id;
        ar& type;
        ar& x;
        ar& y;
    }
};

struct DogRepr {
    std::uint32_t id = 0;
    std::string name;
    double x = 0.0;
    double y = 0.0;
    double vx = 0.0;
    double vy = 0.0;
    int dir = 0;
    int score = 0;
    std::int64_t play_time_ms = 0;
    std::int64_t idle_time_ms = 0;
    std::vector<LostObjectRepr> bag;

    DogRepr() = default;
    explicit DogRepr(const model::Dog& dog);
    void RestoreTo(model::GameSession& session) const;

    template <typename Archive>
    void serialize(Archive& ar, [[maybe_unused]] const unsigned int version) {
        ar& id;
        ar& name;
        ar& x;
        ar& y;
        ar& vx;
        ar& vy;
        ar& dir;
        ar& score;
        ar& play_time_ms;
        ar& idle_time_ms;
        ar& bag;
    }
};

struct SessionRepr {
    std::string map_id;
    std::uint32_t next_dog_id = 0;
    std::size_t next_lost_object_id = 0;
    std::vector<DogRepr> dogs;
    std::vector<LostObjectRepr> lost_objects;

    template <typename Archive>
    void serialize(Archive& ar, [[maybe_unused]] const unsigned int version) {
        ar& map_id;
        ar& next_dog_id;
        ar& next_lost_object_id;
        ar& dogs;
        ar& lost_objects;
    }
};

struct PlayerRepr {
    std::uint64_t player_id = 0;
    std::string token;
    std::string map_id;
    std::uint32_t dog_id = 0;

    template <typename Archive>
    void serialize(Archive& ar, [[maybe_unused]] const unsigned int version) {
        ar& player_id;
        ar& token;
        ar& map_id;
        ar& dog_id;
    }
};

struct GameStateRepr {
    std::uint64_t next_player_id = 0;
    std::vector<SessionRepr> sessions;
    std::vector<PlayerRepr> players;

    template <typename Archive>
    void serialize(Archive& ar, [[maybe_unused]] const unsigned int version) {
        ar& next_player_id;
        ar& sessions;
        ar& players;
    }
};

void SaveState(const model::Game& game, const app::Players& players, const std::filesystem::path& path);
void LoadState(model::Game& game, app::Players& players, const std::filesystem::path& path);

}  // namespace serialization
