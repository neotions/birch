#pragma once

#include "birch/path.hpp"
#include "birch/world_play.hpp"

#include <chrono>
#include <fstream>
#include <iomanip>

namespace birch::app {

// Stream to disk so a long session needs no in-memory trace buffer.
struct TraceTerrainVisuals {
    int distance_m{}, detail_radius{};
    std::size_t workers{}, far_patches{}, far_bytes{}, transition_bytes{};
};

class WorldTrace {
  public:
    [[nodiscard]] bool active() const {
        return file_.is_open();
    }
    [[nodiscard]] const std::filesystem::path &path() const {
        return path_;
    }
    [[nodiscard]] unsigned markers() const {
        return markers_;
    }

    void start(std::filesystem::path path) {
        if (active())
            throw std::logic_error("A World trace is already active");
        if (path.empty() || std::filesystem::exists(path))
            throw std::runtime_error("Choose a new World trace file");
        if (path.has_parent_path())
            std::filesystem::create_directories(path.parent_path());
        file_.clear();
        file_.open(path, std::ios::binary);
        if (!file_)
            throw std::runtime_error("Could not open the World trace file");
        path_ = std::filesystem::absolute(path);
        started_ = Clock::now();
        markers_ = 0;
        file_ << "event,marker,elapsed_ms,frame,simulation_tick,mode,ready,grounded,x_m,y_m,z_m,"
                 "aim_x,aim_y,aim_z,fov_deg,frame_ms,commit_ms,columns,pending_jobs,pending_bytes,"
                 "cpu_bytes,gpu_bytes,collision_stalls,loaded_columns,retired_columns,"
                 "garden_half0_stage,garden_half1_stage,render_distance_m,detail_radius,workers,"
                 "far_patches,far_bytes,transition_bytes,hover_name,hover_detail\n"
              << std::fixed << std::setprecision(3);
    }

    void stop() {
        file_.close();
        if (!file_)
            throw std::runtime_error("Could not finish writing the World trace");
    }

    void frame(bool marker, bool mini, int frame, float ms, float fov, Vec3 aim,
               const WorldPlay &play, const ColumnRuntimeStats &stats,
               const std::optional<WorldAim> &hover, TraceTerrainVisuals visual = {}) {
        if (!active())
            return;
        const auto elapsed =
            std::chrono::duration<double, std::milli>(Clock::now() - started_).count();
        const auto p = play.position();
        file_ << (marker ? "mark" : "frame") << ',' << (marker ? ++markers_ : 0) << ',' << elapsed
              << ',' << frame << ',' << play.time() << ','
              << (play.definition().amplified()        ? "xtreme"
                  : play.definition().mountain_vista() ? "mountain_vista"
                  : mini                              ? "mini"
                                                      : "world")
              << ',' << play.ready() << ',' << play.grounded() << ',' << p.x << ',' << p.y << ','
              << p.z << ',' << aim.x << ',' << aim.y << ',' << aim.z << ',' << fov << ',' << ms
              << ',' << stats.last_commit_ms << ',' << stats.resident_columns << ','
              << stats.pending_jobs << ',' << stats.pending_bytes << ',' << stats.resident_bytes
              << ',' << stats.gpu_bytes << ',' << stats.collision_stalls << ','
              << stats.loaded_columns << ',' << stats.retired_columns << ','
              << play.garden().stage(0, 0) << ',' << play.garden().stage(1, 0) << ','
              << visual.distance_m << ',' << visual.detail_radius << ',' << visual.workers << ','
              << visual.far_patches << ',' << visual.far_bytes << ',' << visual.transition_bytes << ',';
        field(hover ? hover->name : std::string_view{});
        file_ << ',';
        field(hover ? std::string_view{hover->detail} : std::string_view{});
        file_ << '\n';
        if (marker)
            file_.flush();
        if (!file_) {
            file_.close();
            throw std::runtime_error("World trace write failed");
        }
    }

  private:
    using Clock = std::chrono::steady_clock;
    void field(std::string_view text) {
        file_ << '"';
        for (const char c : text) {
            if (c == '"')
                file_ << '"';
            file_ << c;
        }
        file_ << '"';
    }

    std::ofstream file_;
    std::filesystem::path path_;
    Clock::time_point started_{};
    unsigned markers_{};
};

} // namespace birch::app
