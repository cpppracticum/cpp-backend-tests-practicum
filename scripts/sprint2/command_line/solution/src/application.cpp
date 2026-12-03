#include "application.h"

namespace app {

Players::JoinResult Application::JoinGame(std::string user_name, std::string map_id) {
    if (user_name.empty()) {
        throw ApplicationError(ApplicationErrorReason::InvalidName, "Invalid name");
    }

    auto session = game_.FindOrCreateSession(model::Map::Id{std::move(map_id)});
    if (!session) {
        throw ApplicationError(ApplicationErrorReason::UnknownMap, "Map not found");
    }

    auto dog = session->AddDog(std::move(user_name));
    return players_.Add(std::move(dog), std::move(session));
}

std::shared_ptr<Player> Application::GetPlayerByToken(const Token& token) const {
    auto player = players_.FindByToken(token);
    if (!player) {
        throw ApplicationError(ApplicationErrorReason::UnknownToken, "Player token has not been found");
    }
    return player;
}

std::vector<std::shared_ptr<Player>> Application::GetPlayersInSession(
    const std::shared_ptr<model::GameSession>& session) const {
    return players_.GetPlayersInSession(session);
}

void Application::MovePlayer(const std::shared_ptr<Player>& player, std::string_view move_cmd) {
    auto dog = player->GetDog();
    double speed = player->GetSession()->GetMap().GetDogSpeed();

    if (move_cmd == "L") {
        dog->SetDirection(model::Direction::WEST);
        dog->SetSpeed({-speed, 0.0});
    } else if (move_cmd == "R") {
        dog->SetDirection(model::Direction::EAST);
        dog->SetSpeed({speed, 0.0});
    } else if (move_cmd == "U") {
        dog->SetDirection(model::Direction::NORTH);
        dog->SetSpeed({0.0, -speed});
    } else if (move_cmd == "D") {
        dog->SetDirection(model::Direction::SOUTH);
        dog->SetSpeed({0.0, speed});
    } else if (move_cmd == "") {
        dog->SetSpeed({0.0, 0.0});
    } else {
        throw ApplicationError(ApplicationErrorReason::InvalidArgument, "Failed to parse action");
    }
}

void Application::Tick(std::chrono::milliseconds delta) {
    game_.Tick(delta);
}

}  // namespace app
