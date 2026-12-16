#include "framebuffer.h"

#include <iostream>
#include "png++/png.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

void Framebuffer::clear() {
    for (Vec3& pixel : fb) {
        pixel = Vec3(0, 0, 0);
    }
}

namespace {

struct FloatImage {
    int width = 0;
    int height = 0;
    std::vector<Vec3> pixels;
};

FloatImage downsampleHalf(const FloatImage& src) {
    FloatImage dst;
    dst.width = (src.width + 1) / 2;
    dst.height = (src.height + 1) / 2;
    dst.pixels.resize(static_cast<size_t>(dst.width) * dst.height);

    for (int y = 0; y < dst.height; ++y) {
        for (int x = 0; x < dst.width; ++x) {
            Vec3 sum(0, 0, 0);
            int count = 0;
            for (int dy = 0; dy < 2; ++dy) {
                for (int dx = 0; dx < 2; ++dx) {
                    const int sx = 2 * x + dx;
                    const int sy = 2 * y + dy;
                    if (sx < src.width && sy < src.height) {
                        sum += src.pixels[static_cast<size_t>(sy) * src.width + sx];
                        ++count;
                    }
                }
            }
            dst.pixels[static_cast<size_t>(y) * dst.width + x] =
                count > 0 ? sum / static_cast<float>(count) : Vec3(0, 0, 0);
        }
    }
    return dst;
}

// Separable Gaussian blur with clamped edges.
FloatImage gaussianBlur(const FloatImage& src, float sigma) {
    if (sigma <= 0.0f || src.width == 0 || src.height == 0)
        return src;

    const int radius = std::max(1, static_cast<int>(std::ceil(3.0f * sigma)));
    std::vector<float> kernel(2 * radius + 1);
    float kernelSum = 0.0f;
    for (int k = -radius; k <= radius; ++k) {
        const float weight = std::exp(-(k * k) / (2.0f * sigma * sigma));
        kernel[k + radius] = weight;
        kernelSum += weight;
    }
    for (float& weight : kernel)
        weight /= kernelSum;

    FloatImage tmp;
    tmp.width = src.width;
    tmp.height = src.height;
    tmp.pixels.resize(src.pixels.size());

    // Horizontal pass: source -> tmp.
    for (int y = 0; y < src.height; ++y) {
        for (int x = 0; x < src.width; ++x) {
            Vec3 sum(0, 0, 0);
            for (int k = -radius; k <= radius; ++k) {
                const int sx = std::clamp(x + k, 0, src.width - 1);
                sum += kernel[k + radius]
                     * src.pixels[static_cast<size_t>(y) * src.width + sx];
            }
            tmp.pixels[static_cast<size_t>(y) * src.width + x] = sum;
        }
    }

    // Vertical pass: tmp -> dst.
    FloatImage dst;
    dst.width = src.width;
    dst.height = src.height;
    dst.pixels.resize(src.pixels.size());
    for (int y = 0; y < src.height; ++y) {
        for (int x = 0; x < src.width; ++x) {
            Vec3 sum(0, 0, 0);
            for (int k = -radius; k <= radius; ++k) {
                const int sy = std::clamp(y + k, 0, src.height - 1);
                sum += kernel[k + radius]
                     * tmp.pixels[static_cast<size_t>(sy) * src.width + x];
            }
            dst.pixels[static_cast<size_t>(y) * src.width + x] = sum;
        }
    }
    return dst;
}

// Bilinear upsample from a low-resolution layer and add it to the full frame.
void addUpsampled(std::vector<Vec3>& dst, int dstWidth, int dstHeight,
                  const FloatImage& src, float weight) {
    if (src.width == 0 || src.height == 0)
        return;

    const float scaleX = static_cast<float>(src.width) / static_cast<float>(dstWidth);
    const float scaleY = static_cast<float>(src.height) / static_cast<float>(dstHeight);

    for (int y = 0; y < dstHeight; ++y) {
        const float sy = std::clamp((y + 0.5f) * scaleY - 0.5f,
                                    0.0f, static_cast<float>(src.height - 1));
        const int y0 = static_cast<int>(sy);
        const int y1 = std::min(y0 + 1, src.height - 1);
        const float fy = sy - static_cast<float>(y0);

        for (int x = 0; x < dstWidth; ++x) {
            const float sx = std::clamp((x + 0.5f) * scaleX - 0.5f,
                                        0.0f, static_cast<float>(src.width - 1));
            const int x0 = static_cast<int>(sx);
            const int x1 = std::min(x0 + 1, src.width - 1);
            const float fx = sx - static_cast<float>(x0);

            const Vec3 c00 = src.pixels[static_cast<size_t>(y0) * src.width + x0];
            const Vec3 c10 = src.pixels[static_cast<size_t>(y0) * src.width + x1];
            const Vec3 c01 = src.pixels[static_cast<size_t>(y1) * src.width + x0];
            const Vec3 c11 = src.pixels[static_cast<size_t>(y1) * src.width + x1];
            const Vec3 top = c00 + fx * (c10 - c00);
            const Vec3 bottom = c01 + fx * (c11 - c01);
            const Vec3 value = top + fy * (bottom - top);

            dst[static_cast<size_t>(y) * dstWidth + x] += weight * value;
        }
    }
}

} 

