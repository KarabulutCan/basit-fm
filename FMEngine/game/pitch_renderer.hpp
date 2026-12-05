#pragma once
#include "match_state.hpp"
#include <render/renderer2d.hpp>
#include <assets.hpp>
#include <vector>

namespace fm {
class PitchRenderer {
public:
    explicit PitchRenderer(assets::Cache<std::vector<Vertex>>& assets);
    PitchRenderer(const PitchRenderer&) = delete;
    PitchRenderer& operator=(const PitchRenderer&) = delete;
    void draw(const MatchState& state, int width, int height);
    void draw(const MatchState& state,Viewport region,int framebufferHeight);
    static Point playerPixel(Point world,Viewport region);
    static int pickPlayer(const MatchState& state, Point pixels, int width, int height);

private:
    std::array<Point,2*teamSize> lastPosition_{};
    std::array<float,2*teamSize> stride_{},stepLength_{};
    std::optional<std::uint32_t> lastTick_;
    Phase lastPhase_{};
    std::array<unsigned,2> lastScore_{};
    Renderer2D renderer_;
    std::vector<Vertex> vertices_;
    std::shared_ptr<const std::vector<Vertex>> pitch_;
};
} // namespace fm
