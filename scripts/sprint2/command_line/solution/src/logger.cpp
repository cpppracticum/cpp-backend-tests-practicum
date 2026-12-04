#include "logger.h"

#include <boost/date_time/posix_time/posix_time.hpp>
#include <boost/log/core.hpp>
#include <boost/log/expressions.hpp>
#include <boost/log/sinks/sync_frontend.hpp>
#include <boost/log/sinks/text_ostream_backend.hpp>
#include <boost/log/utility/setup/common_attributes.hpp>
#include <boost/log/utility/setup/console.hpp>
#include <iostream>

namespace logger {

namespace keywords = boost::log::keywords;
namespace expr = boost::log::expressions;

namespace {

void JsonFormatter(logging::record_view const& rec, logging::formatting_ostream& strm) {
    json::object log_entry;

    if (auto ts = logging::extract<boost::posix_time::ptime>("TimeStamp", rec)) {
        log_entry["timestamp"] = boost::posix_time::to_iso_extended_string(ts.get());
    }

    if (auto data = logging::extract<json::value>("AdditionalData", rec)) {
        log_entry["data"] = data.get();
    } else {
        log_entry["data"] = json::object{};
    }

    if (auto msg = rec[expr::smessage]) {
        log_entry["message"] = msg.get();
    }

    strm << json::serialize(log_entry);
}

}  // namespace

void InitLogger() {
    logging::add_common_attributes();

    logging::add_console_log(
        std::cout,
        keywords::format = &JsonFormatter,
        keywords::auto_flush = true
    );
}

void LogJson(std::string_view message, const json::value& data) {
    BOOST_LOG_TRIVIAL(info) << logging::add_value(additional_data, data) << message;
}

}  // namespace logger
