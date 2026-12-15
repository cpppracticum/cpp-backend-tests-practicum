#pragma once

#include <boost/json.hpp>
#include <string>
#include <unordered_map>

#include "model.h"

namespace extra_data {

class LootTypesStorage {
public:
    void AddLootTypes(const model::Map::Id& map_id, boost::json::array loot_types) {
        storage_[*map_id] = std::move(loot_types);
    }

    const boost::json::array* GetLootTypes(const model::Map::Id& map_id) const noexcept {
        if (auto it = storage_.find(*map_id); it != storage_.end()) {
            return &it->second;
        }
        return nullptr;
    }

private:
    std::unordered_map<std::string, boost::json::array> storage_;
};

}  // namespace extra_data
