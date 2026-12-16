#include "ice_shader.h"

#include <algorithm>
#include <cmath>

#include "scene.h"
#include "shape.h"

namespace {

float hash2D(int x, int y) {
    unsigned int h = static_cast<unsigned int>(x) * 374761393u
                   + static_cast<unsigned int>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffffu) / 16777216.0f;
}

float valueNoise2D(float x, float y) {
    const float fx = std::floor(x);
    const float fy = std::floor(y);
    const int ix = static_cast<int>(fx);
    const int iy = static_cast<int>(fy);
    const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float tx = ease(x - fx);
    const float ty = ease(y - fy);
    const auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };

    const float c00 = hash2D(ix, iy);
    const float c10 = hash2D(ix + 1, iy);
    const float c01 = hash2D(ix, iy + 1);
    const float c11 = hash2D(ix + 1, iy + 1);
    return lerp(lerp(c00, c10, tx), lerp(c01, c11, tx), ty);
}

float smoothstep(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

Color IceShader::rayColor(const HitStruct& h, const Scene& scene, int depth) const {
    const Vec3 normal = unit_vector(h.normal());
    const Vec3 incident = unit_vector(h.ray_direction());
    const Vec3 viewDir = -incident;

    const float cosTheta = std::clamp(dot(normal, viewDir), 0.0f, 1.0f);
    const float fresnel =
        fresnelF0_ + (1.0f - fresnelF0_) * std::pow(1.0f - cosTheta, 5.0f);

    // Two scales of value noise make soft, irregular frost patches; a second
    // mask concentrates frost around the shoreline so the pond reads as a
    // frozen body rather than a blue mirror.
    const Point3& p = h.p();
    const float n1 = valueNoise2D(p.x() * 0.62f + 3.1f, p.z() * 0.62f - 1.7f);
    const float n2 = valueNoise2D(p.x() * 1.9f - 8.0f, p.z() * 1.9f + 5.0f);
    const float noise = 0.68f * n1 + 0.32f * n2;

    const float ex = p.x() / pondRadiusX_;
    const float ez = p.z() / pondRadiusZ_;
    const float normalizedRadius = std::sqrt(ex * ex + ez * ez);

    const float patches = smoothstep(0.56f, 0.69f, noise) * 0.68f;
    const float shoreline = smoothstep(0.72f, 0.97f, normalizedRadius)
                          * (0.62f + 0.38f * noise);
    const float frost = std::clamp(std::max(patches, shoreline), 0.0f, 1.0f);

    const Color albedo = iceColor_ * (1.0f - frost) + frostColor_ * frost;
    Color out(0, 0, 0);

    // Mirror-like sky, snowman, and bulb reflections. A small gain makes the
    // low-angle aurora and bulb reflections read on the dark ice. Frost
    // scatters most reflection away, leaving soft white patches near the edge.
    if (depth > 0) {
        const Vec3 reflected = unit_vector(reflect(incident, normal));
        const Color mirror = trace(scene, Ray(p, reflected), depth - 1);
        const float reflectionWeight = std::min(
            1.0f, 1.18f * fresnel * (1.0f - 0.80f * frost));
        out += mirror * reflectionWeight;
    }

    Color direct(0, 0, 0);
    for (const auto& light : lights()) {
        const Vec3 lightDir = unit_vector(light->position() - p);
        const float nDotl = dot(normal, lightDir);
        if (nDotl <= 0.0f)
            continue;
        if (occluded(scene, p, normal, light->position()))
            continue;

        const Color radiance = light->intensity() * light->attenuation(p);
        // Frost is porous snow rather than solid ice, so its diffuse response
        // is lifted a little to keep the frosted rim pale against the ice.
        direct += radiance * ((albedo * (1.0f + 0.75f * frost)) * nDotl);

        // Clear ice keeps a tight glossy highlight from nearby bulbs.
        if (frost < 0.85f) {
            const Vec3 halfVector = unit_vector(lightDir + viewDir);
            const float nDoth = std::max(0.0f, dot(normal, halfVector));
            const float highlight = std::pow(nDoth, 180.0f) * 1.0f
                                  * (1.0f - frost);
            direct += radiance * (highlight * Color(1, 1, 1));
        }
    }

    out += (1.0f - fresnel) * direct;
    return out;
}