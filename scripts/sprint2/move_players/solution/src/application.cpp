#include "application.h"

namespace app {

JoinResult Application::JoinGame(std::string user_name, std::string map_id) {
    if (user_name.empty()) {
        throw ApplicationError{ApplicationErrorReason::InvalidName, "Invalid name"};
    }

    auto session = game_.FindOrCreateSession(model::Map::Id{std::move(map_id)});
    if (!session) {
        throw ApplicationError{ApplicationErrorReason::MapNotFound, "Map not found"};
    }

    auto dog = session->AddDog(std::move(user_name));
    return players_.Add(std::move(dog), std::move(session));
}

void Application::MovePlayer(const std::shared_ptr<Player>& player, std::string_view move_cmd) {
    if (!player) {
        throw ApplicationError{ApplicationErrorReason::UnknownToken, "Player token has not been found"};
    }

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
    } else if (move_cmd.empty()) {
        dog->SetSpeed({0.0, 0.0});
    } else {
        throw ApplicationError{ApplicationErrorReason::InvalidArgument, "Failed to parse action"};
    }
}

}  // namespace app
