#pragma once
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "model.h"
#include "players.h"

namespace app {

enum class ApplicationErrorReason {
    InvalidName,
    MapNotFound,
    UnknownToken,
    InvalidArgument
};

struct ApplicationError {
    ApplicationErrorReason reason;
    std::string message;
};

class Application {
public:
    explicit Application(model::Game& game)
        : game_{game} {
    }

    const model::Game::Maps& ListMaps() const noexcept {
        return game_.GetMaps();
    }

    const model::Map* FindMap(const model::Map::Id& id) const noexcept {
        return game_.FindMap(id);
    }

    JoinResult JoinGame(std::string user_name, std::string map_id);

    std::shared_ptr<Player> FindPlayerByToken(const Token& token) const {
        return players_.FindByToken(token);
    }

    std::vector<std::shared_ptr<Player>> GetPlayersInSession(const std::shared_ptr<Player>& player) const {
        return players_.GetPlayersInSession(player->GetSession());
    }

    void MovePlayer(const std::shared_ptr<Player>& player, std::string_view move_cmd);

private:
    model::Game& game_;
    Players players_;
};

}  // namespace app
