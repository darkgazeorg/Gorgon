#include "Renderer.h"

#include <algorithm>
#include <cmath>

namespace GridExplorer {

    namespace {
        constexpr float Sqrt3 = 1.7320508f;

        bool PointInPointyHex(float px, float py, float r) {
            px = std::fabs(px);
            py = std::fabs(py);
            const float hw = Sqrt3 * 0.5f * r;
            if(px > hw || py > r) return false;
            return (hw * py + 0.5f * r * px) <= (hw * r);
        }

        bool PointInFlatHex(float px, float py, float r) {
            return PointInPointyHex(py, px, r);
        }

        Graphics::RGBA HeatColor(float t) {
            t = std::clamp(t, 0.0f, 1.0f);
            if(t < 0.5f) {
                float u = t * 2.0f;
                return Graphics::RGBA(
                    uint8_t(36 + u * 180),
                    uint8_t(84 + u * 140),
                    uint8_t(196 - u * 110),
                    255
                );
            }
            float u = (t - 0.5f) * 2.0f;
            return Graphics::RGBA(
                uint8_t(216 + u * 30),
                uint8_t(224 - u * 164),
                uint8_t(86 - u * 56),
                255
            );
        }
    }

    GridRenderer::GridRenderer() {
        highlightPattern = Graphics::Bitmap({32, 32}, Graphics::ColorMode::RGBA);
        highlightPattern.ForAllPixels([&](int x, int y) {
            if(x == 0 || y == 0 || x == 31 || y == 31)
                highlightPattern.SetRGBAAt(x, y, {12, 88, 178, 220});
            else if(((x / 4) + (y / 4)) % 2 == 0)
                highlightPattern.SetRGBAAt(x, y, {64, 156, 255, 115});
            else
                highlightPattern.SetRGBAAt(x, y, {255, 255, 255, 45});
        });
        highlightPattern.Prepare();

        secondaryPattern = Graphics::Bitmap({32, 32}, Graphics::ColorMode::RGBA);
        secondaryPattern.ForAllPixels([&](int x, int y) {
            if(x == 0 || y == 0 || x == 31 || y == 31)
                secondaryPattern.SetRGBAAt(x, y, {212, 110, 12, 230});
            else if((x + y) % 8 < 3)
                secondaryPattern.SetRGBAAt(x, y, {255, 168, 42, 120});
            else
                secondaryPattern.SetRGBAAt(x, y, {0, 0, 0, 0});
        });
        secondaryPattern.Prepare();
    }

    void GridRenderer::rebuildHexBitmaps(int radius, bool flat) {
        if(cachedHexRadius == radius && cachedHexFlat == flat) return;
        cachedHexRadius = radius;
        cachedHexFlat   = flat;

        const float r = float(radius);
        const int bw = flat ? int(std::ceil(r * 2.0f)) + 2 : int(std::ceil(Sqrt3 * r)) + 2;
        const int bh = flat ? int(std::ceil(Sqrt3 * r)) + 2 : int(std::ceil(r * 2.0f)) + 2;
        const float cx = bw * 0.5f;
        const float cy = bh * 0.5f;

        hexFill      = Graphics::Bitmap({bw, bh}, Graphics::ColorMode::RGBA);
        hexHighlight = Graphics::Bitmap({bw, bh}, Graphics::ColorMode::RGBA);
        hexSecondary = Graphics::Bitmap({bw, bh}, Graphics::ColorMode::RGBA);

        auto inside = [&](float x, float y, float rr) {
            return flat ? PointInFlatHex(x, y, rr) : PointInPointyHex(x, y, rr);
        };

        for(int y = 0; y < bh; ++y) {
            for(int x = 0; x < bw; ++x) {
                float dx = (x + 0.5f) - cx;
                float dy = (y + 0.5f) - cy;
                bool inOuter = inside(dx, dy, r - 0.5f);
                bool inInner = inside(dx, dy, r - 2.0f);

                if(!inOuter) {
                    hexFill.SetRGBAAt(x, y, {0, 0, 0, 0});
                    hexHighlight.SetRGBAAt(x, y, {0, 0, 0, 0});
                    hexSecondary.SetRGBAAt(x, y, {0, 0, 0, 0});
                    continue;
                }

                // White fill tinted at draw time via DrawStretched or color overlay
                if(inInner) {
                    hexFill.SetRGBAAt(x, y, {255, 255, 255, 255});
                    if(((x / 4) + (y / 4)) % 2 == 0)
                        hexHighlight.SetRGBAAt(x, y, {64, 156, 255, 130});
                    else
                        hexHighlight.SetRGBAAt(x, y, {255, 255, 255, 50});
                    if((x + y) % 8 < 3)
                        hexSecondary.SetRGBAAt(x, y, {255, 168, 42, 135});
                    else
                        hexSecondary.SetRGBAAt(x, y, {0, 0, 0, 0});
                }
                else {
                    hexFill.SetRGBAAt(x, y, {80, 90, 102, 200});
                    hexHighlight.SetRGBAAt(x, y, {12, 88, 178, 235});
                    hexSecondary.SetRGBAAt(x, y, {212, 110, 12, 235});
                }
            }
        }
        hexFill.Prepare();
        hexHighlight.Prepare();
        hexSecondary.Prepare();
    }

