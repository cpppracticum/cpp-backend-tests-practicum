#pragma once
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "extra_data.h"
#include "model.h"
#include "players.h"
#include "postgres.h"

namespace app {

enum class ApplicationErrorReason {
    InvalidName,
    UnknownMap,
    UnknownToken,
    InvalidArgument
};

class ApplicationError : public std::runtime_error {
public:
    ApplicationError(ApplicationErrorReason reason, const std::string& message)
        : std::runtime_error(message)
        , reason_(reason) {
    }

    ApplicationErrorReason GetReason() const noexcept {
        return reason_;
    }

private:
    ApplicationErrorReason reason_;
};

class Application {
public:
    Application(model::Game& game,
                const extra_data::LootTypesStorage& loot_types,
                postgres::PlayerRepository& player_repo) noexcept
        : game_(game)
        , loot_types_(loot_types)
        , player_repo_(player_repo) {
    }

    void ConfigureStatePersistence(std::optional<std::filesystem::path> state_file,
                                   std::optional<std::chrono::milliseconds> save_period) {
        state_file_ = std::move(state_file);
        if (state_file_) {
            save_period_ = save_period;
        }
    }

    void LoadStateIfExists();
    void SaveState() const;

    const model::Game::Maps& GetMaps() const noexcept {
        return game_.GetMaps();
    }

    const model::Map* FindMap(const model::Map::Id& id) const noexcept {
        return game_.FindMap(id);
    }

    const boost::json::array* GetLootTypes(const model::Map::Id& id) const noexcept {
        return loot_types_.GetLootTypes(id);
    }

    std::vector<postgres::PlayerRecord> GetRecords(size_t start, size_t max_items) const {
        return player_repo_.GetRecords(start, max_items);
    }

    Players::JoinResult JoinGame(std::string user_name, std::string map_id);

    std::shared_ptr<Player> GetPlayerByToken(const Token& token) const;

    std::vector<std::shared_ptr<Player>> GetPlayersInSession(
        const std::shared_ptr<model::GameSession>& session) const;

    void MovePlayer(const std::shared_ptr<Player>& player, std::string_view move_cmd);

    void Tick(std::chrono::milliseconds delta);

private:
    model::Game& game_;
    const extra_data::LootTypesStorage& loot_types_;
    postgres::PlayerRepository& player_repo_;
    Players players_;

    std::optional<std::filesystem::path> state_file_;
    std::optional<std::chrono::milliseconds> save_period_;
    std::chrono::milliseconds time_since_last_save_{0};
};

}  // namespace app
