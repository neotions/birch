#pragma once

#include "../games/birch_demo/demo_worlds.hpp"
#include "replica_trace.hpp"

#include "birch/path.hpp"
#include "birch/render.hpp"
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

// On Windows these provide an independent CPU-scheduled signal and a raw
// QPC anchor for correlation with an OS/GPU capture. Zero means unavailable.
struct TraceThreadSample {
    std::uint64_t qpc{}, qpc_hz{}, cycles{}, cpu_100ns{};
    unsigned long pid{}, tid{};
};
struct TraceFrameTiming {
    double pump_ms{}, distant_lod_ms{}, draw_ms{}, frame_work_ms{};
    RenderFrameTiming render{};
    // Top-level wall phases partition frame_work_ms. Lower-level scopes overlap.
    double events_ms{}, first_pump_ms{}, setup_ms{}, simulation_ms{}, audio_ms{}, bookkeeping_ms{};
    double scene_ms{}, entities_ms{}, hover_ms{}, hud_ms{}, tail_ms{}, previous_pace_ms{};
    double mount_step_ms{}, world_tick_ms{}, map_ms{};
    double distant_patch_ms{}, distant_bridge_ms{};
    std::string_view mode_override{}; // Known CSV-safe ID supplied by the native host.
    TraceThreadSample thread{};
    ColumnQueueSnapshot queue{};
    unsigned events{}, ticks{}, pumps{};
    std::size_t figures{}, scene_vertices{}, hud_vertices{};
    int width{}, height{}, msaa{}, fps_cap{};
    bool paused{}, focused{}, diagnostics{}, sky_window{}, mounted{}, aircraft_blocked{};
    float aircraft_speed{}, aircraft_throttle{};
    Vec3 camera{};
    float input_forward{}, input_right{}, look_dx{}, look_dy{};
    unsigned primary_down{}, primary_up{};
    double last_primary_down_ms{-1}, pose_sample_ms{-1}, snapshot_age_ms{-1}, snapshot_poll_ms{};
    ReplicaTrace replica{};
    int held_kind{-1};
    Vec3 hand_position{}, hand_angles{};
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
        last_write_ms_ = 0;
        file_ << "event,marker,elapsed_ms,frame,simulation_tick,mode,ready,grounded,x_m,y_m,z_m,"
                 "aim_x,aim_y,aim_z,fov_deg,frame_ms,commit_ms,columns,pending_jobs,pending_bytes,"
                 "cpu_bytes,gpu_bytes,collision_stalls,loaded_columns,retired_columns,"
                 "garden_half0_stage,garden_half1_stage,render_distance_m,detail_radius,workers,"
                 "far_patches,far_bytes,transition_bytes,hover_name,hover_detail,"
                 "frame_work_ms,terrain_pump_ms,distant_lod_ms,terrain_upload_ms,"
                 "terrain_fence_wait_ms,terrain_upload_bytes,draw_ms,swapchain_wait_ms,"
                 "frame_fence_wait_ms,submit_ms,previous_trace_write_ms,worker_sample_total_ms,"
                 "worker_mesh_total_ms,worker_pack_total_ms,stale_results,"
                 "events_ms,first_pump_ms,setup_ms,simulation_ms,audio_ms,bookkeeping_ms,scene_ms,"
                 "entities_ms,hover_ms,hud_ms,tail_ms,previous_pace_ms,mount_step_ms,world_tick_ms,map_ms,"
                 "event_count,ticks_this_frame,pumps_this_frame,figures,scene_vertices,hud_vertices,"
                 "width,height,msaa,fps_cap,paused,focused,f3,sky_window,mounted,aircraft_blocked,"
                 "aircraft_speed,aircraft_throttle,camera_x,camera_y,camera_z,"
                 "qpc,qpc_hz,pid,tid,main_thread_cycles_total,main_thread_cpu_100ns_total,"
                 "queue_queued,queue_working,queue_done,queue_staged,worker_accepted_total,"
                 "worker_pin_total_ms,worker_read_total_ms,worker_decode_total_ms,"
                 "worker_pack_bytes_total,worker_cache_hits_total,worker_cache_misses_total,"
                 "distant_patch_ms,distant_bridge_ms,input_forward,input_right,look_dx,look_dy,"
                 "primary_down,primary_up,last_primary_down_ms,pose_sample_ms,snapshot_count,"
                 "presented_host_tick,snapshot_poll_ms,snapshot_age_ms,ack_motion,peer_id,"
                 "peer_x,peer_y,peer_z,peer_yaw,held_kind,hand_x,hand_y,hand_z,hand_pitch,hand_yaw,hand_roll,"
                 "prediction_corrections,unacked_inputs,pressure_evictions,pressure_deferrals,warmup_visual_radius\n"
              << std::fixed << std::setprecision(3);
    }

    [[nodiscard]] double elapsed_ms(std::chrono::steady_clock::time_point time) const {
        return std::chrono::duration<double, std::milli>(time - started_).count();
    }

    void stop() {
        file_.close();
        if (!file_)
            throw std::runtime_error("Could not finish writing the World trace");
    }

    void frame(bool marker, bool mini, int frame, float ms, float fov, Vec3 aim,
               const WorldPlay &play, const ColumnRuntimeStats &stats,
               const std::optional<WorldAim> &hover, TraceTerrainVisuals visual, TraceFrameTiming timing) {
        if (!active())
            return;
        const auto write_start = Clock::now();
        const auto elapsed =
            std::chrono::duration<double, std::milli>(write_start - started_).count();
        const auto p = play.position();
        const auto peer = timing.replica.peer.value_or(ReplicaTrace::Body{});
        file_ << (marker ? "mark" : "frame") << ',' << (marker ? ++markers_ : 0) << ',' << elapsed
              << ',' << frame << ',' << play.time() << ','
              << (!timing.mode_override.empty() ? timing.mode_override
                  : birch_demo::is_xtreme(play.definition()) ? "xtreme"
                  : birch_demo::is_vista(play.definition()) ? "mountain_vista"
                  : mini ? "mini" : "world")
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
        file_ << ',' << timing.frame_work_ms << ',' << timing.pump_ms << ','
              << timing.distant_lod_ms << ',' << timing.render.terrain_upload_ms << ','
              << timing.render.terrain_fence_wait_ms << ',' << timing.render.terrain_upload_bytes
              << ',' << timing.draw_ms << ',' << timing.render.swapchain_wait_ms << ','
              << timing.render.frame_fence_wait_ms << ',' << timing.render.submit_ms << ','
              << last_write_ms_ << ',' << stats.sample_ms << ',' << stats.mesh_ms << ','
              << stats.packing_ms << ',' << stats.stale_results
              << ',' << timing.events_ms << ',' << timing.first_pump_ms << ',' << timing.setup_ms << ',' << timing.simulation_ms
              << ',' << timing.audio_ms << ',' << timing.bookkeeping_ms << ',' << timing.scene_ms
              << ',' << timing.entities_ms << ',' << timing.hover_ms << ',' << timing.hud_ms
              << ',' << timing.tail_ms << ',' << timing.previous_pace_ms << ',' << timing.mount_step_ms
              << ',' << timing.world_tick_ms << ',' << timing.map_ms << ',' << timing.events
              << ',' << timing.ticks << ',' << timing.pumps << ',' << timing.figures
              << ',' << timing.scene_vertices << ',' << timing.hud_vertices << ',' << timing.width
              << ',' << timing.height << ',' << timing.msaa << ',' << timing.fps_cap
              << ',' << timing.paused << ',' << timing.focused << ',' << timing.diagnostics
              << ',' << timing.sky_window << ',' << timing.mounted << ',' << timing.aircraft_blocked
              << ',' << timing.aircraft_speed << ',' << timing.aircraft_throttle << ',' << timing.camera.x
              << ',' << timing.camera.y << ',' << timing.camera.z << ',' << timing.thread.qpc
              << ',' << timing.thread.qpc_hz << ',' << timing.thread.pid << ',' << timing.thread.tid
              << ',' << timing.thread.cycles << ',' << timing.thread.cpu_100ns
              << ',' << timing.queue.queued << ',' << timing.queue.working << ',' << timing.queue.done
              << ',' << timing.queue.staged << ',' << stats.accepted_results
              << ',' << stats.packed_source_total.pin_ms << ',' << stats.packed_source_total.read_ms
              << ',' << stats.packed_source_total.decode_ms << ',' << stats.packed_source_total.encoded_bytes
              << ',' << stats.packed_source_total.cache_hits << ',' << stats.packed_source_total.cache_misses
              << ',' << timing.distant_patch_ms << ',' << timing.distant_bridge_ms
              << ',' << timing.input_forward << ',' << timing.input_right << ',' << timing.look_dx << ',' << timing.look_dy
              << ',' << timing.primary_down << ',' << timing.primary_up << ',' << timing.last_primary_down_ms
              << ',' << timing.pose_sample_ms << ',' << timing.replica.receivedCount << ',' << timing.replica.presentedTick
              << ',' << timing.snapshot_poll_ms << ',' << timing.snapshot_age_ms << ',' << timing.replica.acknowledgedMotion
              << ',' << peer.actor << ',' << peer.feet.x << ',' << peer.feet.y << ',' << peer.feet.z << ',' << peer.yaw
              << ',' << timing.held_kind << ',' << timing.hand_position.x << ',' << timing.hand_position.y
              << ',' << timing.hand_position.z << ',' << timing.hand_angles.x << ',' << timing.hand_angles.y
              << ',' << timing.hand_angles.z << ',' << timing.replica.corrections << ','
              << timing.replica.unacked << ',' << stats.pressure_evictions << ','
              << stats.pressure_deferrals << ',' << stats.warmup_visual_radius << '\n';
        if (marker)
            file_.flush();
        if (!file_) {
            file_.close();
            throw std::runtime_error("World trace write failed");
        }
        // Report this row's synchronous serialization/flush cost on the next row.
        last_write_ms_ = std::chrono::duration<double, std::milli>(Clock::now() - write_start).count();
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
    double last_write_ms_{};
};

} // namespace birch::app
