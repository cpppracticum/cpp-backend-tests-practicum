#pragma once
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "model.h"
#include "players.h"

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
    explicit Application(model::Game& game) noexcept
        : game_(game) {
    }

    const model::Game::Maps& GetMaps() const noexcept {
        return game_.GetMaps();
    }

    const model::Map* FindMap(const model::Map::Id& id) const noexcept {
        return game_.FindMap(id);
    }

    Players::JoinResult JoinGame(std::string user_name, std::string map_id);

    std::shared_ptr<Player> GetPlayerByToken(const Token& token) const;

    std::vector<std::shared_ptr<Player>> GetPlayersInSession(
        const std::shared_ptr<model::GameSession>& session) const;

    void MovePlayer(const std::shared_ptr<Player>& player, std::string_view move_cmd);

    void Tick(std::chrono::milliseconds delta);

private:
    model::Game& game_;
    Players players_;
};

}  // namespace app
