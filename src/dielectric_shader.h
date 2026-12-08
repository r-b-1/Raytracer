#ifndef DIELECTRIC_SHADER_H
#define DIELECTRIC_SHADER_H

#include "shader.h"

// Refractive glass. Splits between transmission and reflection by the Fresnel
// term at the hit, so grazing angles mirror and head-on angles see through.
class DielectricShader : public Shader {
public:
    // ior 1.5 is window glass; tint multiplies transmitted light only.
    explicit DielectricShader(float refractiveIndex = 1.5f,
                              const Color& tint = Color(1, 1, 1))
        : refractiveIndex_(refractiveIndex), tint_(tint) {}

    Color rayColor(const HitStruct& h, const Scene& scene, int depth) const override;

private:
    float refractiveIndex_;
    Color tint_;
};

#endif
