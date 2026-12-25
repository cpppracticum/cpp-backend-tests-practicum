#include "request_handler.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>

using namespace std::literals;

namespace http_handler {

namespace {

StringResponse MakeStringResponse(http::status status, std::string_view body, unsigned http_version,
                                  bool keep_alive, std::string_view content_type,
                                  bool is_head = false) {
    StringResponse response(status, http_version);
    response.set(http::field::content_type, content_type);
    response.content_length(body.size());
    if (!is_head) {
        response.body() = std::string(body);
    }
    response.keep_alive(keep_alive);
    return response;
}

std::string UrlDecode(std::string_view str) {
    std::string result;
    result.reserve(str.size());

    for (size_t i = 0; i < str.size(); ++i) {
        if (str[i] == '%' && i + 2 < str.size()) {
            char hex[3] = {str[i + 1], str[i + 2], '\0'};
            char* end = nullptr;
            long val = std::strtol(hex, &end, 16);
            if (end == hex + 2) {
                result.push_back(static_cast<char>(val));
                i += 2;
                continue;
            }
        } else if (str[i] == '+') {
            result.push_back(' ');
            continue;
        }
        result.push_back(str[i]);
    }
    return result;
}

std::string_view GetMimeType(const fs::path& path) {
    static const std::unordered_map<std::string, std::string_view> mime_types = {
        {".htm"s, "text/html"sv},
        {".html"s, "text/html"sv},
        {".css"s, "text/css"sv},
        {".txt"s, "text/plain"sv},
        {".js"s, "text/javascript"sv},
        {".json"s, "application/json"sv},
        {".xml"s, "application/xml"sv},
        {".png"s, "image/png"sv},
        {".jpg"s, "image/jpeg"sv},
        {".jpe"s, "image/jpeg"sv},
        {".jpeg"s, "image/jpeg"sv},
        {".gif"s, "image/gif"sv},
        {".bmp"s, "image/bmp"sv},
        {".ico"s, "image/vnd.microsoft.icon"sv},
        {".tiff"s, "image/tiff"sv},
        {".tif"s, "image/tiff"sv},
        {".svg"s, "image/svg+xml"sv},
        {".svgz"s, "image/svg+xml"sv},
        {".mp3"s, "audio/mpeg"sv}
    };

    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    if (auto it = mime_types.find(ext); it != mime_types.end()) {
        return it->second;
    }
    return "application/octet-stream"sv;
}

bool IsSubPath(fs::path path, fs::path base) {
    path = fs::weakly_canonical(path);
    base = fs::weakly_canonical(base);

    for (auto b = base.begin(), p = path.begin(); b != base.end(); ++b, ++p) {
        if (p == path.end() || *p != *b) {
            return false;
        }
    }
    return true;
}

}  // namespace

HttpResponse RequestHandler::HandleStaticRequest(StringRequest&& req) {
    const auto version = req.version();
    const bool keep_alive = req.keep_alive();
    const bool is_head = (req.method() == http::verb::head);

    if (req.method() != http::verb::get && !is_head) {
        auto resp = MakeStringResponse(http::status::method_not_allowed, "Invalid method"sv,
                                       version, keep_alive, "text/plain"sv);
        resp.set(http::field::allow, "GET, HEAD"sv);
        return resp;
    }

    std::string_view raw_target = req.target();
    if (auto q_pos = raw_target.find('?'); q_pos != std::string_view::npos) {
        raw_target = raw_target.substr(0, q_pos);
    }

    std::string decoded_uri = UrlDecode(raw_target);
    if (!decoded_uri.empty() && decoded_uri.front() == '/') {
        decoded_uri.erase(0, 1);
    }

    fs::path target_path = static_root_ / fs::path(decoded_uri);

    if (!IsSubPath(target_path, static_root_)) {
        return MakeStringResponse(http::status::bad_request, "Bad Request"sv,
                                  version, keep_alive, "text/plain"sv, is_head);
    }

    std::error_code ec;
    if (fs::is_directory(target_path, ec)) {
        target_path /= "index.html"sv;
    }

    if (!fs::exists(target_path, ec) || !fs::is_regular_file(target_path, ec)) {
        return MakeStringResponse(http::status::not_found, "File Not Found"sv,
                                  version, keep_alive, "text/plain"sv, is_head);
    }

    http::file_body::value_type file;
    beast::error_code beast_ec;
    file.open(target_path.string().c_str(), beast::file_mode::scan, beast_ec);

    if (beast_ec) {
        return MakeStringResponse(http::status::not_found, "Failed to open file"sv,
                                  version, keep_alive, "text/plain"sv, is_head);
    }

    const auto file_size = file.size();
    const auto mime_type = GetMimeType(target_path);

    if (is_head) {
        StringResponse res{http::status::ok, version};
        res.set(http::field::content_type, mime_type);
        res.content_length(file_size);
        res.keep_alive(keep_alive);
        return res;
    }

    FileResponse res{
        std::piecewise_construct,
        std::make_tuple(std::move(file)),
        std::make_tuple(http::status::ok, version)
    };
    res.set(http::field::content_type, mime_type);
    res.content_length(file_size);
    res.keep_alive(keep_alive);
    return res;
}

}  // namespace http_handler
