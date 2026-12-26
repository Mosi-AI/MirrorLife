#include "QilanRallyMatch.h"

#include <charconv>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string_view>

namespace {
const char* surface(QRally::HitKind kind) {
    using Kind = QRally::HitKind;
    switch (kind) {
        case Kind::Blade: return "blade";
        case Kind::Table: return "table";
        case Kind::Edge: return "edge";
        case Kind::NetCloth: return "net";
        case Kind::Tape: return "tape";
        case Kind::Post: return "post";
        case Kind::Floor: return "floor";
        case Kind::Handle: return "handle";
        case Kind::Frame: return "frame";
        case Kind::Wall: return "wall";
    }
    return "unknown";
}
}  // namespace

// Stream one simulated game's contact events. Match has a short ring buffer,
// so drain it after each tick instead of reading it once at the end.
int main(int argc, char* argv[]) {
    QRally::Match match;
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: rally_events [--seed unsigned_integer]\n"
                     "Write a CSV of simulated contact events to stdout.\n";
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--seed") {
        const std::string_view seed = argv[2];
        const auto end = seed.data() + seed.size();
        const auto parsed = std::from_chars(seed.data(), end, match.seed);
        if (parsed.ec != std::errc{} || parsed.ptr != end) {
            std::cerr << "Expected a seed in [0, 4294967295].\n";
            return 1;
        }
    } else if (argc != 1) {
        std::cerr << "Usage: rally_events [--seed unsigned_integer]\n";
        return 1;
    }

    match.occupy(true);
    std::cout << "id,t_s,contact,x_m,y_m,z_m\n" << std::fixed << std::setprecision(9);
    for (int tick = 0; tick < 600 * 120 && !match.score.complete(); ++tick) {
        const auto before = match.impactId;
        match.exhibit(1. / 120.);
        for (auto id = before + 1; id <= match.impactId; ++id) {
            const auto& event = match.impacts[(id - 1) % std::size(match.impacts)];
            if (event.id != id) {
                std::cerr << "Contact ring buffer overflow.\n";
                return 1;
            }
            std::cout << id << ',' << event.time << ',' << surface(event.kind) << ','
                      << event.p.x << ',' << event.p.y << ',' << event.p.z << '\n';
        }
    }
    if (!match.score.complete() || !match.impactId) {
        std::cerr << "No complete event trace in 600 seconds of simulated time.\n";
        return 1;
    }
    return std::cout.good() ? 0 : 1;
}