    GridRenderer::Layout GridRenderer::computeLayout(const AppState &state, Size viewportSize) const {
        Layout lay;
        const int gw = std::max(1, state.map.GetWidth());
        const int gh = std::max(1, state.map.GetHeight());
        const int pad = 16;
        const int availW = std::max(64, viewportSize.Width - pad * 2);
        const int availH = std::max(64, viewportSize.Height - pad * 2);

        if(!state.isHexMode) {
            lay.cellSize = std::max(12, std::min({availW / gw, availH / gh, 48}));
            int totalW = gw * lay.cellSize;
            int totalH = gh * lay.cellSize;
            lay.offsetX = (viewportSize.Width - totalW) / 2;
            lay.offsetY = (viewportSize.Height - totalH) / 2;
        }
        else if(!state.isFlatHex) {
            float maxRByW = availW / (Sqrt3 * (gw + 0.5f));
            float maxRByH = availH / (1.5f * gh + 0.5f);
            lay.hexRadius = std::max(10.0f, std::min({maxRByW, maxRByH, 34.0f}));
            lay.hexW = Sqrt3 * lay.hexRadius;
            lay.hexH = 2.0f * lay.hexRadius;
            float totalW = lay.hexW * (gw + 0.5f);
            float totalH = lay.hexRadius * (1.5f * gh + 0.5f);
            lay.offsetX = int((viewportSize.Width - totalW) * 0.5f);
            lay.offsetY = int((viewportSize.Height - totalH) * 0.5f);
        }
        else {
            float maxRByW = availW / (1.5f * gw + 0.5f);
            float maxRByH = availH / (Sqrt3 * (gh + 0.5f));
            lay.hexRadius = std::max(10.0f, std::min({maxRByW, maxRByH, 34.0f}));
            lay.hexW = 2.0f * lay.hexRadius;
            lay.hexH = Sqrt3 * lay.hexRadius;
            float totalW = lay.hexRadius * (1.5f * gw + 0.5f);
            float totalH = lay.hexH * (gh + 0.5f);
            lay.offsetX = int((viewportSize.Width - totalW) * 0.5f);
            lay.offsetY = int((viewportSize.Height - totalH) * 0.5f);
        }
        return lay;
    }

    void GridRenderer::Render(Graphics::Layer &layer, const AppState &state, Size viewportSize) {
        layer.Clear();
        Layout lay = computeLayout(state, viewportSize);
        if(state.isHexMode)
            renderHex(layer, state, lay);
        else
            renderSquare(layer, state, lay);
    }

