#include "shot.hpp"

#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

using experiment::Stroke;

namespace {
void usage() {
    std::cout << "Usage: simulate_ball [--stroke normal|loop|chop] [--angle degrees]\n"
                 "                     [--spin-rps incoming_x] [--csv]\n"
                 "Tilt opens the paddle toward +Z. Spin is signed around table +X.\n"
                 "Defaults: every style at -2, 0, +2 degrees, original incoming spin.\n";
}

double number(const std::string& text, double bound) {
    std::istringstream in(text);
    double value{};
    if (!(in >> std::noskipws >> value) || !in.eof() ||
        !std::isfinite(value) || std::abs(value) > bound)
        throw std::invalid_argument("Expected a number within +/-" + std::to_string(bound));
    return value;
}

void show(Stroke style, double angle, const experiment::Trial& t, bool csv) {
    const auto& flight = t.flight;
    const double before = t.incoming.w.x/(2.*experiment::pi);
    const double after = t.outgoing.w.x/(2.*experiment::pi);
    const double net = flight.height - QRally::Net - QRally::Radius;
    if (csv) {
        std::cout << experiment::name(style) << ',' << angle << ',' << before << ',';
        if (t.hit) std::cout << after;
        std::cout << ',' << t.outcome() << ',';
        if (flight.crossed) std::cout << net;
        std::cout << ',';
        if (flight.offered()) std::cout << flight.landing.x << ',' << flight.landing.y;
        else std::cout << ',';
        std::cout << '\n';
    } else {
        std::cout << std::left << std::setw(7) << experiment::name(style) << std::right
                  << std::setw(8) << angle << std::setw(10) << before;
        if (t.hit) std::cout << std::setw(10) << after;
        else std::cout << std::setw(10) << "-";
        std::cout << std::setw(9) << t.outcome();
        if (flight.crossed) std::cout << std::setw(10) << net*1000.;
        else std::cout << std::setw(10) << "-";
        if (flight.offered()) std::cout << std::setw(10) << flight.landing.x
                                        << std::setw(10) << flight.landing.y;
        std::cout << '\n';
    }
}
}  // namespace

int main(int argc, char* argv[]) try {
    std::optional<Stroke> stroke;
    std::optional<double> angle, spin;
    bool csv = false;
    for (int i = 1; i < argc; ++i) {
        const std::string option = argv[i];
        if (option == "--help") { usage(); return 0; }
        if (option == "--csv") { csv = true; continue; }
        if (++i == argc) throw std::invalid_argument("Missing value for " + option);
        const std::string arg = argv[i];
        if (option == "--angle") angle = number(arg, 30.);
        else if (option == "--spin-rps") spin = number(arg, 150.);
        else if (option == "--stroke") {
            if (arg == "normal") stroke = Stroke::Normal;
            else if (arg == "loop") stroke = Stroke::Loop;
            else if (arg == "chop") stroke = Stroke::Chop;
            else throw std::invalid_argument("Unknown stroke " + arg);
        } else throw std::invalid_argument("Unknown option " + option);
    }

    if (csv) {
        std::cout << "stroke,angle_deg,in_x_rps,out_x_rps,result,clearance_m,x_m,y_m\n"
                  << std::setprecision(12);
    } else {
        std::cout << "stroke      deg   in(rps)  out(rps)   result   net(mm)      x(m)      y(m)\n"
                  << std::fixed << std::setprecision(3);
    }
    for (auto style : {Stroke::Normal, Stroke::Loop, Stroke::Chop}) {
        if (stroke && style != *stroke) continue;
        const auto swing = experiment::prepare(style);
        if (angle) show(style,*angle,experiment::run(swing,*angle,spin),csv);
        else for (double delta : {-2., 0., 2.})
            show(style,delta,experiment::run(swing,delta,spin),csv);
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << "simulate_ball: " << e.what() << '\n';
    usage();
    return 1;
}
