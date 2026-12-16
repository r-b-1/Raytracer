#include "blinn_phong_shader.h"

#include <algorithm>
#include <cmath>

#include "scene.h"
#include "shape.h"

Color BlinnPhongShader::rayColor(const HitStruct& h, const Scene& scene, int) const {
    Color out(0, 0, 0);

    // Reverse the incoming ray to point back toward the viewer.
    Vec3 viewDir = unit_vector(-h.ray_direction());

    for (const auto& light : lights()) {
        Vec3 lightDir = unit_vector(light->position() - h.p());

        // Suppress the highlight on the unlit side.
        float nDotl = dot(h.normal(), lightDir);
        if (nDotl <= 0.0f)
            continue;

        // Reject on the cheap dot product before paying for a shadow ray.
        if (occluded(scene, h.p(), h.normal(), light->position()))
            continue;

        Vec3 halfVector = unit_vector(lightDir + viewDir);

        float nDoth = std::max(0.0f, dot(h.normal(), halfVector));
        float highlight = std::pow(nDoth, shininess_) * specular_strength_;

        out += light->intensity() * light->attenuation(h.p()) * (baseColor_ * nDotl + Color(highlight, highlight, highlight));
    }

    return out;
}