    void GridRenderer::renderSquare(Graphics::Layer &layer, const AppState &state, const Layout &lay) {
        const int cs = lay.cellSize;
        const int ox = lay.offsetX;
        const int oy = lay.offsetY;
        const int gw = state.map.GetWidth();
        const int gh = state.map.GetHeight();

        // Subtle backdrop border
        layer.Draw(ox - 2, oy - 2, gw * cs + 4, gh * cs + 4, {120, 130, 145, 255});

        float minH = 0.0f, maxH = 1.0f;
        if(state.showHeatmap && state.heatmap.GetSize() == state.map.GetSize() && state.heatmap.GetTotalSize() > 0) {
            auto mm = state.heatmap.MinMax();
            minH = mm.first;
            maxH = mm.second;
            if(maxH <= minH) maxH = minH + 1.0f;
        }

        state.map.ForEach([&](int x, int y, const Tile &tile) {
            Graphics::RGBA col = TileColor(tile.type);
            if(state.showHeatmap && state.heatmap.IsInside(x, y)) {
                float t = (state.heatmap(x, y) - minH) / (maxH - minH);
                col = HeatColor(t);
            }
            if(state.showAutoTile && tile.type == Tile::Wall) {
                // Draw light base tile, then connected autotile wall core + arms from NeighborMask
                layer.Draw(ox + x * cs, oy + y * cs, cs - 1, cs - 1, TileColor(Tile::Empty));
                const uint8_t mask = state.map.NeighborMask(x, y, state.connectivity, state.outOfBoundsMatches);
                const int cx = ox + x * cs;
                const int cy = oy + y * cs;
                const int cellW = cs - 1;
                const int third = std::max(3, cellW / 3);
                const int midX = cx + (cellW - third) / 2;
                const int midY = cy + (cellW - third) / 2;
                const Graphics::RGBA wallCol{68, 78, 92, 255};
                const Graphics::RGBA hiCol{116, 132, 152, 255};
                // Core hub
                layer.Draw(midX, midY, third, third, wallCol);
                if(state.connectivity == Connectivity::Four) {
                    using namespace Containers::NeighborBit::Four;
                    if(mask & North) layer.Draw(midX, cy, third, midY - cy + third, wallCol);
                    if(mask & East)  layer.Draw(midX, midY, cx + cellW - midX, third, wallCol);
                    if(mask & South) layer.Draw(midX, midY, third, cy + cellW - midY, wallCol);
                    if(mask & West)  layer.Draw(cx, midY, midX - cx + third, third, wallCol);
                }
                else {
                    using namespace Containers::NeighborBit::Eight;
                    if(mask & N) layer.Draw(midX, cy, third, midY - cy + third, wallCol);
                    if(mask & E) layer.Draw(midX, midY, cx + cellW - midX, third, wallCol);
                    if(mask & S) layer.Draw(midX, midY, third, cy + cellW - midY, wallCol);
                    if(mask & W) layer.Draw(cx, midY, midX - cx + third, third, wallCol);
                    // Diagonal corner connectors for 8-way bitmask
                    if(mask & NE) layer.Draw(cx + cellW - third, cy, third, third, hiCol);
                    if(mask & SE) layer.Draw(cx + cellW - third, cy + cellW - third, third, third, hiCol);
                    if(mask & SW) layer.Draw(cx, cy + cellW - third, third, third, hiCol);
                    if(mask & NW) layer.Draw(cx, cy, third, third, hiCol);
                }
                layer.Draw(midX + 1, midY + 1, std::max(1, third - 2), std::max(1, third - 2), hiCol);
            }
            else {
                layer.Draw(ox + x * cs, oy + y * cs, cs - 1, cs - 1, col);
            }
        });

        if(state.secondary.GetSize() == state.map.GetSize()) {
            state.secondary.ForEachTrue([&](int x, int y) {
                secondaryPattern.DrawStretched(layer, ox + x * cs, oy + y * cs, cs - 1, cs - 1);
            });
        }

        if(state.highlighted.GetSize() == state.map.GetSize()) {
            state.highlighted.ForEachTrue([&](int x, int y) {
                highlightPattern.DrawStretched(layer, ox + x * cs, oy + y * cs, cs - 1, cs - 1);
            });
        }

        if(state.showSliceBox) {
            int sx = ox + state.slicePos.X * cs;
            int sy = oy + state.slicePos.Y * cs;
            int sw = state.sliceSize.Width * cs;
            int sh = state.sliceSize.Height * cs;
            Graphics::RGBA border{235, 64, 52, 255};
            layer.Draw(sx, sy, sw, 3, border);
            layer.Draw(sx, sy + sh - 3, sw, 3, border);
            layer.Draw(sx, sy, 3, sh, border);
            layer.Draw(sx + sw - 3, sy, 3, sh, border);
        }

        auto drawMarker = [&](Point p, Graphics::RGBA color) {
            if(!state.map.IsInside(p)) return;
            int m = std::max(6, cs / 2);
            int mx = ox + p.X * cs + (cs - 1 - m) / 2;
            int my = oy + p.Y * cs + (cs - 1 - m) / 2;
            layer.Draw(mx - 2, my - 2, m + 4, m + 4, {255, 255, 255, 235});
            layer.Draw(mx, my, m, m, color);
        };

        if(state.showOrigin) drawMarker(state.origin, {36, 178, 92, 255});
        if(state.showTarget) drawMarker(state.target, {220, 68, 56, 255});

        if(state.map.IsInside(state.hover)) {
            int hx = ox + state.hover.X * cs;
            int hy = oy + state.hover.Y * cs;
            Graphics::RGBA hc{255, 255, 255, 210};
            layer.Draw(hx, hy, cs - 1, 2, hc);
            layer.Draw(hx, hy + cs - 3, cs - 1, 2, hc);
            layer.Draw(hx, hy, 2, cs - 1, hc);
            layer.Draw(hx + cs - 3, hy, 2, cs - 1, hc);
        }
    }

