// SPDX-License-Identifier: Apache-2.0
// Build with CMake or compile directly with C++17 and -I src/residents.
// clean_run --csv route.csv
// clean_run --obstacle
// clean_run --recall
#include "QilanServiceDrive.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
enum class Mode { Clear, Obstacle, Recall };

struct Summary
{
    int frame = 0;
    bool blocked = false, returning = false, paused = false;
    double distance = 0.;
};

void check(bool valid, const char* reason)
{
    if (!valid) throw std::runtime_error(reason);
}

Summary run(Mode mode, std::ostream* csv = nullptr)
{
    constexpr int hz = 60;
    QService::Drive d;
    Summary result;
    d.Toggle();
    if (csv)
    {
        *csv << "frame,x_cm,y_cm,heading_deg,brush_deg,running,target\n"
             << std::fixed << std::setprecision(9);
    }

    for (int frame = 0; frame <= 180 * hz; ++frame)
    {
        if (csv)
        {
            *csv << frame << ',' << d.X << ',' << d.Y << ',' << d.Angle << ','
                 << d.Brush << ',' << int(d.Running) << ',' << d.Target << '\n';
        }
        if (!d.Running)
        {
            result.frame = frame;
            check(d.X == d.Stops[0].X && d.Y == d.Stops[0].Y, "route did not end at dock");
            return result;
        }

        if (mode == Mode::Recall && (frame == 8 * hz || frame == 10 * hz || frame == 11 * hz))
        {
            d.Toggle(); // Recall mid-leg, pause for one second, then continue home.
        }
        const double x = d.X, y = d.Y;
        const bool paused = d.Pause;
        d.Advance(1. / hz, [mode](double nx, double ny, double, double) {
            // A fixed obstacle on the second leg. The 22 cm clearance includes
            // the robot's radius. The same test applies on the way back.
            return mode != Mode::Obstacle || std::hypot(nx - 2550., ny - 450.) >= 22.;
        });
        if (paused)
        {
            check(x == d.X && y == d.Y, "paused cleaner moved");
            result.paused = true;
        }
        result.distance += std::hypot(d.X - x, d.Y - y);
        result.blocked |= d.Sensor;
        result.returning |= d.Back;
    }
    throw std::runtime_error("route exceeded 180 seconds");
}

void selfTest()
{
    const auto clear = run(Mode::Clear);
    check(clear.frame == 3256 && !clear.blocked && !clear.returning, "clear path changed");
    const auto blocked = run(Mode::Obstacle);
    check(blocked.blocked && blocked.returning && blocked.distance < clear.distance,
          "blocked path did not trigger recall");
    const auto recall = run(Mode::Recall);
    check(recall.paused && recall.returning && !recall.blocked && recall.distance < clear.distance,
          "manual recall failed");
    std::cout << "Passed clear route, obstacle recall, pause and resume.\n";
}
} // namespace

int main(int argc, char** argv)
{
    try
    {
        Mode mode = Mode::Clear;
        std::string path;
        if (argc == 2 && std::string(argv[1]) == "--self-test")
        {
            selfTest();
            return 0;
        }
        for (int i = 1; i < argc; ++i)
        {
            const std::string arg = argv[i];
            if (arg == "--obstacle" && mode == Mode::Clear) mode = Mode::Obstacle;
            else if (arg == "--recall" && mode == Mode::Clear) mode = Mode::Recall;
            else if (arg == "--csv" && i + 1 < argc && path.empty()) path = argv[++i];
            else
            {
                std::cerr << "Usage: clean_run [--obstacle | --recall] [--csv NEW_FILE]\n"
                             "       clean_run --self-test\n";
                return 2;
            }
        }
        std::ofstream csv;
        if (!path.empty())
        {
            check(!std::filesystem::exists(path), "output exists, choose a new file");
            csv.open(path, std::ios::binary);
            check(csv.is_open(), "unable to open output");
        }
        const auto summary = run(mode, path.empty() ? nullptr : &csv);
        if (csv.is_open())
        {
            csv.close();
            check(!csv.fail(), "unable to save CSV");
        }
        std::cout << "Docked at frame " << summary.frame << " | " << summary.distance / 100.
                  << " m | obstacle " << summary.blocked << " | recall " << summary.returning << '\n';
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
