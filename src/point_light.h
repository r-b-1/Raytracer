#ifndef POINT_LIGHT_H
#define POINT_LIGHT_H

#include "color.h"
#include "light.h"
#include "vec3.h"

// Point light: a position plus how brightly it radiates in each channel.
class PointLight : public Light {
public:
    PointLight() = default;
    explicit PointLight(const Point3& position) : position_(position) {}
    PointLight(const Point3& position, const Color& intensity, float falloff_radius = 0.0f)
        : position_(position), intensity_(intensity), falloff_radius_(falloff_radius) {}

    const Point3& position() const override { return position_; }
    void set_position(const Point3& position) { position_ = position; }

    // Radiance multiplier; white by default.
    const Color& intensity() const override { return intensity_; }
    void set_intensity(const Color& intensity) { intensity_ = intensity; }

    float falloff_radius() const { return falloff_radius_; }
    void set_falloff_radius(float radius) { falloff_radius_ = radius; }

    float attenuation(const Point3& p) const override {
        if (falloff_radius_ <= 0.0f)
            return 1.0f;
        const float r2 = falloff_radius_ * falloff_radius_;
        const float d2 = (p - position_).length_squared();
        return r2 / (r2 + d2);
    }

private:
    Point3 position_ = Point3(0, 10, 5);
    Color intensity_ = Color(1, 1, 1);
    float falloff_radius_ = 0.0f;
};

#endif
