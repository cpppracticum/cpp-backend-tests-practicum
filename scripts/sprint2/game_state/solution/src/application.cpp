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

}  // namespace app
