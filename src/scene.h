#ifndef SCENE_H
#define SCENE_H

#include <limits>
#include <memory>
#include <vector>
#include <functional>

#include "point_light.h"
#include "shape.h"

class Camera;

class Scene {
public:
    std::vector<std::shared_ptr<Shape>> objects;
    std::vector<std::shared_ptr<Camera>> cameras;
    std::vector<std::shared_ptr<Light>> lights;

    PointLight light;

    std::function<Color(const Vec3&)> sky;

    bool intersect(const Ray& r, float tmin, float& tmax, HitStruct& hit) const {
        bool found = false;

        for (const auto& object : objects) {
            if (!object->bounding_box().hit(r, interval(tmin, tmax))) // Uses aabb to check if the bb is hit, if not there is no object hit
                continue;

            HitStruct candidate;

            if (object->intersect(r, tmin, tmax, candidate)) { // Adding more object intersect
                tmax = candidate.t();
                hit = candidate;
                found = true;
            }
        }

        return found;
    }
};


inline Color trace(const Scene& scene, const Ray& r, int depth) {
    if (depth <= 0)
        return Color(0, 0, 0); // Out of bounces, absorbing rather than recursing.

    float tmax = std::numeric_limits<float>::infinity();
    HitStruct rec;

    if (scene.intersect(r, k_min_hit_t, tmax, rec)) {
        if (rec.shader())
            return rec.shader()->rayColor(rec, scene, depth);
        return 0.5f * (rec.normal() + Color(1, 1, 1)); // Fallback for an unshaded hit.
    }

    if (scene.sky)
        return scene.sky(r.direction());
    return sky_color(r.direction());
}

    // True when something blocks the line from p to light_pos. Transmissive
    // materials (glass, ice) are skipped: they let light through, and treating
    // them as opaque leaves the ground under an ice body unlit, so the ice ends up
    // refracting and scattering that darkness instead of the snow it sits on.
inline bool occluded(const Scene& scene, const Point3& p, const Vec3& normal,
                     const Point3& light_pos) {
    const Vec3 to_light = light_pos - p;

    // Step off the surface before testing. Without this the shadow ray starts
    // exactly on the surface it is testing and hits it immediately, so
    // everything would read as shadowed.
    const Point3 origin = p + k_shadow_eps * normal;

    // Shape::intersect reports t in units of the direction vector, so the
    // direction must be normalized before tmax can be a distance. Left
    // unnormalized, tmax would be squared by |direction| and the ray would
    // reach far past the light.
    const Vec3 direction = unit_vector(to_light);
    float tmax = to_light.length();

    HitStruct rec;
    while (scene.intersect(Ray(origin, direction), k_min_hit_t, tmax, rec)) {
        const auto& shader = rec.shader();
        if (!shader || (shader->castsShadow() && !shader->isTransmissive()))
            return true;

        // Keep looking past the transparent surface; its t is in units of the
        // normalized direction, so this is a distance.
        tmax = rec.t() - k_shadow_eps;
    }

    return false;
}

#endif
