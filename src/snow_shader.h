#ifndef SNOW_SHADER_H
#define SNOW_SHADER_H

#include "shader.h"

// Snow with a cheap, art-directable subsurface approximation:
//   * wrapped diffuse softens the diffuse falloff toward the terminator;
//   * a backlit transmission lobe lets light on the far side of a snowball
//     scatter through the thin silhouette.
//
// The transmission lobe uses the analytic chord length through a sphere when
// one is supplied. Snow on open surfaces (the ground plane, for example) uses
// wrapped diffuse only. This is not a volumetric random walk; it just captures
// the soft, slightly translucent look of snow without changing the renderer
// into a participating-media path tracer.
class SnowShader : public Shader {
public:
    SnowShader(const Color& baseColor,
               const Color& specular,
               float shininess,
               float specularStrength,
               float wrap,
               const Color& scatterColor,
               float scatterStrength,
               float scatterSigma,
               float sphereRadius,
               const std::vector<std::shared_ptr<Light>>& lights)
        : Shader(lights),
          baseColor_(baseColor),
          specular_(specular),
          shininess_(shininess),
          specularStrength_(specularStrength),
          wrap_(wrap),
          scatterColor_(scatterColor),
          scatterStrength_(scatterStrength),
          scatterSigma_(scatterSigma),
          sphereRadius_(sphereRadius) {}

    Color rayColor(const HitStruct& h, const Scene& scene, int depth) const override;

private:
    Color baseColor_;
    Color specular_;
    float shininess_;
    float specularStrength_;
    float wrap_;
    Color scatterColor_;
    float scatterStrength_;
    float scatterSigma_;
    float sphereRadius_;
};

#endif