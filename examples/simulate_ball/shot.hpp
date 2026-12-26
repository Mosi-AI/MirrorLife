#pragma once

#include "QilanRallyBrush.h"

#include <optional>
#include <stdexcept>

namespace experiment {
using namespace QRally;
using Brush::Stroke;
inline constexpr double pi = 3.14159265358979323846;

inline const char* name(Stroke s) {
    switch (s) {
        case Stroke::Normal: return "normal";
        case Stroke::Loop: return "loop";
        case Stroke::Chop: return "chop";
    }
    throw std::invalid_argument("Unknown stroke");
}

// Generate the incoming ball through the game's serve, bounce and return logic.
// Each policy sees the same approach. Stop once the player arms the third hit.
inline Swing prepare(Stroke style) {
    Match m;
    m.homeHandVisible = true;
    m.occupy(true);
    if (!m.cue({0.,.48})) throw std::runtime_error("Cannot serve");
    for (int i = 0; i < 2400 && m.flying(); ++i) {
        m.tick(Interval);
        if (m.canTap() && m.timeLeft() <= .24) {
            Stroke used{};
            if (!Brush::cue(m, {0.,.44}, style, &used) || used != style)
                throw std::runtime_error("Requested shot is unavailable");
            return m.swing;
        }
    }
    throw std::runtime_error("Expected a return within four seconds");
}

struct Trial {
    Ball incoming{}, outgoing{};
    Exchange flight{};
    bool hit = false;
    const char* outcome() const {
        if (!hit) return "miss";
        if (flight.offered()) return flight.kiss ? "net-in" : "in";
        if (flight.kiss || flight.end == NetBall) return "net";
        return flight.end == HomeHalf ? "home" : "out";
    }
};

// A controlled change AT contact. Tilt the face upward around its horizontal
// tangent. Keep the same material point, surface velocity and incoming centre.
inline Trial run(Swing plan, double angleDeg,
                 std::optional<double> spinRps = std::nullopt) {
    Trial t;
    const Gate& g = plan.gate;
    t.incoming = {g.p, g.v, g.w};
    if (spinRps) t.incoming.w.x = *spinRps * 2.*pi;
    const V n = plan.impact.normal;
    const V axis = unit({n.y,-n.x,0.});
    const double angle = angleDeg * pi / 180.;
    const auto rotate = [&](V v) {
        return v*std::cos(angle) + axis.cross(v)*std::sin(angle)
             + axis*(axis.dot(v)*(1.-std::cos(angle)));
    };
    plan.impact.normal = rotate(n);
    plan.impact.handle = rotate(plan.impact.handle);
    plan.impact.p = g.p + rotate(plan.impact.p - g.p);
    t.outgoing = t.incoming;
    t.hit = plan.meets(t.incoming, plan.impact) &&
            t.outgoing.strike(plan.impact.normal, plan.surface(), plan.offset(g.p));
    if (!t.hit) return t;

    t.flight.start(t.outgoing, Home, false);
    while (t.flight.end == Live && !t.flight.offered() && t.flight.age < 2.) t.flight.step();
    return t;
}
}  // namespace experiment