void Framebuffer::setPixel(int i, int j, const Vec3& c) {
    fb[j * width + i] = c;
}

void Framebuffer::applyBloom(const BloomSettings& settings) {
    if (!settings.enabled || settings.strength <= 0.0f || fb.empty())
        return;

    FloatImage bright;
    bright.width = width;
    bright.height = height;
    bright.pixels.resize(fb.size());

    // Soft-knee bright pass. Max channel is used rather than luminance so deep
    // blue bulbs bloom as strongly as warm ones.
    for (size_t i = 0; i < fb.size(); ++i) {
        const Vec3& p = fb[i];
        const float brightness = std::max(p.x(), std::max(p.y(), p.z()));
        if (brightness > settings.threshold) {
            const float scale = (brightness - settings.threshold) / brightness;
            bright.pixels[i] = scale * p;
        } else {
            bright.pixels[i] = Vec3(0, 0, 0);
        }
    }

    // Progressively wider halos: half, quarter, eighth, ... resolution. The
    // sigma stays the same in low-res pixels, so each layer doubles the glow
    // radius while costing less work.
    static constexpr float kLayerWeights[] = {0.50f, 0.30f, 0.20f};
    FloatImage layer = downsampleHalf(bright);
    const int levels = std::clamp(settings.levels, 1, 3);
    for (int level = 0; level < levels; ++level) {
        if (layer.width == 0 || layer.height == 0)
            break;
        const FloatImage blurred = gaussianBlur(layer, settings.sigma);
        addUpsampled(fb, width, height, blurred,
                     settings.strength * kLayerWeights[level]);
        if (level + 1 < levels)
            layer = downsampleHalf(blurred);
    }
}

void Framebuffer::exportAsPNG(std::string filename) {
    
    png::image<png::rgb_pixel> imData(width, height);
    for (size_t y = 0; y < imData.get_height(); y++) {
        const size_t remaining = imData.get_height() - y;
        std::clog << "\rEncoding PNG rows: " << remaining << ' ' << std::flush;
        for (size_t x = 0; x < imData.get_width(); x++) {
            const Vec3& pixel = fb[y * width + x];

            auto r = static_cast<png::byte>(std::clamp(pixel.x(), 0.0f, 1.0f) * 255.0f);
            auto g = static_cast<png::byte>(std::clamp(pixel.y(), 0.0f, 1.0f) * 255.0f);
            auto b = static_cast<png::byte>(std::clamp(pixel.z(), 0.0f, 1.0f) * 255.0f);

            imData[y][x] = png::rgb_pixel(r, g, b);
        }
    }
    std::clog << '\n';

    imData.write(filename);
}
