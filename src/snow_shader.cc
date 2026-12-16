#include "snow_shader.h"

#include <algorithm>
#include <cmath>

#include "scene.h"
#include "shape.h"

Color SnowShader::rayColor(const HitStruct& h, const Scene& scene, int) const {
    Color out(0, 0, 0);

    const Vec3 normal = unit_vector(h.normal());
    const Vec3 viewDir = unit_vector(-h.ray_direction());
    const float wrapDenom = 1.0f + wrap_;

    for (const auto& light : lights()) {
        const Vec3 toLight = light->position() - h.p();
        const Vec3 lightDir = unit_vector(toLight);
        const float nDotl = dot(normal, lightDir);
        const Color radiance = light->intensity() * light->attenuation(h.p());

        // Light that reaches the surface directly. The wrapped lobe keeps a
        // little energy near grazing angles instead of cutting off hard.
        const float wrapped = std::clamp((nDotl + wrap_) / wrapDenom, 0.0f, 1.0f);
        if (wrapped > 0.0f && !occluded(scene, h.p(), normal, light->position())) {
            out += radiance * (baseColor_ * wrapped);

            if (nDotl > 0.0f) {
                const Vec3 halfVector = unit_vector(lightDir + viewDir);
                const float nDoth = std::max(0.0f, dot(normal, halfVector));
                const float highlight =
                    std::pow(nDoth, shininess_) * specularStrength_;
                out += radiance * (specular_ * highlight);
            }
        }

        // Backlit scattering. At a point on a sphere, the chord along the
        // light direction is -2 * radius * (normal . light). Near the
        // silhouette the chord is short, so more light escapes; through the
        // middle of a snowball it is thick enough to stay nearly opaque.
        if (sphereRadius_ > 0.0f && scatterStrength_ > 0.0f && nDotl < 0.0f) {
            const float chord = -2.0f * sphereRadius_ * nDotl;
            const float transmittance =
                std::exp(-scatterSigma_ * chord);
            const float backFacing = -nDotl;
            out += radiance
                 * (scatterColor_ * (scatterStrength_ * backFacing * transmittance));
        }
    }

    return out;
}