    void GridRenderer::renderHex(Graphics::Layer &layer, const AppState &state, const Layout &lay) {
        int ri = std::max(10, int(std::round(lay.hexRadius)));
        rebuildHexBitmaps(ri, state.isFlatHex);

        const bool evenOffset =
            state.hexConnectivity == Connectivity::HexPointyEven ||
            state.hexConnectivity == Connectivity::HexFlatEven;

        auto cellCenter = [&](int x, int y) -> std::pair<float, float> {
            if(!state.isFlatHex) {
                bool shifted = evenOffset ? ((y & 1) == 0) : ((y & 1) != 0);
                float cx = lay.offsetX + (x + 0.5f + (shifted ? 0.5f : 0.0f)) * lay.hexW;
                float cy = lay.offsetY + lay.hexRadius + y * (1.5f * lay.hexRadius);
                return {cx, cy};
            }
            else {
                bool shifted = evenOffset ? ((x & 1) == 0) : ((x & 1) != 0);
                float cx = lay.offsetX + lay.hexRadius + x * (1.5f * lay.hexRadius);
                float cy = lay.offsetY + (y + 0.5f + (shifted ? 0.5f : 0.0f)) * lay.hexH;
                return {cx, cy};
            }
        };

        const int bw = hexFill.GetWidth();
        const int bh = hexFill.GetHeight();

        state.map.ForEach([&](int x, int y, const Tile &tile) {
            auto [cx, cy] = cellCenter(x, y);
            int dx = int(std::round(cx - bw * 0.5f));
            int dy = int(std::round(cy - bh * 0.5f));
            if(state.showAutoTile && tile.type == Tile::Wall) {
                hexFill.Draw(layer, dx, dy, TileColor(Tile::Empty));
                const uint8_t mask = state.map.NeighborMask(x, y, state.hexConnectivity, state.outOfBoundsMatches);
                const float r = lay.hexRadius * 0.85f;
                const int hub = std::max(6, int(lay.hexRadius * 0.45f));
                const Graphics::RGBA wallCol{68, 78, 92, 255};
                const Graphics::RGBA hiCol{116, 132, 152, 255};
                // 6 clockwise angles matching NeighborBit::HexPointy / HexFlat
                const float startDeg = state.isFlatHex ? -90.0f : -60.0f;
                for(int i = 0; i < 6; ++i) {
                    if(!(mask & (1u << i))) continue;
                    const float ang = (startDeg + i * 60.0f) * 3.14159265f / 180.0f;
                    const float ux = std::cos(ang);
                    const float uy = std::sin(ang);
                    const float hw = std::max(1.5f, lay.hexRadius * 0.14f);
                    const float nx = -uy * hw;
                    const float ny =  ux * hw;
                    const float ex = cx + ux * r;
                    const float ey = cy + uy * r;
                    layer.Draw(
                        Geometry::Pointf(cx + nx, cy + ny),
                        Geometry::Pointf(ex + nx, ey + ny),
                        Geometry::Pointf(ex - nx, ey - ny),
                        Geometry::Pointf(cx - nx, cy - ny),
                        wallCol
                    );
                }
                layer.Draw(int(std::round(cx - hub * 0.5f)), int(std::round(cy - hub * 0.5f)), hub, hub, hiCol);
            }
            else {
                hexFill.Draw(layer, dx, dy, TileColor(tile.type));
            }
        });

        if(state.secondary.GetSize() == state.map.GetSize()) {
            state.secondary.ForEachTrue([&](int x, int y) {
                auto [cx, cy] = cellCenter(x, y);
                hexSecondary.Draw(layer, int(std::round(cx - bw * 0.5f)), int(std::round(cy - bh * 0.5f)));
            });
        }

        if(state.highlighted.GetSize() == state.map.GetSize()) {
            state.highlighted.ForEachTrue([&](int x, int y) {
                auto [cx, cy] = cellCenter(x, y);
                hexHighlight.Draw(layer, int(std::round(cx - bw * 0.5f)), int(std::round(cy - bh * 0.5f)));
            });
        }

        auto drawMarker = [&](Point p, Graphics::RGBA color) {
            if(!state.map.IsInside(p)) return;
            auto [cx, cy] = cellCenter(p.X, p.Y);
            int m = std::max(8, int(lay.hexRadius * 0.6f));
            int mx = int(std::round(cx - m * 0.5f));
            int my = int(std::round(cy - m * 0.5f));
            layer.Draw(mx - 2, my - 2, m + 4, m + 4, {255, 255, 255, 235});
            layer.Draw(mx, my, m, m, color);
        };

        if(state.showOrigin) drawMarker(state.origin, {36, 178, 92, 255});
        if(state.showTarget) drawMarker(state.target, {220, 68, 56, 255});
    }

