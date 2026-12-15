#define _USE_MATH_DEFINES

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_predicate.hpp>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <vector>

#include "../src/collision_detector.h"

namespace Catch {
template <>
struct StringMaker<collision_detector::GatheringEvent> {
    static std::string convert(collision_detector::GatheringEvent const& value) {
        std::ostringstream tmp;
        tmp << "(" << value.gatherer_id << "," << value.item_id << ","
            << value.sq_distance << "," << value.time << ")";
        return tmp.str();
    }
};
}  // namespace Catch

namespace {

using namespace collision_detector;
using Catch::Matchers::WithinAbs;

constexpr double EPS = 1e-10;

class VectorItemGathererProvider : public ItemGathererProvider {
public:
    VectorItemGathererProvider(std::vector<Item> items, std::vector<Gatherer> gatherers)
        : items_(std::move(items))
        , gatherers_(std::move(gatherers)) {
    }

    size_t ItemsCount() const override {
        return items_.size();
    }

    Item GetItem(size_t idx) const override {
        return items_[idx];
    }

    size_t GatherersCount() const override {
        return gatherers_.size();
    }

    Gatherer GetGatherer(size_t idx) const override {
        return gatherers_[idx];
    }

private:
    std::vector<Item> items_;
    std::vector<Gatherer> gatherers_;
};

bool AreEventsEqual(const GatheringEvent& lhs, const GatheringEvent& rhs) {
    return lhs.item_id == rhs.item_id &&
           lhs.gatherer_id == rhs.gatherer_id &&
           std::abs(lhs.sq_distance - rhs.sq_distance) <= EPS &&
           std::abs(lhs.time - rhs.time) <= EPS;
}

void CheckEventsEqual(const std::vector<GatheringEvent>& actual,
                      const std::vector<GatheringEvent>& expected) {
    REQUIRE(actual.size() == expected.size());
    for (size_t i = 0; i < actual.size(); ++i) {
        INFO("Event index: " << i);
        CHECK(actual[i].item_id == expected[i].item_id);
        CHECK(actual[i].gatherer_id == expected[i].gatherer_id);
        CHECK_THAT(actual[i].sq_distance, WithinAbs(expected[i].sq_distance, EPS));
        CHECK_THAT(actual[i].time, WithinAbs(expected[i].time, EPS));
    }
}

}  // namespace

