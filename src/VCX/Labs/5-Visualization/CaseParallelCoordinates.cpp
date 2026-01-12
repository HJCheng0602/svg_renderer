#include <fstream>

#include "Labs/5-Visualization/CaseParallelCoordinates.h"
#include "Labs/Common/ImGuiHelper.h"

namespace VCX::Labs::Visualization {
    // static constexpr auto c_Size = std::pair(720U, 720U);

    CaseParallelCoordinates::CaseParallelCoordinates():
        _texture(
            Engine::GL::SamplerOptions {
                .MinFilter = Engine::GL::FilterMode::Linear,
                .MagFilter = Engine::GL::FilterMode::Nearest }),
        _empty(10, 10),
        _msaa(false),
        _recompute(true) {
        _empty.Fill(glm::vec3(255));

        std::ifstream file("assets/misc/cars.txt");
        int           total = 0;
        file >> total;
        _data.reserve(total);
        for (int i = 0; i < total; ++i) {
            auto & [f1, f2, f3, f4, f5, f6, f7] = _data.emplace_back();
            file >> f1 >> f2 >> f3 >> f4 >> f5 >> f6 >> f7;
        }
    }

    static void ResolveAA(const Common::ImageRGB & source, Common::ImageRGB & target, int w, int h) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                glm::vec3 c1 = source.At(x * 2, y * 2);
                glm::vec3 c2 = source.At(x * 2 + 1, y * 2);
                glm::vec3 c3 = source.At(x * 2, y * 2 + 1);
                glm::vec3 c4 = source.At(x * 2 + 1, y * 2 + 1);