    Point GridRenderer::PixelToCell(Point pixel, const AppState &state, Size viewportSize) const {
        Layout lay = computeLayout(state, viewportSize);
        if(!state.isHexMode) {
            int cx = (pixel.X - lay.offsetX) / lay.cellSize;
            int cy = (pixel.Y - lay.offsetY) / lay.cellSize;
            if(pixel.X < lay.offsetX || pixel.Y < lay.offsetY) return {-1, -1};
            return state.map.IsInside(cx, cy) ? Point{cx, cy} : Point{-1, -1};
        }

        const bool evenOffset =
            state.hexConnectivity == Connectivity::HexPointyEven ||
            state.hexConnectivity == Connectivity::HexFlatEven;

        float bestDistSq = lay.hexRadius * lay.hexRadius;
        Point best = {-1, -1};

        for(int y = 0; y < state.map.GetHeight(); ++y) {
            for(int x = 0; x < state.map.GetWidth(); ++x) {
                float cx = 0.0f, cy = 0.0f;
                if(!state.isFlatHex) {
                    bool shifted = evenOffset ? ((y & 1) == 0) : ((y & 1) != 0);
                    cx = lay.offsetX + (x + 0.5f + (shifted ? 0.5f : 0.0f)) * lay.hexW;
                    cy = lay.offsetY + lay.hexRadius + y * (1.5f * lay.hexRadius);
                }
                else {
                    bool shifted = evenOffset ? ((x & 1) == 0) : ((x & 1) != 0);
                    cx = lay.offsetX + lay.hexRadius + x * (1.5f * lay.hexRadius);
                    cy = lay.offsetY + (y + 0.5f + (shifted ? 0.5f : 0.0f)) * lay.hexH;
                }
                float dx = pixel.X - cx;
                float dy = pixel.Y - cy;
                float dsq = dx * dx + dy * dy;
                if(dsq < bestDistSq) {
                    bestDistSq = dsq;
                    best = {x, y};
                }
            }
        }
        return best;
    }

}
