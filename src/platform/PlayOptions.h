#pragma once
#include <charconv>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace sq {
struct PlayOptions {
    std::optional<int> seconds;
    bool preview = true;
};

inline PlayOptions playOptions(const std::vector<std::string_view>& args) {
    constexpr auto usage = "sq-play --device 'ATM SQ' (--persistent | --seconds 1..300 [--panel-preview])"
                           "\n       sq-play --arm | --quit";
    if (args.size() < 3 || args[0] != "--device" || args[1] != "ATM SQ")
        throw std::invalid_argument(usage);
    if (args.size() == 3 && args[2] == "--persistent") return {};
    if ((args.size() != 4 && args.size() != 5) || args[2] != "--seconds" ||
        (args.size() == 5 && args[4] != "--panel-preview")) throw std::invalid_argument(usage);
    int seconds = 0;
    auto end = args[3].data() + args[3].size();
    auto [p, ec] = std::from_chars(args[3].data(), end, seconds);
    if (p != end || ec != std::errc{} || seconds < 1 || seconds > 300)
        throw std::invalid_argument(usage);
    return {seconds, args.size() == 5};
}
}
