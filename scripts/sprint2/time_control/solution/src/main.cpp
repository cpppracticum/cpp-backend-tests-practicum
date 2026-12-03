#include "sdk.h"

#include <boost/asio/io_context.hpp>
#include <boost/asio/signal_set.hpp>
#include <boost/asio/strand.hpp>
#include <boost/json.hpp>
#include <filesystem>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>

#include "application.h"
#include "json_loader.h"
#include "logger.h"
#include "request_handler.h"

using namespace std::literals;
namespace net = boost::asio;
namespace fs = std::filesystem;

namespace {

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
    if (argc < 2 || argc > 3) {
        std::cerr << "Usage: game_server <game-config-json> [<static-root-dir>]"sv << std::endl;
        return EXIT_FAILURE;
    }

    logger::InitLogger();

    try {
        model::Game game = json_loader::LoadGame(argv[1]);
        app::Application application{game};
        fs::path static_root = (argc == 3) ? fs::weakly_canonical(argv[2]) : fs::current_path();

        const unsigned num_threads = std::thread::hardware_concurrency();
        net::io_context ioc(num_threads);

        net::signal_set signals(ioc, SIGINT, SIGTERM);
        signals.async_wait([&ioc](const boost::system::error_code& ec, [[maybe_unused]] int signal_number) {
            if (!ec) {
                ioc.stop();
            }
        });

        auto api_strand = net::make_strand(ioc);
        auto handler = std::make_shared<http_handler::RequestHandler>(
            application, std::move(static_root), api_strand);
        http_handler::LoggingRequestHandler logging_handler{*handler};

        const auto address = net::ip::make_address("0.0.0.0");
        constexpr net::ip::port_type port = 8080;

        http_server::ServeHttp(ioc, {address, port}, [&logging_handler](const auto& endpoint, auto&& req, auto&& send) {
            logging_handler(endpoint, std::forward<decltype(req)>(req), std::forward<decltype(send)>(send));
        });

        boost::json::object start_data;
        start_data["port"] = port;
        start_data["address"] = address.to_string();
        logger::LogJson("server started"sv, start_data);

        RunWorkers(std::max(1u, num_threads), [&ioc] {
            ioc.run();
        });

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
