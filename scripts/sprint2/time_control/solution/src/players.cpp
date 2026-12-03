#include "players.h"

#include <iomanip>
#include <sstream>

namespace app {

Token PlayerTokens::GenerateToken() {
    std::uint64_t part1 = generator1_();
    std::uint64_t part2 = generator2_();

    std::ostringstream oss;
    oss << std::hex << std::setfill('0')
        << std::setw(16) << part1
        << std::setw(16) << part2;
    return Token{oss.str()};
}

Players::JoinResult Players::Add(std::shared_ptr<model::Dog> dog, std::shared_ptr<model::GameSession> session) {
    Player::Id id{next_player_id_++};
    auto player = std::make_shared<Player>(id, std::move(dog), std::move(session));

    Token token = token_generator_.GenerateToken();
    while (token_to_player_.contains(token)) {
        token = token_generator_.GenerateToken();
    }

    players_.push_back(player);
    token_to_player_.emplace(token, player);

    return JoinResult{std::move(token), id};
}

std::shared_ptr<Player> Players::FindByToken(const Token& token) const noexcept {
    if (auto it = token_to_player_.find(token); it != token_to_player_.end()) {
        return it->second;
    }
    return nullptr;
}

std::vector<std::shared_ptr<Player>> Players::GetPlayersInSession(const std::shared_ptr<model::GameSession>& session) const {
    std::vector<std::shared_ptr<Player>> result;
    for (const auto& player : players_) {
        if (player->GetSession() == session) {
            result.push_back(player);
        }
    }
    return result;
}

}  // namespace app
