#pragma once
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <pqxx/connection>
#include <pqxx/transaction>

namespace postgres {

struct PlayerRecord {
    std::string name;
    int score = 0;
    std::int64_t play_time_ms = 0;
};

class ConnectionPool {
    using PoolType = ConnectionPool;
    using ConnectionPtr = std::shared_ptr<pqxx::connection>;

public:
    class ConnectionWrapper {
    public:
        ConnectionWrapper(std::shared_ptr<pqxx::connection>&& conn, PoolType& pool) noexcept
            : conn_{std::move(conn)}
            , pool_{&pool} {
        }

        ConnectionWrapper(const ConnectionWrapper&) = delete;
        ConnectionWrapper& operator=(const ConnectionWrapper&) = delete;

        ConnectionWrapper(ConnectionWrapper&&) = default;
        ConnectionWrapper& operator=(ConnectionWrapper&&) = default;

        pqxx::connection& operator*() const& noexcept {
            return *conn_;
        }
        pqxx::connection& operator*() const&& = delete;

        pqxx::connection* operator->() const& noexcept {
            return conn_.get();
        }

        ~ConnectionWrapper() {
            if (conn_) {
                pool_->ReturnConnection(std::move(conn_));
            }
        }

    private:
        std::shared_ptr<pqxx::connection> conn_;
        PoolType* pool_;
    };

    template <typename ConnectionFactory>
    ConnectionPool(size_t capacity, ConnectionFactory&& connection_factory) {
        pool_.reserve(capacity);
        for (size_t i = 0; i < capacity; ++i) {
            pool_.emplace_back(connection_factory());
        }
    }

    ConnectionWrapper GetConnection() {
        std::unique_lock lock{mutex_};
        cond_var_.wait(lock, [this] {
            return used_connections_ < pool_.size();
        });
        return {std::move(pool_[used_connections_++]), *this};
    }

private:
    void ReturnConnection(ConnectionPtr&& conn) {
        {
            std::lock_guard lock{mutex_};
            pool_[--used_connections_] = std::move(conn);
        }
        cond_var_.notify_one();
    }

    std::mutex mutex_;
    std::condition_variable cond_var_;
    std::vector<ConnectionPtr> pool_;
    size_t used_connections_ = 0;
};

class PlayerRepository {
public:
    virtual void Save(const PlayerRecord& record) = 0;
    virtual std::vector<PlayerRecord> GetRecords(size_t start, size_t max_items) const = 0;

protected:
    ~PlayerRepository() = default;
};

class PlayerRepositoryImpl : public PlayerRepository {
public:
    explicit PlayerRepositoryImpl(ConnectionPool& pool)
        : pool_{pool} {
    }

    void Save(const PlayerRecord& record) override;
    std::vector<PlayerRecord> GetRecords(size_t start, size_t max_items) const override;

private:
    ConnectionPool& pool_;
};

class Database {
public:
    explicit Database(const std::string& db_url, size_t pool_size = 4);

    PlayerRepository& GetPlayerRepository() & noexcept {
        return players_;
    }

private:
    ConnectionPool pool_;
    PlayerRepositoryImpl players_{pool_};
};

}  // namespace postgres
