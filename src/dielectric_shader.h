#ifndef DIELECTRIC_SHADER_H
#define DIELECTRIC_SHADER_H

#include "point_light.h"
#include "shader.h"

// Refractive glass. Splits between transmission and reflection by the Fresnel
// term at the hit, so grazing angles mirror and head-on angles see through.
class DielectricShader : public Shader {
public:
    // ior 1.5 is window glass; tint multiplies transmitted light only.
    explicit DielectricShader(float refractiveIndex = 1.5f,
                              const Color& tint = Color(1, 1, 1),
                              float roughness = 0.0f,
                              float cloudiness = 0.0f,
                              const PointLight& light = PointLight())
        : Shader(light),
          refractiveIndex_(refractiveIndex),
          tint_(tint),
          roughness_(roughness),
          cloudiness_(cloudiness),
          insideRoughness_(roughness),
          insideCloudiness_(cloudiness) {}

    // Optional insideRoughness / insideCloudiness override the surface
    // properties when a ray is leaving the material (h.front_face() is false).
    // A snow globe uses clear glass on entry and a frostier interior so the
    // storm texture appears when viewed from inside without hiding the scene
    // from outside. Negative values keep the outer values.
    DielectricShader(float refractiveIndex,
                     const Color& tint,
                     float roughness,
                     float cloudiness,
                     const std::vector<std::shared_ptr<Light>>& lights,
                     float insideRoughness = -1.0f,
                     float insideCloudiness = -1.0f)
        : Shader(lights),
          refractiveIndex_(refractiveIndex),
          tint_(tint),
          roughness_(roughness),
          cloudiness_(cloudiness),
          insideRoughness_(insideRoughness < 0.0f ? roughness : insideRoughness),
          insideCloudiness_(insideCloudiness < 0.0f ? cloudiness : insideCloudiness) {}

    Color rayColor(const HitStruct& h, const Scene& scene, int depth) const override;

    bool isTransmissive() const override { return true; }

private:

    Color bodyScatter(const HitStruct& h, const Scene& scene) const;

    float refractiveIndex_;
    Color tint_;
    float roughness_;
    float cloudiness_;
    float insideRoughness_;
    float insideCloudiness_;
};

#endif
