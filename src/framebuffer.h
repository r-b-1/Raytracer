#ifndef FRAMEBUFFER_H
#define FRAMEBUFFER_H

#include <vector>
#include <string>
#include "vec3.h"

// Optional HDR bloom applied after a frame is rendered and before the final
// clamp to 8-bit PNG. Disabled by default so existing scenes are unchanged.
struct BloomSettings {
    bool enabled = false;
    float threshold = 1.05f; // Brightness (max channel) where glow starts.
    float strength = 0.55f;  // Total weight added back to the frame.
    float sigma = 2.4f;      // Gaussian sigma in pixels of the first low-res layer.
    int levels = 3;          // Half, quarter, and eighth resolution halos.
};

class Framebuffer {
    public:
        Framebuffer() : width(0), height(0) {}

        Framebuffer(int w, int h) : width(w), height(h) {
            fb.resize( width * height );
        }

        void clear();

        void setPixel( int i, int j, const Vec3& c );

        void applyBloom(const BloomSettings& settings);

        void exportAsPNG( std::string filename );

        private:

        std::vector< Vec3 > fb;
        int width, height;
};

#endif
