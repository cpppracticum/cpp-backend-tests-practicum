#include "postgres.h"

#include <boost/uuid/uuid.hpp>
#include <boost/uuid/uuid_generators.hpp>
#include <boost/uuid/uuid_io.hpp>
#include <pqxx/zview.hxx>
#include <pqxx/result>

namespace postgres {

using namespace std::literals;
using pqxx::operator"" _zv;

Database::Database(const std::string& db_url, size_t pool_size)
    : pool_{pool_size, [db_url] {
        return std::make_shared<pqxx::connection>(db_url);
    }} {
    auto conn = pool_.GetConnection();
    pqxx::work work{*conn};
    work.exec(R"(
CREATE TABLE IF NOT EXISTS retired_players (
    id UUID PRIMARY KEY,
    name VARCHAR(100) NOT NULL,
    score INTEGER NOT NULL,
    play_time_ms BIGINT NOT NULL
);
)"_zv);

    work.exec(R"(
CREATE INDEX IF NOT EXISTS retired_players_score_time_name_idx
ON retired_players (score DESC, play_time_ms ASC, name ASC);
)"_zv);
    work.commit();
}

void PlayerRepositoryImpl::Save(const PlayerRecord& record) {
    auto conn = pool_.GetConnection();
    pqxx::work work{*conn};
    auto uuid = boost::uuids::random_generator()();
    work.exec_params(
        R"(
INSERT INTO retired_players (id, name, score, play_time_ms)
VALUES ($1, $2, $3, $4);
)"_zv,
        boost::uuids::to_string(uuid),
        record.name,
        record.score,
        record.play_time_ms);
    work.commit();
}

std::vector<PlayerRecord> PlayerRepositoryImpl::GetRecords(size_t start, size_t max_items) const {
    auto conn = pool_.GetConnection();
    pqxx::read_transaction work{*conn};
    auto res = work.exec_params(
        R"(
SELECT name, score, play_time_ms
FROM retired_players
ORDER BY score DESC, play_time_ms ASC, name ASC
LIMIT $1 OFFSET $2;
)"_zv,
        max_items,
        start);

    std::vector<PlayerRecord> records;
    records.reserve(res.size());
    for (const auto& row : res) {
        records.push_back(PlayerRecord{
            row["name"].as<std::string>(),
            row["score"].as<int>(),
            row["play_time_ms"].as<std::int64_t>()
        });
    }
    return records;
}

}  // namespace postgres
