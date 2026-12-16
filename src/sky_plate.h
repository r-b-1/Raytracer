#ifndef SKY_PLATE_H
#define SKY_PLATE_H

#include <string>
#include <vector>

#include "color.h"
#include "vec3.h"

// A photographic sky plate used as a scene background. It is projected around
// the viewer by azimuth and elevation, with the bottom of the image sitting on
// the horizon. Rays above the plate or outside its azimuth range miss it, so
// the scene can blend it into a procedural night gradient.
class SkyPlate {
public:
    bool load(const std::string& path, std::string& error);

    bool loaded() const { return !pixels_.empty(); }

    // viewForward points from the camera toward the scene. The horizontal
    // projection of that direction is the center of the plate.
    void setProjection(const Vec3& viewForward,
                       float halfAzimuthRadians,
                       float topElevationRadians,
                       float exposure);

    bool sample(const Vec3& direction, Color& color) const;

private:
    int width_ = 0;
    int height_ = 0;
    std::vector<Color> pixels_;

    Vec3 forward_{0, 0, -1};
    Vec3 right_{1, 0, 0};
    float halfAzimuth_ = 0.7f;
    float topElevation_ = 0.55f;
    float exposure_ = 1.0f;
};

#endif