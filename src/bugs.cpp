#include "bugs.hpp"
#include "render.hpp"

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <locale>

namespace darkcraft {
std::string captureBug(const BugContext& context, const std::filesystem::path& root) {
    namespace fs = std::filesystem;
    try {
        const auto now = std::chrono::system_clock::now();
        const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        const auto seconds = std::chrono::system_clock::to_time_t(now);
        std::tm utc{};
        gmtime_s(&utc, &seconds);

        fs::create_directories(root);
        unsigned sequence = 0;
        fs::path directory;
        std::string id;
        do {
            id = std::to_string(millis) + "-" + std::to_string(sequence++);
            directory = root / id;
        } while (!fs::create_directory(directory));

        const bool captured = saveFrame(directory / "screenshot.png", context.width, context.height);
        std::ofstream report(directory / "report.tmp");
        report.imbue(std::locale::classic());
        report << "{\n  \"schema\": 1,\n  \"id\": \"" << id
               << "\",\n  \"utc\": \"" << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ")
               << "\",\n  \"build\": \"" << DARKCRAFT_BUILD << "\",\n  \"seed\": " << World::defaultSeed
               << ",\n  \"world\": \"" << (context.outdoors ? "overworld-7241" : "first-playable")
               << "\",\n  \"status\": \"new\",\n  \"severity\": null,"
               << "\n  \"position\": [" << context.feet.x << ", " << context.feet.y << ", " << context.feet.z
               << "],\n  \"yaw\": " << context.yaw << ",\n  \"pitch\": " << context.pitch
               << ",\n  \"width\": " << context.width << ",\n  \"height\": " << context.height
               << ",\n  \"fps\": " << context.fps << ",\n  \"frame_ms\": " << context.frameMs
               << ",\n  \"screenshot\": " << (captured ? "\"screenshot.png\"" : "null")
               << ",\n  \"reproduction\": [],\n  \"investigation\": null,\n  \"fix\": null,\n  \"verification\": null\n}\n";
        report.close();
        if (!report) return "Could not write bug report";
        fs::rename(directory / "report.tmp", directory / "report.json");
        return captured ? "Bug " + id + " captured" : "Bug " + id + " saved | PNG failed";
    } catch (const fs::filesystem_error&) {
        return "Could not save bug report";
    }
}
}
