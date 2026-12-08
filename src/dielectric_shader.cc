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
} // namespace

Color DielectricShader::rayColor(const HitStruct& h, const Scene& scene, int depth) const {
    // Camera rays carry an unnormalized direction (see PerspectiveCamera::make_ray),
    // and the refraction math only holds for unit vectors.
    const Vec3 incident = unit_vector(h.ray_direction());
    const Vec3 normal = h.normal(); // already flipped to face the incident ray

    // n1/n2: entering the material, or leaving it when we hit the far wall.
    const float eta = h.front_face() ? 1.0f / refractiveIndex_ : refractiveIndex_;
    const float cosTheta = std::min(1.0f, -dot(incident, normal));

    const Vec3 transmitted = refract(incident, normal, eta);
    const bool totalInternalReflection = transmitted.length_squared() == 0.0f;

    // Reflection is untinted; the tint belongs to the light that goes through.
    if (totalInternalReflection || schlick(cosTheta, eta) > random_float())
        return trace(scene, Ray(h.p(), reflect(incident, normal)), depth - 1);

    return tint_ * trace(scene, Ray(h.p(), transmitted), depth - 1);
}
