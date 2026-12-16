#include "dielectric_shader.h"

#include <algorithm>
#include <cmath>

#include "scene.h"

namespace {
// Schlick's approximation of the Fresnel reflectance.
float schlick(float cosTheta, float eta) {
    float r0 = (1.0f - eta) / (1.0f + eta);
    r0 *= r0;
    return r0 + (1.0f - r0) * std::pow(1.0f - cosTheta, 5.0f);
}
// Tilts a unit normal within a cone of the given radius, staying in the same
// hemisphere. Frosted ice scatters its highlight and the image it transmits
// this way instead of keeping both mirror sharp.
Vec3 roughen(const Vec3& normal, float roughness) {
    if (roughness <= 0.0f)
        return normal;

    const Vec3 tilted = unit_vector(normal + roughness * random_unit_vector());
    return dot(tilted, normal) > 0.0f ? tilted : normal;
}

// Deterministic pseudo-random value in [0, 1) for an integer lattice point.
float lattice_value(int x, int y, int z) {
    unsigned int h = static_cast<unsigned int>(x) * 374761393u
                   + static_cast<unsigned int>(y) * 668265263u
                   + static_cast<unsigned int>(z) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffffu) / 16777216.0f;
}

// Trilinearly interpolated value noise in [0, 1).
float value_noise(const Vec3& p) {
    const float fx = std::floor(p.x());
    const float fy = std::floor(p.y());
    const float fz = std::floor(p.z());
    const int x = static_cast<int>(fx);
    const int y = static_cast<int>(fy);
    const int z = static_cast<int>(fz);

    // Smoothstep the fractions so the lattice does not show as visible cells.
    const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float tx = ease(p.x() - fx);
    const float ty = ease(p.y() - fy);
    const float tz = ease(p.z() - fz);

    const auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };

    const float c00 = lerp(lattice_value(x, y, z),         lattice_value(x + 1, y, z),         tx);
    const float c10 = lerp(lattice_value(x, y + 1, z),     lattice_value(x + 1, y + 1, z),     tx);
    const float c01 = lerp(lattice_value(x, y, z + 1),     lattice_value(x + 1, y, z + 1),     tx);
    const float c11 = lerp(lattice_value(x, y + 1, z + 1), lattice_value(x + 1, y + 1, z + 1), tx);

    return lerp(lerp(c00, c10, ty), lerp(c01, c11, ty), tz);
}

// Two octaves of value noise over world space: ice is not uniformly foggy, it
// has patches of clearer and cloudier material. Returns roughly [0, 1].
float grain(const Vec3& p) {
    const Vec3 scaled = 4.0f * p;
    return 0.7f * value_noise(scaled) + 0.3f * value_noise(2.3f * scaled);
}

} // namespace

Color DielectricShader::rayColor(const HitStruct& h, const Scene& scene, int depth) const {
    // Camera rays carry an unnormalized direction (see PerspectiveCamera::make_ray),
    // and the refraction math only holds for unit vectors.
    const Vec3 incident = unit_vector(h.ray_direction());
    const float surfaceRoughness =
        h.front_face() ? roughness_ : insideRoughness_;
    const float surfaceCloudiness =
        h.front_face() ? cloudiness_ : insideCloudiness_;
    const Vec3 normal = roughen(h.normal(), surfaceRoughness); // already flipped to face the incident ray

    // n1/n2: entering the material, or leaving it when we hit the far wall.
    const float eta = h.front_face() ? 1.0f / refractiveIndex_ : refractiveIndex_;
    const float cosTheta = std::min(1.0f, -dot(incident, normal));

    const Vec3 transmitted = refract(incident, normal, eta);
    const bool totalInternalReflection = transmitted.length_squared() == 0.0f;

    // Reflection is untinted; the tint belongs to the light that goes through.
    if (totalInternalReflection || schlick(cosTheta, eta) > random_float())
        return trace(scene, Ray(h.p(), reflect(incident, normal)), depth - 1);

    const float cloudy = surfaceCloudiness * (0.35f + 0.65f * grain(h.p()));
    if (cloudy <= 0.0f)
        return tint_ * trace(scene, Ray(h.p(), transmitted), depth - 1);

    const Color scattered = bodyScatter(h, scene);
    if (cloudy >= 1.0f)
        return scattered;

    const Color through = tint_ * trace(scene, Ray(h.p(), transmitted), depth - 1);
    return (1.0f - cloudy) * through + cloudy * scattered;
}

Color DielectricShader::bodyScatter(const HitStruct& h, const Scene& scene) const {
    Color out(0, 0, 0);

    for (const auto& light : lights()) {
        const Vec3 lightDir = unit_vector(light->position() - h.p());

        // Same direct lighting the opaque materials use, with the tint acting
        // as the body's albedo.
        const float nDotl = std::max(0.0f, dot(h.normal(), lightDir));
        if (nDotl <= 0.0f)
            continue;

        if (occluded(scene, h.p(), h.normal(), light->position()))
            continue;

        out += light->intensity() * light->attenuation(h.p()) * (tint_ * nDotl);
    }

    return out;
}