SCENARIO("FindGatherEvents detects collisions accurately") {
    GIVEN("Empty provider or stationary gatherers") {
        WHEN("There are no items and no gatherers") {
            VectorItemGathererProvider provider({}, {});
            auto events = FindGatherEvents(provider);
            THEN("No events are returned") {
                CHECK(events.empty());
            }
        }

        WHEN("There are items but no gatherers") {
            VectorItemGathererProvider provider({{{0.0, 0.0}, 1.0}}, {});
            auto events = FindGatherEvents(provider);
            THEN("No events are returned") {
                CHECK(events.empty());
            }
        }

        WHEN("There are gatherers but no items") {
            VectorItemGathererProvider provider({}, {{{0.0, 0.0}, {10.0, 0.0}, 1.0}});
            auto events = FindGatherEvents(provider);
            THEN("No events are returned") {
                CHECK(events.empty());
            }
        }

        WHEN("Gatherer does not move (start_pos == end_pos) even on top of an item") {
            VectorItemGathererProvider provider(
                {{{5.0, 5.0}, 1.0}},
                {{{5.0, 5.0}, {5.0, 5.0}, 1.0}}
            );
            auto events = FindGatherEvents(provider);
            THEN("No collision events are detected") {
                CHECK(events.empty());
            }
        }
    }

    GIVEN("A single moving gatherer and various items") {
        // Собиратель движется от (0, 0) до (10, 0), радиус W = 0.3
        Gatherer gatherer{{0.0, 0.0}, {10.0, 0.0}, 0.3};

        WHEN("Items are outside the segment or too far away") {
            std::vector<Item> items = {
                {{-0.5, 0.0}, 0.3},   // l' < 0 (до старта)
                {{10.5, 0.0}, 0.3},   // l' > 1 (после финиша)
                {{5.0, 0.61}, 0.3},   // расстояние 0.61 > 0.3 + 0.3
                {{5.0, -0.7}, 0.3},   // расстояние 0.7 > 0.6
                {{0.0, 0.65}, 0.3}    // расстояние 0.65 > 0.6
            };
            VectorItemGathererProvider provider(items, {gatherer});
            auto events = FindGatherEvents(provider);

            THEN("No false collisions are detected") {
                CHECK(events.empty());
            }
        }

        WHEN("Items lie along the path within collect radius") {
            std::vector<Item> items = {
                {{8.0, 0.0}, 0.2},    // id 0: прямо на пути, t = 0.8, sq_dist = 0.0
                {{2.0, 0.4}, 0.2},    // id 1: смещён на 0.4 <= 0.5, t = 0.2, sq_dist = 0.16
                {{5.0, -0.5}, 0.2},   // id 2: ровно на границе 0.5 == 0.3 + 0.2, t = 0.5, sq_dist = 0.25
                {{5.0, 0.51}, 0.2},   // id 3: чуть дальше границы (0.51 > 0.5) - не должен собраться
                {{0.0, 0.0}, 0.1},    // id 4: в начальной точке t = 0.0, sq_dist = 0.0
                {{10.0, -0.3}, 0.1}   // id 5: в конечной точке t = 1.0, sq_dist = 0.09
            };
            VectorItemGathererProvider provider(items, {gatherer});
            auto events = FindGatherEvents(provider);

            std::vector<GatheringEvent> expected = {
                {4, 0, 0.0, 0.0},
                {1, 0, 0.16, 0.2},
                {2, 0, 0.25, 0.5},
                {0, 0, 0.0, 0.8},
                {5, 0, 0.09, 1.0}
            };

            THEN("Only valid items are collected in chronological order with exact parameters") {
                CheckEventsEqual(events, expected);
            }
        }
    }

    GIVEN("Multiple gatherers moving diagonally and collecting shared items") {
        std::vector<Item> items = {
            {{2.0, 2.0}, 0.5},   // id 0
            {{4.0, 0.0}, 0.5},   // id 1
            {{1.0, 3.0}, 0.5}    // id 2
        };

        std::vector<Gatherer> gatherers = {
            // id 0: движется из (0, 0) в (4, 4)
            // Проходит через (2, 2) в t = 0.5 (sq_dist = 0)
            // Проекция (1, 3) на вектор (4, 4): u=(1,3), v=(4,4), u*v=16, v^2=32 -> t = 0.5,
            // u^2 = 10, sq_dist = 10 - 256/32 = 10 - 8 = 2.0 (sqrt(2) ~ 1.41 > 1.0 -> мимо)
            {{0.0, 0.0}, {4.0, 4.0}, 0.5},

            // id 1: движется из (0, 0) в (10, 0)
            // Проходит через (4, 0) в t = 0.4 (sq_dist = 0)
            {{0.0, 0.0}, {10.0, 0.0}, 0.5},

            // id 2: движется из (1, 0) в (1, 4)
            // Проходит через (1, 3) в t = 0.75 (sq_dist = 0)
            // Проходит мимо (2, 2) на расстоянии 1.0 <= 0.5 + 0.5 в t = 0.5 (sq_dist = 1.0)
            {{1.0, 0.0}, {1.0, 4.0}, 0.5}
        };

        VectorItemGathererProvider provider(items, gatherers);
        auto events = FindGatherEvents(provider);

        // Ожидаемые события (все времена различны: 0.4, 0.45?, нет: 0.4, 0.5, 0.5?, подождите!)
        // Внимание: в условии подсказки сказано:
        // "не должно быть двух событий, прошедших в одинаковое время",
        // поэтому изменим конец gatherer 0 на (5, 5), чтобы t для (2, 2) было 0.4 (или (8, 8) -> t = 0.25)
    }
}

SCENARIO("Multiple gatherers with strictly distinct event timestamps") {
    GIVEN("Three gatherers and multiple items") {
        std::vector<Item> items = {
            {{2.0, 2.0}, 0.5},   // id 0
            {{4.0, 0.0}, 0.5},   // id 1
            {{1.0, 3.0}, 0.5}    // id 2
        };

        std::vector<Gatherer> gatherers = {
            // id 0: из (0, 0) в (8, 8), W = 0.5 -> проходит (2, 2) в t = 0.25, sq_dist = 0.0
            {{0.0, 0.0}, {8.0, 8.0}, 0.5},
            // id 1: из (0, 0) в (10, 0), W = 0.5 -> проходит (4, 0) в t = 0.4, sq_dist = 0.0
            {{0.0, 0.0}, {10.0, 0.0}, 0.5},
            // id 2: из (1, 0) в (1, 4), W = 0.5 ->
            // мимо (2, 2) на расстоянии 1.0 (W + w = 1.0) в t = 0.5, sq_dist = 1.0
            // и через (1, 3) в t = 0.75, sq_dist = 0.0
            {{1.0, 0.0}, {1.0, 4.0}, 0.5}
        };

        VectorItemGathererProvider provider(items, gatherers);
        auto events = FindGatherEvents(provider);

        std::vector<GatheringEvent> expected = {
            {0, 0, 0.0, 0.25},
            {1, 1, 0.0, 0.4},
            {0, 2, 1.0, 0.5},
            {2, 2, 0.0, 0.75}
        };

        THEN("All events from all gatherers are detected in strict chronological order") {
            CheckEventsEqual(events, expected);
        }
    }
}
