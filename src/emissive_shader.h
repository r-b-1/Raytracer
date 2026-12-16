#ifndef EMISSIVE_SHADER_H
#define EMISSIVE_SHADER_H

#include "shader.h"

// A light source that is visible to camera rays. Emission may exceed 1 so the
// bloom pass has HDR values to work with; export still clamps the final image.
// Its geometry does not cast shadows, because each bulb is paired with a point
// light placed inside it and the bulb must not shadow its own light.
class EmissiveShader : public Shader {
public:
    explicit EmissiveShader(const Color& emission = Color(1, 1, 1))
        : emission_(emission) {}

    Color rayColor(const HitStruct&, const Scene&, int) const override {
        return emission_;
    }

    bool castsShadow() const override { return false; }

    const Color& emission() const { return emission_; }

private:
    Color emission_;
};

#endif