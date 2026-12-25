#include "sdk.h"

#include <boost/asio/io_context.hpp>
#include <boost/asio/signal_set.hpp>
#include <boost/asio/strand.hpp>
#include <boost/json.hpp>
#include <boost/program_options.hpp>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "application.h"
#include "json_loader.h"
#include "logger.h"
#include "postgres.h"
#include "request_handler.h"
#include "ticker.h"

using namespace std::literals;
namespace net = boost::asio;
namespace fs = std::filesystem;

namespace {

struct Args {
    std::optional<std::uint64_t> tick_period;
    std::string config_file;
    std::string www_root;
    bool randomize_spawn_points = false;
    std::optional<fs::path> state_file;
    std::optional<std::uint64_t> save_state_period;
};

[[nodiscard]] std::optional<Args> ParseCommandLine(int argc, const char* const argv[]) {
    namespace po = boost::program_options;

    po::options_description desc{"Allowed options"s};
    Args args;
    std::uint64_t tick_period = 0;
    std::string state_file;
    std::uint64_t save_state_period = 0;

    desc.add_options()
        ("help,h", "produce help message")
        ("tick-period,t", po::value(&tick_period)->value_name("milliseconds"s), "set tick period")
        ("config-file,c", po::value(&args.config_file)->value_name("file"s), "set config file path")
        ("www-root,w", po::value(&args.www_root)->value_name("dir"s), "set static files root")
        ("randomize-spawn-points", po::bool_switch(&args.randomize_spawn_points), "spawn dogs at random positions")
        ("state-file", po::value(&state_file)->value_name("file"s), "set state file path")
        ("save-state-period", po::value(&save_state_period)->value_name("milliseconds"s), "set auto-save period");

    po::variables_map vm;
    po::store(po::parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.contains("help"s)) {
        std::cout << desc;
        return std::nullopt;
    }

    if (!vm.contains("config-file"s)) {
        throw std::runtime_error("Config file path is not specified"s);
    }
    if (!vm.contains("www-root"s)) {
        throw std::runtime_error("Static files root is not specified"s);
    }
    if (vm.contains("tick-period"s)) {
        args.tick_period = tick_period;
    }
    if (vm.contains("state-file"s)) {
        args.state_file = fs::path(state_file);
    }
    if (vm.contains("save-state-period"s)) {
        args.save_state_period = save_state_period;
    }

    return args;
}

template <typename Fn>
void RunWorkers(unsigned num_threads, const Fn& fn) {
    num_threads = std::max(1u, num_threads);
    std::vector<std::jthread> workers;
    workers.reserve(num_threads - 1);
    while (--num_threads) {
        workers.emplace_back(fn);
    }
    fn();
}

}  // namespace

int main(int argc, const char* argv[]) {
    std::optional<Args> args;
    try {
        args = ParseCommandLine(argc, argv);
        if (!args) {
            return EXIT_SUCCESS;
        }
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << std::endl;
        return EXIT_FAILURE;
    }

    logger::InitLogger();

    try {
        const char* db_url = std::getenv("GAME_DB_URL");
        if (!db_url) {
            throw std::runtime_error("GAME_DB_URL environment variable is not set"s);
        }

        const unsigned num_threads = std::max(1u, std::thread::hardware_concurrency());
        postgres::Database db{db_url, num_threads};

        auto loaded = json_loader::LoadGame(args->config_file);
        loaded.game.SetRandomizeSpawnPoints(args->randomize_spawn_points);

        app::Application application{loaded.game, loaded.loot_types, db.GetPlayerRepository()};
        std::optional<std::chrono::milliseconds> save_period;
        if (args->save_state_period) {
            save_period = std::chrono::milliseconds{*args->save_state_period};
        }
        application.ConfigureStatePersistence(args->state_file, save_period);
        application.LoadStateIfExists();

        fs::path static_root = fs::weakly_canonical(args->www_root);

        net::io_context ioc(num_threads);

        net::signal_set signals(ioc, SIGINT, SIGTERM);
        signals.async_wait([&ioc](const boost::system::error_code& ec, [[maybe_unused]] int signal_number) {
            if (!ec) {
                ioc.stop();
            }
        });

        auto api_strand = net::make_strand(ioc);
        bool allow_manual_tick = !args->tick_period.has_value();

        auto handler = std::make_shared<http_handler::RequestHandler>(
            application, std::move(static_root), api_strand, allow_manual_tick);
        http_handler::LoggingRequestHandler logging_handler{*handler};

        std::shared_ptr<http_handler::Ticker> ticker;
        if (args->tick_period) {
            ticker = std::make_shared<http_handler::Ticker>(
                api_strand,
                std::chrono::milliseconds{*args->tick_period},
                [&application](std::chrono::milliseconds delta) {
                    application.Tick(delta);
                });
            ticker->Start();
        }

        const auto address = net::ip::make_address("0.0.0.0");
        constexpr net::ip::port_type port = 8080;

        http_server::ServeHttp(ioc, {address, port}, [&logging_handler](const auto& endpoint, auto&& req, auto&& send) {
            logging_handler(endpoint, std::forward<decltype(req)>(req), std::forward<decltype(send)>(send));
        });

        boost::json::object start_data;
        start_data["port"] = port;
        start_data["address"] = address.to_string();
        logger::LogJson("server started"sv, start_data);

        RunWorkers(num_threads, [&ioc] {
            ioc.run();
        });

        application.SaveState();

        boost::json::object exit_data;
        exit_data["code"] = 0;
        logger::LogJson("server exited"sv, exit_data);
    } catch (const std::exception& ex) {
        boost::json::object exit_data;
        exit_data["code"] = EXIT_FAILURE;
        exit_data["exception"] = ex.what();
        logger::LogJson("server exited"sv, exit_data);
        return EXIT_FAILURE;
    }

    return 0;
}
