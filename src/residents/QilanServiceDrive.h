// SPDX-License-Identifier: Apache-2.0
// MirrorLife service route. World positions are centimetres, angles are degrees.
// The visibility, contact and input adapters live outside this state machine.
#pragma once

#include <algorithm>
#include <cmath>

namespace QService
{
struct FPoint
{
    double X, Y;
};

struct Drive
{
    // Change these waypoints to lay out another route. Start and end at the dock.
    static constexpr FPoint Stops[] = {
        {2656.7,336.5}, {2550.,336.5}, {2550.,565.7}, {2516.9,565.7}, {2516.9,390.8},
        {2587.4,390.8}, {2587.4,563.2}, {2550.,563.2}, {2550.,336.5}, {2656.7,336.5}
    };
    static constexpr int Last = int(sizeof(Stops) / sizeof(Stops[0])) - 1;
    static_assert(Last >= 1 && Stops[0].X == Stops[Last].X && Stops[0].Y == Stops[Last].Y);

    double X = Stops[0].X, Y = Stops[0].Y, Angle = 90.;
    double Velocity = 0., Travel = 0., Brush = 0., Held = 0.;
    int Target = 0;
    bool Running = false, Back = false, Sensor = false, Pause = false;

    static double Align(double degrees) { return std::remainder(degrees, 360.); }
    static double Limit(double value, double limit)
    {
        return (std::max)(-limit, (std::min)(limit, value));
    }

    // First press starts the route. The next press reverses along the path
    // already traversed. While returning, each press toggles the pause state.
    void Toggle()
    {
        if (!Running)
        {
            Running = true;
            Back = false;
            Target = 1;
            Travel = 0.;
            Pause = false;
        }
        else if (!Back)
        {
            Back = true;
            Target = (std::max)(0, Target - 1);
            Velocity = 0.;
        }
        else
        {
            Pause = !Pause;
        }
    }

    // CanMove(next_x, next_y, direction_x, direction_y) gates each substep.
    // Return false to stop at an obstacle. A sustained block triggers recall.
    template<class SensorFn>
    void Advance(double dt, SensorFn CanMove)
    {
        if (!Running || !(dt > 0.) || !std::isfinite(dt)) return;
        const double bounded = (std::min)(dt, .2);
        const int steps = 1 + int(100. * bounded);
        const double step = bounded / steps;
        for (int i = 0; Running && i < steps; ++i)
        {
            const double dx = Stops[Target].X - X;
            const double dy = Stops[Target].Y - Y;
            const double dist = std::sqrt(dx * dx + dy * dy);
            const bool dock = Back ? Target == 0 : Target == Last;
            if (dist < .00001)
            {
                X = Stops[Target].X;
                Y = Stops[Target].Y;
                Velocity = 0.;
                if (dock)
                {
                    *this = Drive{};
                    return;
                }
                Target += Back ? -1 : 1;
                continue;
            }
            if (Pause)
            {
                Velocity = 0.;
                continue;
            }
            const double heading = dock ? 90. : std::atan2(dy, dx) * 57.2957795131 - 90.;
            const double error = Align(heading - Angle);
            Angle = Align(Angle + Limit(error, step * 107.));
            if (std::abs(error) > .21)
            {
                Velocity = 0.;
                continue;
            }
            const double peak = dock ? 16.9 : 27.8;
            const double goal = (std::min)(peak, std::sqrt(dist * 129.));
            Velocity += Limit(goal - Velocity, step * 71.);
            const double ds = (std::min)(dist, step * Velocity);
            const double nx = X + ds * dx / dist;
            const double ny = Y + ds * dy / dist;
            Sensor = !CanMove(nx, ny, dx / dist, dy / dist);
            if (Sensor)
            {
                Velocity = 0.;
                Held += step;
                if (!Back && Held >= 3.2)
                {
                    Toggle();
                    Held = 0.;
                }
                continue;
            }
            X = nx;
            Y = ny;
            Travel += ds;
            Held = 0.;
            Brush = Align(Brush + step * 671.);
        }
    }
};
} // namespace QService
