#include "serialization.h"

#include <boost/archive/text_iarchive.hpp>
#include <boost/archive/text_oarchive.hpp>
#include <chrono>
#include <fstream>
#include <stdexcept>
#include <unordered_map>

namespace serialization {

DogRepr::DogRepr(const model::Dog& dog)
    : id(*dog.GetId())
    , name(dog.GetName())
    , x(dog.GetPosition().x)
    , y(dog.GetPosition().y)
    , vx(dog.GetSpeed().vx)
    , vy(dog.GetSpeed().vy)
    , dir(static_cast<int>(dog.GetDirection()))
    , score(dog.GetScore())
    , play_time_ms(dog.GetPlayTime().count())
    , idle_time_ms(dog.GetIdleTime().count()) {
    for (const auto& item : dog.GetBag()) {
        bag.push_back(LostObjectRepr{*item.id, item.type, item.pos.x, item.pos.y});
    }
}

void DogRepr::RestoreTo(model::GameSession& session) const {
    model::Dog::Bag restored_bag;
    restored_bag.reserve(bag.size());
    for (const auto& item : bag) {
        restored_bag.push_back(model::LostObject{
            model::LostObject::Id{item.id},
            item.type,
            {item.x, item.y}
        });
    }

    session.RestoreDog(
        model::Dog::Id{id},
        name,
        {x, y},
        {vx, vy},
        static_cast<model::Direction>(dir),
        std::move(restored_bag),
        score,
        std::chrono::milliseconds{play_time_ms},
        std::chrono::milliseconds{idle_time_ms}
    );
}

void SaveState(const model::Game& game, const app::Players& players, const std::filesystem::path& path) {
    GameStateRepr state;
    state.next_player_id = players.GetNextPlayerId();

    for (const auto& [map_id, session] : game.GetSessions()) {
        SessionRepr s_repr;
        s_repr.map_id = *map_id;
        s_repr.next_dog_id = session->GetNextDogId();
        s_repr.next_lost_object_id = session->GetNextLostObjectId();

        for (const auto& dog : session->GetDogs()) {
            s_repr.dogs.emplace_back(*dog);
        }
        for (const auto& obj : session->GetLostObjects()) {
            s_repr.lost_objects.push_back(LostObjectRepr{
                *obj.id, obj.type, obj.pos.x, obj.pos.y
            });
        }
        state.sessions.push_back(std::move(s_repr));
    }

    for (const auto& [token, player] : players.GetTokenToPlayerMap()) {
        state.players.push_back(PlayerRepr{
            *player->GetId(),
            *token,
            *player->GetSession()->GetMap().GetId(),
            *player->GetDog()->GetId()
        });
    }

    std::filesystem::path tmp_path = path;
    tmp_path += ".tmp";

    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path());
    }

    {
        std::ofstream ofs(tmp_path);
        if (!ofs.is_open()) {
            throw std::runtime_error("Failed to open temp state file for writing");
        }
        boost::archive::text_oarchive oa(ofs);
        oa << state;
        if (ofs.fail()) {
            throw std::runtime_error("Failed to serialize state to temp file");
        }
    }

    std::filesystem::rename(tmp_path, path);
}

void LoadState(model::Game& game, app::Players& players, const std::filesystem::path& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        throw std::runtime_error("Failed to open state file for reading");
    }

    GameStateRepr state;
    boost::archive::text_iarchive ia(ifs);
    ia >> state;

    players.SetNextPlayerId(state.next_player_id);

    std::unordered_map<std::string, std::unordered_map<std::uint32_t, std::shared_ptr<model::Dog>>> dogs_by_map_and_id;

    for (const auto& s_repr : state.sessions) {
        auto session = game.FindOrCreateSession(model::Map::Id{s_repr.map_id});
        if (!session) {
            throw std::runtime_error("Unknown map id in state file: " + s_repr.map_id);
        }

        for (const auto& d_repr : s_repr.dogs) {
            d_repr.RestoreTo(*session);
        }
        for (const auto& dog : session->GetDogs()) {
            dogs_by_map_and_id[s_repr.map_id][*dog->GetId()] = dog;
        }

        for (const auto& obj_repr : s_repr.lost_objects) {
            session->RestoreLostObject(model::LostObject{
                model::LostObject::Id{obj_repr.id},
                obj_repr.type,
                {obj_repr.x, obj_repr.y}
            });
        }

        session->SetNextDogId(s_repr.next_dog_id);
        session->SetNextLostObjectId(s_repr.next_lost_object_id);
    }

    for (const auto& p_repr : state.players) {
        auto session = game.FindOrCreateSession(model::Map::Id{p_repr.map_id});
        if (!session) {
            throw std::runtime_error("Unknown map id for player in state file: " + p_repr.map_id);
        }

        auto map_it = dogs_by_map_and_id.find(p_repr.map_id);
        if (map_it == dogs_by_map_and_id.end()) {
            throw std::runtime_error("No dogs restored for map: " + p_repr.map_id);
        }
        auto dog_it = map_it->second.find(p_repr.dog_id);
        if (dog_it == map_it->second.end()) {
            throw std::runtime_error("Dog id not found in restored session");
        }

        players.RestorePlayer(
            app::Player::Id{p_repr.player_id},
            app::Token{p_repr.token},
            dog_it->second,
            session
        );
    }
}

}  // namespace serialization
