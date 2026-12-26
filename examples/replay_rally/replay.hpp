#pragma once

#include "QilanRallyFlight.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace replay {
using namespace QRally;

struct Sample {
    double seconds{};
    V centre{};
};

struct Shot {
    int id{};
    std::string stroke;
    double offset{}, duration{};
    Ball first{};            // First state packet after contact.
    V blade{}, landing{};    // Surface contacts, both in table coordinates.
    std::vector<Sample> observations;
};

// Fixed, unquoted ASCII schema. Reject unknown columns, NaNs and partial numbers.
inline constexpr auto shotsHeader =
    "id,stroke,offset_s,duration_s,x_m,y_m,z_m,vx_m_s,vy_m_s,vz_m_s,"
    "wx_rad_s,wy_rad_s,wz_rad_s,blade_x_m,blade_y_m,blade_z_m,landing_x_m,landing_y_m";
inline constexpr auto samplesHeader = "id,t_s,x_m,y_m,z_m";

template<class F>
void readTable(const std::filesystem::path& path, const std::string& header, F consume) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error("Cannot open " + path.string());
    std::string line;
    int row = 0;
    while (std::getline(file, line)) {
        ++row;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (row == 1) {
            if (line != header) throw std::runtime_error("Unexpected header in " + path.string());
            continue;
        }
        std::istringstream input(line);
        input.imbue(std::locale::classic());
        auto field = [&](auto& value) {
            std::string part;
            if (!std::getline(input, part, ',')) return false;
            std::istringstream token(part);
            token.imbue(std::locale::classic());
            return (token >> std::noskipws >> value) && token.eof();
        };
        if (line.empty() || line.back() == ',' || !consume(field) || !input.eof())
            throw std::runtime_error(path.string() + " invalid row " + std::to_string(row));
    }
    if (file.bad() || row < 2) throw std::runtime_error("No readable data in " + path.string());
}

inline std::vector<Shot> load(const std::filesystem::path& dir) {
    std::vector<Shot> records;
    readTable(dir / "shots.csv", shotsHeader, [&](auto field) {
        Shot r;
        const auto triple = [&](V& p) {
            return field(p.x) && field(p.y) && field(p.z) && std::isfinite(p.sq());
        };
        if (!field(r.id) || !field(r.stroke) || !field(r.offset) || !field(r.duration) ||
            !triple(r.first.p) || !triple(r.first.v) || !triple(r.first.w) ||
            !triple(r.blade) || !field(r.landing.x) || !field(r.landing.y)) return false;
        if (r.id <= 0 || (!records.empty() && r.id <= records.back().id) ||
            (r.stroke != "normal" && r.stroke != "loop" && r.stroke != "chop") ||
            !(0. <= r.offset && r.offset < .29 && r.offset < r.duration && r.duration < 1.25) ||
            !(std::abs(r.landing.x) < Width && -Length < r.landing.y && r.landing.y < 0.) ||
            r.first.v.sq() > 10000. || r.first.w.sq() > 1.e8 || r.first.p.sq() > 100.) return false;
        records.push_back(r);
        return true;
    });

    readTable(dir / "samples.csv", samplesHeader, [&](auto field) {
        Sample s;
        int id{};
        if (!field(id) || !field(s.seconds) || !field(s.centre.x) || !field(s.centre.y) ||
            !field(s.centre.z) || !std::isfinite(s.centre.sq())) return false;
        auto it = std::lower_bound(records.begin(), records.end(), id,
            [](const Shot& r, int k) { return r.id < k; });
        if (it == records.end() || it->id != id ||
            !(s.seconds >= it->offset && s.seconds <= it->duration)) return false;
        const auto& prev = it->observations;
        if (prev.empty() ? (s.seconds != it->offset || (s.centre-it->first.p).sq() != 0.)
                         : s.seconds <= prev.back().seconds) return false;
        it->observations.push_back(s);
        return true;
    });
    for (const auto& r : records)
        if (r.observations.size() < 2)
            throw std::runtime_error("Missing observations for event " + std::to_string(r.id));
    return records;
}

// A negative duration rewinds the quantised packet to the instant of impact.
// These are free-flight intervals and contain no additional contact.
inline Ball flyFor(Ball b, double seconds) {
    const double sign = seconds < 0. ? -1. : 1.;
    double left = std::abs(seconds);
    while (left > Interval) {
        b.fly(sign * Interval);
        left -= Interval;
    }
    if (left > 1.e-9) b.fly(sign * left);
    return b;
}

inline double distance(V a, V b) { return std::sqrt((a-b).sq()); }

constexpr int segments = 128;
struct Arc {
    std::array<Ball, segments+1> curve{};
    double clearance{}, peak{}, speed{};
    double bladeError{}, endpointError{}, sampleError{};
    V predictedLanding{};
    double predictionError{};

    bool passes() const {
        return clearance > .001 && bladeError < .002 && endpointError < .002 &&
               sampleError < .001 && predictionError < .002;
    }
};

inline Arc reconstruct(const Shot& r) {
    Arc arc;
    const Ball start = flyFor(r.first, -r.offset);
    arc.speed = std::sqrt(r.first.v.sq());
    for (int i = 0; i <= segments; ++i) {
        const auto b = flyFor(start, r.duration * i / segments);
        if (!std::isfinite(b.p.sq()) || !(b.v.y < -1.))
            throw std::runtime_error("Expected an uninterrupted return towards -Y");
        arc.curve[i] = b;
        arc.peak = std::max(arc.peak, b.p.z);
        if (i && arc.curve[i-1].p.y >= 0. && b.p.y < 0.) {
            const V previous = arc.curve[i-1].p;
            const V crossing = mix(previous, b.p, previous.y / (previous.y - b.p.y));
            if (std::abs(crossing.x) < Post) arc.clearance = crossing.z - Net - Radius;
        }
    }
    arc.bladeError = std::abs(distance(start.p, r.blade) - Radius);
    arc.endpointError = distance(arc.curve.back().p, r.landing + V{0.,0.,Radius});
    for (const auto& sample : r.observations) {
        const double u = sample.seconds / r.duration * segments;
        const int i = std::min(segments-1, static_cast<int>(u));
        const V p = mix(arc.curve[i].p, arc.curve[i+1].p, u - i);
        arc.sampleError = std::max(arc.sampleError, distance(p, sample.centre));
    }

    // The independent prediction uses neither the recorded bounce time nor
    // the observed landing point. Let the engine detect the first impact.
    Exchange shot;
    shot.start(start, Home, false);
    while (shot.end == Live && !shot.offered() && shot.age < 1.25) shot.step();
    if (shot.end != Live || !shot.offered() || shot.kiss)
        throw std::runtime_error("Could not reproduce a clean landing");
    arc.predictedLanding = shot.landing - V{0.,0.,Radius};
    arc.predictionError = distance(arc.predictedLanding, r.landing);
    return arc;
}
}  // namespace replay