                target.At(x, y) = (c1 + c2 + c3 + c4) * 0.25f;
            }
        }
    }

    void CaseParallelCoordinates::OnSetupPropsUI() {
        // merging the checkbox and the combo into a line
        ImGui::BeginGroup();
        // now in a line

        _recompute |= ImGui::Checkbox("Anti-Aliasing", &_msaa);
        ImGui::SameLine();
        ImGui::Combo("Input Type", &_data_type, "Code\0File\0");
        ImGui::EndGroup();
        // make the Compile button center and highlighted
        ImGui::Spacing();
        ImGui::Spacing();

        // make a space
        ImGui::Spacing();
        ImGui::Spacing();
        Common::ImGuiHelper::SaveImage(_texture, { static_cast<std::uint32_t>(g_Parser.canvas_w), static_cast<std::uint32_t>(g_Parser.canvas_h) }, false);
    }

    Common::CaseRenderResult CaseParallelCoordinates::OnRender(std::pair<std::uint32_t, std::uint32_t> const desiredSize) {
        // Common::ImageRGB image(c_Size.first * (_msaa ? 2 : 1), c_Size.second * (_msaa ? 2 : 1));
        // OnDrawShapes(g_Parser.GetShapes());
        uint32_t width  = static_cast<uint32_t>(g_Parser.canvas_w);
        uint32_t height = static_cast<uint32_t>(g_Parser.canvas_h);
        if (_recompute)

        {
            image = Common::ImageRGB(width, height);
            if (_msaa) {
                Common::ImageRGB superImage(width * 2, height * 2);
                superImage.Fill(glm::vec3(1.0f));

                this->OnDrawShapes(this->g_Parser.shapes, superImage, 2.0f);

                ResolveAA(superImage, image, width, height);
            } else {
                image.Fill(glm::vec3(1.0f));
                this->OnDrawShapes(this->g_Parser.shapes, image, 1.0f);
            }
            _recompute = false;
        }

        _texture.Update(image);

        return Common::CaseRenderResult {
            .Fixed     = true,
            .Image     = _texture,
            .ImageSize = { width, height }, 
        };
    }

    void CaseParallelCoordinates::OnProcessInput(ImVec2 const & pos) {
        auto         window  = ImGui::GetCurrentWindow();
        bool         hovered = false;
        bool         anyHeld = false;
        auto &       io      = ImGui::GetIO();
        ImVec2 const delta   = io.MouseDelta;
        ImGui::ButtonBehavior(window->Rect(), window->GetID("##io"), &hovered, &anyHeld);
        _proxy.Update(
            ImVec2(g_Parser.canvas_w, g_Parser.canvas_h), 
            pos,
            delta,
            hovered,
            ImGui::IsMouseDown(ImGuiMouseButton_Left),
            ImGui::IsMouseDown(ImGuiMouseButton_Right));
    }
    void SetPixel(Common::ImageRGB & targetImg, int x, int y, uint32_t color) {
        if (x < 0 || x >= (int) targetImg.GetSizeX() || y < 0 || y >= (int) targetImg.GetSizeY()) {
            return;
        }
        float alpha = ((color >> 24) & 0xFF) / 255.0f;
        if (alpha <= 0.001f) return;

        glm::vec3 srcColor(
            ((color >> 16) & 0xFF) / 255.0f,
            ((color >> 8) & 0xFF) / 255.0f,
            (color & 0xFF) / 255.0f);
        if (alpha >= 0.999f) {
            targetImg.At(x, y) = srcColor;
        } else {
            glm::vec3 dstColor = targetImg.At(x, y);
            targetImg.At(x, y) = srcColor * alpha + dstColor * (1.0f - alpha);
        }
    }
    float PointToSegmentDistanceSq(float px, float py, float x0, float y0, float x1, float y1) {
        float l2 = (x0 - x1) * (x0 - x1) + (y0 - y1) * (y0 - y1);
        if (l2 == 0) return (px - x0) * (px - x0) + (py - y0) * (py - y0); // 线段长度为0

        // 投影点参数 t
        float t = ((px - x0) * (x1 - x0) + (py - y0) * (y1 - y0)) / l2;
        t       = std::max(0.0f, std::min(1.0f, t)); // clamp 到线段范围内

        // 投影点坐标
        float projX = x0 + t * (x1 - x0);
        float projY = y0 + t * (y1 - y0);

        return (px - projX) * (px - projX) + (py - projY) * (py - projY);
    }
    void DrawLine(Common::ImageRGB & target, int x0, int y0, int x1, int y1, uint32_t color) {
        int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy, e2;
        while (true) {
            SetPixel(target, x0, y0, color);
            if (x0 == x1 && y0 == y1) break;
            e2 = 2 * err;
            if (e2 >= dy) {
                err += dy;
                x0 += sx;
            }
            if (e2 <= dx) {
                err += dx;
                y0 += sy;
            }
        }
    }
    void DrawThickLine(Common::ImageRGB & target, float x0, float y0, float x1, float y1, float width, uint32_t color) {
        if (width <= 0.0f) return;


        float halfWidth = width * 0.5f;
        float radiusSq  = halfWidth * halfWidth;

        int minX = static_cast<int>(std::min(x0, x1) - halfWidth - 1);
        int maxX = static_cast<int>(std::max(x0, x1) + halfWidth + 1);
        int minY = static_cast<int>(std::min(y0, y1) - halfWidth - 1);
        int maxY = static_cast<int>(std::max(y0, y1) + halfWidth + 1);

        minX = std::max(0, minX);
        maxX = std::min((int) target.GetSizeX(), maxX);
        minY = std::max(0, minY);
        maxY = std::min((int) target.GetSizeY(), maxY);

        for (int y = minY; y < maxY; ++y) {
            for (int x = minX; x < maxX; ++x) {
                float px = x + 0.5f;
                float py = y + 0.5f;

                if (PointToSegmentDistanceSq(px, py, x0, y0, x1, y1) <= radiusSq) {
                    SetPixel(target, x, y, color);
                }
            }
        }
    }
    void DrawPolygonStroke(Common::ImageRGB & target, const std::vector<std::pair<float, float>> & points, uint32_t color, bool closed, float scale, float width) {
    if (points.size() < 2) return;
    for (size_t i = 0; i < points.size() - 1; ++i) {
        DrawThickLine(target, 
            points[i].first * scale, points[i].second * scale, 
            points[i + 1].first * scale, points[i + 1].second * scale, 
            width, color);
    }
    if (closed) {
        DrawThickLine(target, 
            points.back().first * scale, points.back().second * scale, 
            points[0].first * scale, points[0].second * scale, 
            width, color);
    }
}
    void DrawCircleStroke(Common::ImageRGB & target, int cx, int cy, float r, float width, uint32_t color) {
    if (width <= 0.0f) return;
    float halfWidth = width * 0.5f;
    float innerR = r - halfWidth;
    float outerR = r + halfWidth;
    float innerRSq = innerR * innerR;
    float outerRSq = outerR * outerR;

    int minX = std::max(0, static_cast<int>(cx - outerR - 1));
    int maxX = std::min((int)target.GetSizeX(), static_cast<int>(cx + outerR + 1));
    int minY = std::max(0, static_cast<int>(cy - outerR - 1));
    int maxY = std::min((int)target.GetSizeY(), static_cast<int>(cy + outerR + 1));

    for (int y = minY; y < maxY; ++y) {
        for (int x = minX; x < maxX; ++x) {
            float dx = x - cx;
            float dy = y - cy;
            float distSq = dx * dx + dy * dy;
            if (distSq >= innerRSq && distSq <= outerRSq) {
                SetPixel(target, x, y, color);
            }
        }
    }
}
    void CollectEdgesFromSubPaths(
        const std::vector<std::vector<std::pair<float, float>>> & subPaths,
        float                                                     scale,
        float                                                     currentY,
        std::vector<float> &                                      nodeX) {
        float fY = currentY + 0.5f;
        for (const auto & path : subPaths) {
            if (path.size() < 2) continue;
            size_t numPoints = path.size();
            for (size_t i = 0; i < numPoints; ++i) {
                if (i == numPoints - 1) continue; 

                size_t next_i = i + 1;
                float  y1     = path[i].second * scale;
                float  y2     = path[next_i].second * scale;
                float  x1     = path[i].first * scale;
                float  x2     = path[next_i].first * scale;

                if ((y1 < fY && y2 >= fY) || (y2 < fY && y1 >= fY)) {
                    if (std::abs(y2 - y1) > 1e-5) {
                        float intersectX = x1 + (fY - y1) / (y2 - y1) * (x2 - x1);
                        nodeX.push_back(intersectX);
                    }
                }
            }
        }
    }

    bool IsPointInPolygon(float testx, float testy, const std::vector<std::pair<float, float>> & points) {
        bool   c     = false;
        size_t nvert = points.size();
        for (size_t i = 0, j = nvert - 1; i < nvert; j = i++) {
            float xi = points[i].first, yi = points[i].second;
            float xj = points[j].first, yj = points[j].second;

            if (((yi > testy) != (yj > testy)) && (testx < (xj - xi) * (testy - yi) / (yj - yi) + xi)) {
                c = ! c;
            }
        }
        return c;
    }

    void CaseParallelCoordinates::OnDrawShapes(const std::vector<SvgShape> & shapes, Common::ImageRGB & targetBuffer, float scale) {
        int canvasWidth  = targetBuffer.GetSizeX();
        int canvasHeight = targetBuffer.GetSizeY();

        for (const auto & shape : shapes) {
            bool hasFill = ((shape.color >> 24) & 0xFF) > 0;
            if (hasFill) {
                if (shape.type == Shape_Rect) {
                    int x = static_cast<int>(shape.x * scale);
                    int y = static_cast<int>(shape.y * scale);
                    int w = static_cast<int>(shape.w * scale);
                    int h = static_cast<int>(shape.h * scale);

                    int x_end = std::min(x + w, canvasWidth);
                    int y_end = std::min(y + h, canvasHeight);
                    x         = std::max(0, x);
                    y         = std::max(0, y);

                    for (int i = x; i < x_end; ++i) {
                        for (int j = y; j < y_end; ++j) {
                            SetPixel(targetBuffer, i, j, shape.color);
                        }
                    }
                } else if (shape.type == Shape_Circle) {
                    int cx   = static_cast<int>(shape.x * scale);
                    int cy   = static_cast<int>(shape.y * scale);
                    int r    = static_cast<int>(shape.r * scale);
                    int r_sq = r * r;
                    int x_min = std::max(0, cx - r);
                    int x_max = std::min(canvasWidth, cx + r + 1);
                    int y_min = std::max(0, cy - r);
                    int y_max = std::min(canvasHeight, cy + r + 1);

                    for (int i = x_min; i < x_max; ++i) {
                        for (int j = y_min; j < y_max; ++j) {
                            if ((i - cx) * (i - cx) + (j - cy) * (j - cy) <= r_sq) {
                                SetPixel(targetBuffer, i, j, shape.color);
                            }
                        }
                    }
                } else if (shape.type == Shape_Ellipse) {
                    int cx = static_cast<int>(shape.x * scale);
                    int cy = static_cast<int>(shape.y * scale);
                    int rx = static_cast<int>(shape.w * scale);
                    int ry = static_cast<int>(shape.h * scale);

                    if (rx > 0 && ry > 0) {
                        long long rx_sq = (long long) rx * rx;
                        long long ry_sq = (long long) ry * ry;
                        int x_min = std::max(0, cx - rx);
                        int x_max = std::min(canvasWidth, cx + rx + 1);
                        int y_min = std::max(0, cy - ry);
                        int y_max = std::min(canvasHeight, cy + ry + 1);

                        for (int i = x_min; i < x_max; ++i) {
                            for (int j = y_min; j < y_max; ++j) {
                                long long dx = i - cx;
                                long long dy = j - cy;
                                if ((dx * dx * ry_sq) + (dy * dy * rx_sq) <= (rx_sq * ry_sq)) {
                                    SetPixel(targetBuffer, i, j, shape.color);
                                }
                            }
                        }
                    }
                } else if (shape.type == Shape_Polygon) {
                    if (shape.points.empty()) continue;

                    std::vector<std::pair<float, float>> scaledPoints;
                    scaledPoints.reserve(shape.points.size());
                    float minY = shape.points[0].second * scale, maxY = minY;

                    for (auto & p : shape.points) {
                        float sx = p.first * scale;
                        float sy = p.second * scale;
                        scaledPoints.push_back({ sx, sy });
                        if (sy < minY) minY = sy;
                        if (sy > maxY) maxY = sy;
                    }

                    int y_start = std::max(0, static_cast<int>(minY));
                    int y_end   = std::min(canvasHeight, static_cast<int>(maxY) + 1);

                    std::vector<float> nodeX;
                    nodeX.reserve(16);
                    size_t numPoints = scaledPoints.size();

                    for (int y = y_start; y < y_end; ++y) {
                        nodeX.clear();
                        float fY = y + 0.5f;

                        for (size_t i = 0; i < numPoints; ++i) {
                            size_t next_i = (i + 1) % numPoints;
                            float  y1     = scaledPoints[i].second;
                            float  y2     = scaledPoints[next_i].second;
                            float  x1     = scaledPoints[i].first;
                            float  x2     = scaledPoints[next_i].first;

                            if ((y1 < fY && y2 >= fY) || (y2 < fY && y1 >= fY)) {
                                float intersectX = x1 + (fY - y1) / (y2 - y1) * (x2 - x1);
                                nodeX.push_back(intersectX);
                            }
                        }

                        std::sort(nodeX.begin(), nodeX.end());

                        for (size_t i = 0; i < nodeX.size(); i += 2) {
                            if (i + 1 >= nodeX.size()) break;
                            int x_draw_start = std::max(0, static_cast<int>(nodeX[i]));
                            int x_draw_end   = std::min(canvasWidth, static_cast<int>(nodeX[i + 1]) + 1);

                            for (int x = x_draw_start; x < x_draw_end; ++x) {
                                SetPixel(targetBuffer, x, y, shape.color);
                            }
                        }
                    }
                } else if (shape.type == Shape_Polyline) {
                    if (shape.points.empty()) continue;

                    std::vector<std::pair<float, float>> scaledPoints;
                    float                                minX = shape.points[0].first * scale, maxX = minX;
                    float                                minY = shape.points[0].second * scale, maxY = minY;

                    for (auto & p : shape.points) {
                        float sx = p.first * scale;
                        float sy = p.second * scale;
                        scaledPoints.push_back({ sx, sy });
                        if (sx < minX) minX = sx;
                        if (sx > maxX) maxX = sx;
                        if (sy < minY) minY = sy;
                        if (sy > maxY) maxY = sy;
                    }

                    int x_start = std::max(0, static_cast<int>(minX));
                    int x_end   = std::min(canvasWidth, static_cast<int>(maxX) + 1);
                    int y_start = std::max(0, static_cast<int>(minY));
                    int y_end   = std::min(canvasHeight, static_cast<int>(maxY) + 1);

                    for (int i = x_start; i < x_end; ++i) {
                        for (int j = y_start; j < y_end; ++j) {
                            if (IsPointInPolygon(i + 0.5f, j + 0.5f, scaledPoints)) {
                                SetPixel(targetBuffer, i, j, shape.color);
                            }
                        }
                    }
                }
                if (shape.type == Shape_Path) {
                    // 计算边界 Y
                    float minY = 1e9, maxY = -1e9;
                    for (const auto & path : shape.subPaths) {
                        for (const auto & p : path) {
                            float sy = p.second * scale;
                            if (sy < minY) minY = sy;
                            if (sy > maxY) maxY = sy;
                        }
                    }

                    if (minY < maxY) {
                        int                y_start = std::max(0, static_cast<int>(minY));
                        int                y_end   = std::min(canvasHeight, static_cast<int>(maxY) + 1);
                        std::vector<float> nodeX;
                        nodeX.reserve(32);

                        for (int y = y_start; y < y_end; ++y) {
                            nodeX.clear();
                            CollectEdgesFromSubPaths(shape.subPaths, scale, (float) y, nodeX);

                            std::sort(nodeX.begin(), nodeX.end());
                            for (size_t i = 0; i < nodeX.size(); i += 2) {
                                if (i + 1 >= nodeX.size()) break;
                                int x_draw_start = std::max(0, static_cast<int>(nodeX[i]));
                                int x_draw_end   = std::min(canvasWidth, static_cast<int>(nodeX[i + 1]) + 1);
                                for (int x = x_draw_start; x < x_draw_end; ++x) {
                                    SetPixel(targetBuffer, x, y, shape.color);
                                }
                            }
                        }
                    }
                }
            }
            bool hasStroke = ((shape.strokeColor >> 24) & 0xFF) > 0;

            if (hasStroke) {
                float scaledWidth = shape.strokeWidth * scale;

                if (scaledWidth < 0.1f) scaledWidth = 0.5f;

                if (shape.type == Shape_Rect) {
                    float x = shape.x * scale;
                    float y = shape.y * scale;
                    float w = shape.w * scale;
                    float h = shape.h * scale;
                    DrawThickLine(targetBuffer, x, y, x + w, y, scaledWidth, shape.strokeColor);         // Top
                    DrawThickLine(targetBuffer, x + w, y, x + w, y + h, scaledWidth, shape.strokeColor); // Right
                    DrawThickLine(targetBuffer, x + w, y + h, x, y + h, scaledWidth, shape.strokeColor); // Bottom
                    DrawThickLine(targetBuffer, x, y + h, x, y, scaledWidth, shape.strokeColor);         // Left
                } else if (shape.type == Shape_Circle) {
                    DrawCircleStroke(targetBuffer, static_cast<int>(shape.x * scale), static_cast<int>(shape.y * scale), shape.r * scale, scaledWidth, shape.strokeColor);
                } else if (shape.type == Shape_Line) {
                    DrawThickLine(targetBuffer, shape.x * scale, shape.y * scale, shape.x2 * scale, shape.y2 * scale, scaledWidth, shape.strokeColor);
                } else if (shape.type == Shape_Polygon || shape.type == Shape_Polyline) {
                    DrawPolygonStroke(targetBuffer, shape.points, shape.strokeColor, (shape.type == Shape_Polygon), scale, scaledWidth);
                } else if (shape.type == Shape_Ellipse) {
                    int   cx       = static_cast<int>(shape.x * scale);
                    int   cy       = static_cast<int>(shape.y * scale);
                    float rx       = shape.w * scale;
                    float ry       = shape.h * scale;
                    int   segments = 100; 

                    float prevX = cx + rx;
                    float prevY = cy;

                    for (int i = 1; i <= segments; ++i) {
                        float theta = 2.0f * 3.1415926f * float(i) / float(segments);
                        float curX  = cx + rx * std::cos(theta);
                        float curY  = cy + ry * std::sin(theta);

                        DrawThickLine(targetBuffer, prevX, prevY, curX, curY, scaledWidth, shape.strokeColor);
                        prevX = curX;
                        prevY = curY;
                    }
                } else if (shape.type == Shape_Path) {
                    for (const auto & path : shape.subPaths) {
                        DrawPolygonStroke(targetBuffer, path, shape.strokeColor, false, scale, scaledWidth);
                    }
                }
            }
        }
    }
} // namespace VCX::Labs::Visualization