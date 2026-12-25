#pragma once
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "model.h"
#include "tagged.h"

namespace app {

namespace detail {
struct TokenTag {};
}  // namespace detail

using Token = util::Tagged<std::string, detail::TokenTag>;

class Player {
public:
    using Id = util::Tagged<std::uint64_t, Player>;

    Player(Id id, std::shared_ptr<model::Dog> dog, std::shared_ptr<model::GameSession> session) noexcept
        : id_(id)
        , dog_(std::move(dog))
        , session_(std::move(session)) {
    }

    const Id& GetId() const noexcept {
        return id_;
    }

    const std::string& GetName() const noexcept {
        return dog_->GetName();
    }

    std::shared_ptr<model::Dog> GetDog() const noexcept {
        return dog_;
    }

    std::shared_ptr<model::GameSession> GetSession() const noexcept {
        return session_;
    }

private:
    Id id_;
    std::shared_ptr<model::Dog> dog_;
    std::shared_ptr<model::GameSession> session_;
};

class PlayerTokens {
public:
    Token GenerateToken();

private:
    std::random_device random_device_;
    std::mt19937_64 generator1_{[this] {
        std::uniform_int_distribution<std::mt19937_64::result_type> dist;
        return dist(random_device_);
    }()};
    std::mt19937_64 generator2_{[this] {
        std::uniform_int_distribution<std::mt19937_64::result_type> dist;
        return dist(random_device_);
    }()};
};

class Players {
public:
    using TokenHasher = util::TaggedHasher<Token>;
    using TokenToPlayerMap = std::unordered_map<Token, std::shared_ptr<Player>, TokenHasher>;

    struct JoinResult {
        Token token;
        Player::Id player_id;
    };

    JoinResult Add(std::shared_ptr<model::Dog> dog, std::shared_ptr<model::GameSession> session);

    std::shared_ptr<Player> FindByToken(const Token& token) const noexcept;

    std::vector<std::shared_ptr<Player>> GetPlayersInSession(const std::shared_ptr<model::GameSession>& session) const;

    const TokenToPlayerMap& GetTokenToPlayerMap() const noexcept {
        return token_to_player_;
    }

    std::uint64_t GetNextPlayerId() const noexcept {
        return next_player_id_;
    }

    void SetNextPlayerId(std::uint64_t id) noexcept {
        next_player_id_ = id;
    }

    void RestorePlayer(Player::Id id, Token token, std::shared_ptr<model::Dog> dog,
                       std::shared_ptr<model::GameSession> session) {
        auto player = std::make_shared<Player>(id, std::move(dog), std::move(session));
        players_.push_back(player);
        token_to_player_.emplace(std::move(token), std::move(player));
    }
	
	void RemovePlayerByDogId(const model::Dog::Id& dog_id);


private:
    PlayerTokens token_generator_;
    TokenToPlayerMap token_to_player_;
    std::vector<std::shared_ptr<Player>> players_;
    std::uint64_t next_player_id_ = 0;
};

}  // namespace app