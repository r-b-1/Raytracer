#ifndef ICE_SHADER_H
#define ICE_SHADER_H

#include "shader.h"

// Frozen pond surface: Fresnel-weighted mirror reflection over a dark, cool
// diffuse body, broken up by procedural frost patches and a frosted shoreline.
class IceShader : public Shader {
public:
    IceShader(const Color& iceColor,
              const Color& frostColor,
              float fresnelF0,
              float pondRadiusX,
              float pondRadiusZ,
              const std::vector<std::shared_ptr<Light>>& lights)
        : Shader(lights),
          iceColor_(iceColor),
          frostColor_(frostColor),
          fresnelF0_(fresnelF0),
          pondRadiusX_(pondRadiusX),
          pondRadiusZ_(pondRadiusZ) {}

    Color rayColor(const HitStruct& h, const Scene& scene, int depth) const override;

private:
    Color iceColor_;
    Color frostColor_;
    float fresnelF0_;
    float pondRadiusX_;
    float pondRadiusZ_;
};

#endif