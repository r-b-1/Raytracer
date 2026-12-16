#include "sky_plate.h"

#include <algorithm>
#include <cmath>

#include "png++/png.hpp"

bool SkyPlate::load(const std::string& path, std::string& error) {
    try {
        png::image<png::rgb_pixel> image(path);
        width_ = static_cast<int>(image.get_width());
        height_ = static_cast<int>(image.get_height());
        if (width_ <= 0 || height_ <= 0) {
            error = "sky image has no pixels";
            return false;
        }

        pixels_.resize(static_cast<size_t>(width_) * height_);
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                const png::rgb_pixel& texel = image[y][x];
                pixels_[static_cast<size_t>(y) * width_ + x] =
                    Color(texel.red / 255.0f, texel.green / 255.0f,
                          texel.blue / 255.0f);
            }
        }
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
    return true;
}

void SkyPlate::setProjection(const Vec3& viewForward,
                             float halfAzimuthRadians,
                             float topElevationRadians,
                             float exposure) {
    forward_ = unit_vector(Vec3(viewForward.x(), 0.0f, viewForward.z()));
    right_ = unit_vector(cross(Vec3(0, 1, 0), -forward_));
    halfAzimuth_ = halfAzimuthRadians;
    topElevation_ = topElevationRadians;
    exposure_ = exposure;
}

bool SkyPlate::sample(const Vec3& direction, Color& color) const {
    if (pixels_.empty() || halfAzimuth_ <= 0.0f || topElevation_ <= 0.0f)
        return false;

    const Vec3 d = unit_vector(direction);
    const float elevation = std::asin(std::clamp(d.y(), -1.0f, 1.0f));
    if (elevation < 0.0f || elevation > topElevation_)
        return false;

    const float azimuth = std::atan2(dot(d, right_), dot(d, forward_));
    if (std::fabs(azimuth) > halfAzimuth_)
        return false;

    const float u = 0.5f + azimuth / (2.0f * halfAzimuth_);
    const float v = 1.0f - elevation / topElevation_;

    const float sx = std::clamp(u, 0.0f, 1.0f) * (width_ - 1);
    const float sy = std::clamp(v, 0.0f, 1.0f) * (height_ - 1);
    const int x0 = static_cast<int>(sx);
    const int y0 = static_cast<int>(sy);
    const int x1 = std::min(x0 + 1, width_ - 1);
    const int y1 = std::min(y0 + 1, height_ - 1);
    const float fx = sx - static_cast<float>(x0);
    const float fy = sy - static_cast<float>(y0);

    const Color c00 = pixels_[static_cast<size_t>(y0) * width_ + x0];
    const Color c10 = pixels_[static_cast<size_t>(y0) * width_ + x1];
    const Color c01 = pixels_[static_cast<size_t>(y1) * width_ + x0];
    const Color c11 = pixels_[static_cast<size_t>(y1) * width_ + x1];
    const Color top = c00 + fx * (c10 - c00);
    const Color bottom = c01 + fx * (c11 - c01);
    const Color value = top + fy * (bottom - top);
    color = exposure_ * value;
    return true;
}