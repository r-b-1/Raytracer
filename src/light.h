#pragma once

#include "color.h"
#include "vec3.h"

class Light {
public:
    virtual ~Light() = default;
    virtual const Point3& position() const = 0;
    virtual const Color& intensity() const = 0;
    virtual float attenuation(const Point3& p) const {
        (void)p;
        return 1.0f; // Default returns no attenuation
    }
};
