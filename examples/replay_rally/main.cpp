#include "replay.hpp"

#include <iomanip>
#include <iostream>
#include <string_view>

namespace fs = std::filesystem;
using replay::Arc;
using replay::Shot;

namespace {
fs::path fixtures(const fs::path& executable) {
    const auto folder = fs::absolute(executable).parent_path();
    for (const auto& dir : {folder / "rally-data", folder.parent_path() / "rally-data",
                             fs::path("examples/replay_rally/data")}) {
        if (fs::is_regular_file(dir / "shots.csv")) return dir;
    }
    throw std::runtime_error("Pass the directory containing shots.csv and samples.csv");
}

void csv(const Shot& r, const Arc& a) {
    for (int i = 0; i <= replay::segments; ++i) {
        const auto& b = a.curve[i];
        std::cout << r.id << ',' << r.stroke << ',' << i << ',' << r.duration*i/replay::segments
                  << ',' << b.p.x << ',' << b.p.y << ',' << b.p.z
                  << ',' << b.v.x << ',' << b.v.y << ',' << b.v.z
                  << ',' << b.w.x << ',' << b.w.y << ',' << b.w.z << '\n';
    }
}

void metrics(const Shot& r, const Arc& a) {
    std::cout << r.id << ',' << r.stroke << ',' << r.observations.size() << ','
              << a.speed << ',' << a.peak << ',' << a.clearance << ','
              << a.bladeError << ',' << a.endpointError << ',' << a.sampleError << ','
              << a.predictedLanding.x << ',' << a.predictedLanding.y << ',' << a.predictionError << '\n';
}

void report(const Shot& r, const Arc& a) {
    std::cout << std::setw(3) << r.id << "  " << std::left << std::setw(6) << r.stroke << std::right
              << std::setw(9) << a.speed << std::setw(10) << a.clearance*1000.
              << std::setw(10) << a.predictedLanding.x << std::setw(9) << a.predictedLanding.y
              << std::setw(12) << a.predictionError*1000.
              << std::setw(12) << a.sampleError*1000. << '\n';
}
}  // namespace

int main(int argc, char* argv[]) try {
    enum Format { Human, Frames, Metrics } format = Human;
    fs::path directory;
    std::string only;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--help") {
            std::cout << "Usage: replay_rally [data_directory] [--id 35] [--csv | --metrics]\n"
                         "Read shots.csv and samples.csv. Validate and reconstruct returns.\n";
            return 0;
        }
        if (arg == "--csv" && format == Human) format = Frames;
        else if (arg == "--metrics" && format == Human) format = Metrics;
        else if (arg == "--id" && only.empty() && i+1 < argc) {
            only = argv[++i];
            if (only.empty()) throw std::invalid_argument("Expected an event ID");
        } else if (!arg.empty() && arg.front() != '-' && directory.empty()) directory = argv[i];
        else throw std::invalid_argument("Invalid option: " + std::string(arg));
    }

    const auto records = replay::load(directory.empty() ? fixtures(argv[0]) : directory);
    std::vector<Arc> arcs;
    for (const auto& r : records) {
        if (!only.empty() && only != std::to_string(r.id)) continue;
        auto a = replay::reconstruct(r);
        if (!a.passes()) {
            std::cerr << "Event " << r.id << " outside tolerance (mm). Net " << 1000.*a.clearance
                      << ", blade " << 1000.*a.bladeError << ", endpoint " << 1000.*a.endpointError
                      << ", sampled position " << 1000.*a.sampleError
                      << ", predicted landing " << 1000.*a.predictionError << '\n';
            return 1;
        }
        arcs.push_back(a);
    }
    if (arcs.empty()) throw std::invalid_argument("No matching shot");
    std::cout << std::setprecision(12);
    if (format == Frames) {
        std::cout << "id,stroke,frame,t_s,x_m,y_m,z_m,vx_m_s,vy_m_s,vz_m_s,wx_rad_s,wy_rad_s,wz_rad_s\n";
    } else if (format == Metrics) {
        std::cout << "id,stroke,samples,speed_m_s,peak_z_m,clearance_m,blade_error_m,endpoint_error_m,"
                     "max_sample_error_m,predicted_x_m,predicted_y_m,prediction_error_m\n";
    } else {
        std::cout << " ID  stroke    m/s   net(mm)      x(m)     y(m)   miss(mm)  sample(mm)\n"
                  << std::fixed << std::setprecision(3);
    }
    size_t index = 0;
    for (const auto& r : records) {
        if (!only.empty() && only != std::to_string(r.id)) continue;
        const auto& a = arcs.at(index++);
        if (format == Frames) csv(r,a);
        else if (format == Metrics) metrics(r,a);
        else report(r,a);
    }
    if (format == Human) std::cout << "Verified " << arcs.size() << " return(s).\n";
    if (!std::cout.flush()) throw std::runtime_error("Output write failed");
    return 0;
} catch (const std::exception& e) {
    std::cerr << "replay_rally: " << e.what() << '\n';
    return 1;
}
