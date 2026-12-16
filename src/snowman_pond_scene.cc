#include "snowman_pond_scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

#include "bvh.h"
#include "blinn_phong_shader.h"
#include "dielectric_shader.h"
#include "emissive_shader.h"
#include "ice_shader.h"
#include "lambertian_shader.h"
#include "perspective_camera.h"
#include "point_light.h"
#include "scene.h"
#include "sky_plate.h"
#include "snow_shader.h"
#include "sphere.h"
#include "triangle.h"

namespace {

constexpr float kPi = 3.14159265358979323846f;

// The pedestal raises the snow globe's interior above the outside snow. The
// interior snow floor sits at kBaseTopY and the wooden top is a few thousandths
// below it, leaving a visible wooden rim outside the glass.
constexpr float kBaseTopY = 0.64f;
constexpr float kBaseWoodTopY = 0.632f;
constexpr float kPlinthHeight = 0.22f;
constexpr float kBasePlinthRadius = 8.78f;
constexpr float kBaseDrumRadius = 8.42f;
constexpr float kInteriorSnowRadius = 7.855f;

constexpr float kIceY = 0.012f;
constexpr float kPondRadiusX = 4.45f;
constexpr float kPondRadiusZ = 4.05f;
constexpr int kPondSegments = 112;

constexpr float kPostX = 5.15f;
constexpr float kPostZ = 0.0f;
constexpr float kPostHeight = 4.15f;
constexpr float kPostRadius = 0.16f;

constexpr float kCableLowY = 2.70f;
constexpr float kCableEndY = 3.98f;
constexpr float kBulbRadius = 0.074f;
constexpr float kBulbHang = 0.065f;

// Glass globe that turns the pond into a snow globe. It sits on the pedestal:
// at y = kBaseTopY its cross-section matches the interior snow disc, and the
// lower half is hidden inside the pedestal and outside snow.
constexpr float kGlobeRadius = 8.0f;
const Point3 kGlobeCenter(0.0f, kBaseTopY + 1.5f, 0.0f);

// The original snowman scene sits with its bottom snowball centered at local
// y = 0 and its base touching the old ground at y = -0.5. Adding this offset
// puts the same snowman, at the same scale, on the raised ice inside the globe.
const Point3 kSnowmanOffset(0.0f, kBaseTopY + kIceY + 0.5f, 1.0f);

Color night_gradient(const Vec3& direction) {
    const float t = std::clamp(unit_vector(direction).y(), 0.0f, 1.0f);
    const Color horizon(0.022f, 0.036f, 0.075f);
    const Color zenith(0.003f, 0.007f, 0.020f);
    return (1.0f - t) * horizon + t * zenith;
}

Color warm_white_bulb() { return Color(9.0f, 5.8f, 2.2f); }
Color red_bulb() { return Color(9.0f, 0.55f, 0.28f); }
Color green_bulb() { return Color(1.0f, 9.0f, 1.6f); }
Color blue_bulb() { return Color(0.45f, 1.5f, 10.0f); }
Color gold_bulb() { return Color(9.0f, 4.3f, 0.45f); }

// The middle seven bulbs, directly above the snowman, are warm white. The
// selected indices (3, 7, 17, 21) are the ones that also get real point lights,
// so their colors are pinned to blue, red, gold, and green respectively.
Color bulb_emission(int index) {
    if (index >= 9 && index <= 15)
        return warm_white_bulb();
    switch (index) {
    case 3: return blue_bulb();
    case 7: return red_bulb();
    case 17: return gold_bulb();
    case 21: return green_bulb();
    default: break;
    }
    static const std::array<Color, 4> palette = {
        red_bulb(), green_bulb(), gold_bulb(), blue_bulb()};
    return palette[static_cast<size_t>(index) % palette.size()];
}

Color light_from_bulb(const Color& emission, float peakIntensity) {
    const float peak = std::max(emission.x(), std::max(emission.y(), emission.z()));
    if (peak <= 0.0f)
        return Color(0, 0, 0);
    return emission * (peakIntensity / peak);
}

// Solve a * (cosh(L / a) - 1) = sag for the catenary scale a. The left side
// decreases monotonically with a, so bisection is enough.
float solve_catenary_scale(float halfSpan, float sag) {
    auto residual = [halfSpan, sag](float a) {
        return a * (std::cosh(halfSpan / a) - 1.0f) - sag;
    };
    float lo = 0.05f;
    float hi = 2000.0f;
    for (int i = 0; i < 100; ++i) {
        const float mid = 0.5f * (lo + hi);
        if (residual(mid) > 0.0f)
            lo = mid;
        else
            hi = mid;
    }
    return 0.5f * (lo + hi);
}

void add_square(Scene& scene, const Point3& origin, const Vec3& u, const Vec3& v,
                const std::shared_ptr<Shader>& shader) {
    scene.objects.push_back(
        std::make_shared<Triangle>(origin, origin + u, origin + u + v, shader));
    scene.objects.push_back(
        std::make_shared<Triangle>(origin, origin + u + v, origin + v, shader));
}

void add_quad(Scene& scene, const Point3& a, const Point3& b,
              const Point3& c, const Point3& d,
              const std::shared_ptr<Shader>& shader) {
    scene.objects.push_back(std::make_shared<Triangle>(a, b, c, shader));
    scene.objects.push_back(std::make_shared<Triangle>(a, c, d, shader));
}

// A polyline extruded as a thin four-sided tube. Used for the light string.
void add_tube(Scene& scene, const std::vector<Point3>& centers, float radius,
              const std::shared_ptr<Shader>& shader) {
    constexpr int sides = 4;
    std::vector<std::array<Point3, sides>> rings;
    rings.reserve(centers.size());

    for (size_t i = 0; i < centers.size(); ++i) {
        const Point3 before = centers[i == 0 ? 0 : i - 1];
        const Point3 after = centers[i + 1 == centers.size() ? i : i + 1];
        const Vec3 tangent = unit_vector(after - before);

        Vec3 n1(0.0f, 0.0f, 1.0f);
        if (std::fabs(dot(tangent, n1)) > 0.95f)
            n1 = Vec3(1.0f, 0.0f, 0.0f);
        const Vec3 n2 = unit_vector(cross(tangent, n1));

        std::array<Point3, sides> ring;
        for (int j = 0; j < sides; ++j) {
            const float angle = 2.0f * kPi * static_cast<float>(j) / sides;
            ring[j] = centers[i]
                    + radius * (std::cos(angle) * n1 + std::sin(angle) * n2);
        }
        rings.push_back(ring);
    }

    for (size_t i = 0; i + 1 < rings.size(); ++i) {
        for (int j = 0; j < sides; ++j) {
            const int jNext = (j + 1) % sides;
            add_quad(scene, rings[i][j], rings[i + 1][j],
                     rings[i + 1][jNext], rings[i][jNext], shader);
        }
    }
}

void add_cylinder(Scene& scene, const Point3& base, float radius, float height,
                  int sides, const std::shared_ptr<Shader>& shader) {
    std::vector<Point3> lower;
    std::vector<Point3> upper;
    lower.reserve(sides);
    upper.reserve(sides);
    for (int i = 0; i < sides; ++i) {
        const float angle = 2.0f * kPi * static_cast<float>(i) / sides;
        const float x = base.x() + radius * std::cos(angle);
        const float z = base.z() + radius * std::sin(angle);
        lower.emplace_back(x, base.y(), z);
        upper.emplace_back(x, base.y() + height, z);
    }
    for (int i = 0; i < sides; ++i) {
        const int next = (i + 1) % sides;
        add_quad(scene, lower[i], lower[next], upper[next], upper[i], shader);
    }
    const Point3 topCenter(base.x(), base.y() + height, base.z());
    const Point3 bottomCenter(base.x(), base.y(), base.z());
    for (int i = 0; i < sides; ++i) {
        const int next = (i + 1) % sides;
        scene.objects.push_back(
            std::make_shared<Triangle>(topCenter, upper[i], upper[next], shader));
        scene.objects.push_back(
            std::make_shared<Triangle>(bottomCenter, lower[next], lower[i], shader));
    }
}

// Flat circular fan, normal pointing up. Used for the snow floor on top of the
// snow-globe pedestal.
void add_disc(Scene& scene, const Point3& center, float radius, int sides,
              const std::shared_ptr<Shader>& shader) {
    for (int i = 0; i < sides; ++i) {
        const float a0 = 2.0f * kPi * static_cast<float>(i) / sides;
        const float a1 = 2.0f * kPi * static_cast<float>(i + 1) / sides;
        const Point3 p0(center.x() + radius * std::cos(a0), center.y(),
                        center.z() + radius * std::sin(a0));
        const Point3 p1(center.x() + radius * std::cos(a1), center.y(),
                        center.z() + radius * std::sin(a1));
        scene.objects.push_back(
            std::make_shared<Triangle>(center, p1, p0, shader));
    }
}

// Cone with its circular base centred at baseCenter and its apex height above.
void add_cone(Scene& scene, const Point3& baseCenter, float radius, float height,
              int sides, const std::shared_ptr<Shader>& shader,
              bool capBottom = true) {
    const Point3 apex(baseCenter.x(), baseCenter.y() + height, baseCenter.z());
    std::vector<Point3> ring;
    ring.reserve(sides);
    for (int i = 0; i < sides; ++i) {
        const float angle = 2.0f * kPi * static_cast<float>(i) / sides;
        ring.emplace_back(baseCenter.x() + radius * std::cos(angle),
                          baseCenter.y(),
                          baseCenter.z() + radius * std::sin(angle));
    }
    for (int i = 0; i < sides; ++i) {
        const int next = (i + 1) % sides;
        scene.objects.push_back(
            std::make_shared<Triangle>(ring[i], ring[next], apex, shader));
        if (capBottom) {
            scene.objects.push_back(
                std::make_shared<Triangle>(baseCenter, ring[next], ring[i], shader));
        }
    }
}

// A stylized snow-dusted evergreen: a wooden trunk using the post material and
// four overlapping needle tiers, each with a white cone of snow on top.
void add_pine_tree(Scene& scene, const Point3& base, float scale,
                   const std::shared_ptr<Shader>& wood,
                   const std::shared_ptr<Shader>& needles,
                   const std::shared_ptr<Shader>& snow) {
    const float trunkHeight = 1.25f * scale;
    add_cylinder(scene, base, 0.18f * scale, trunkHeight, 8, wood);

    for (int tier = 0; tier < 4; ++tier) {
        const float tierBaseY =
            base.y() + (0.85f + static_cast<float>(tier) * 1.08f) * scale;
        const float tierRadius =
            (1.65f - static_cast<float>(tier) * 0.28f) * scale;
        const float tierHeight =
            (1.95f - static_cast<float>(tier) * 0.06f) * scale;
        const Point3 tierBase(base.x(), tierBaseY, base.z());

        add_cone(scene, tierBase, tierRadius, tierHeight, 16, needles);

        // Snow covers the upper portion of each tier and droops slightly wider
        // than the needles underneath, like snow on branches.
        const Point3 snowBase(base.x(),
                              tierBaseY + 0.42f * tierHeight,
                              base.z());
        add_cone(scene, snowBase, 0.72f * tierRadius, 0.62f * tierHeight,
                 16, snow, false);
    }
}

std::shared_ptr<SnowShader> make_snow_shader(
    const Color& baseColor, float specularStrength,
    const std::vector<std::shared_ptr<Light>>& lights,
    float sphereRadius = 0.0f, float scatterStrength = 0.0f) {
    return std::make_shared<SnowShader>(
        baseColor, Color(1, 1, 1), 64.0f, specularStrength,
        0.30f,                       // wrapped diffuse
        Color(0.66f, 0.83f, 1.0f),   // blue scattering tint
        scatterStrength, 2.6f,       // scattering strength and attenuation
        sphereRadius, lights);
}

// The original snowman from the existing snowman scene, translated onto the
// pond. Proportions, local positions, and the clear ice bubble around its head
// are unchanged; only the snow gains the scattering lobe.
void add_original_snowman(
    Scene& scene, const Point3& offset,
    const std::vector<std::shared_ptr<Light>>& lights) {
    const Color snowColor(0.95f, 0.95f, 0.95f);

    // Body, using one scattering shader per ball so each knows its own radius.
    const Point3 baseCenter = offset + Point3(0.0f, 0.0f, -1.0f);
    const Point3 midCenter = offset + Point3(0.0f, 0.75f, -1.0f);
    const Point3 headCenter = offset + Point3(0.0f, 1.25f, -1.0f);
    scene.objects.push_back(std::make_shared<Sphere>(
        baseCenter, 0.5f,
        make_snow_shader(snowColor, 0.5f, lights, 0.5f, 3.0f)));
    scene.objects.push_back(std::make_shared<Sphere>(
        midCenter, 0.4f,
        make_snow_shader(snowColor, 0.5f, lights, 0.4f, 3.0f)));
    scene.objects.push_back(std::make_shared<Sphere>(
        headCenter, 0.27f,
        make_snow_shader(snowColor, 0.5f, lights, 0.27f, 2.4f)));

    auto coal = std::make_shared<LambertianShader>(
        Color(0.03f, 0.03f, 0.03f), lights);
    auto carrot = std::make_shared<BlinnPhongShader>(
        Color(1.0f, 0.35f, 0.05f), lights, Color(1, 1, 1), 32.0f, 0.4f);

    // Buttons.
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(0.0f, 0.9f, -0.73f), 0.1f, coal));
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(0.0f, 0.75f, -0.69f), 0.1f, coal));
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(0.0f, 0.6f, -0.73f), 0.1f, coal));

    // Eyes and nose.
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(0.2f, 1.33f, -0.8f), 0.1f, coal));
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(-0.2f, 1.33f, -0.8f), 0.1f, coal));
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(0.0f, 1.2f, -0.83f), 0.1f, carrot));
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(0.0f, 1.2f, -0.73f), 0.07f, carrot));
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(0.0f, 1.2f, -0.67f), 0.06f, carrot));
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(0.0f, 1.2f, -0.59f), 0.05f, carrot));
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(0.0f, 1.2f, -0.52f), 0.04f, carrot));
    scene.objects.push_back(std::make_shared<Sphere>(
        offset + Point3(0.0f, 1.2f, -0.45f), 0.03f, carrot));
}

} // namespace

void render_snowman_pond_scene(int image_width, float aspect_ratio,
                               int samples_per_pixel,
                               const std::string& sky_path) {
    Scene scene;

    // ---------------------------------------------------------------------
    // Lights
    // ---------------------------------------------------------------------
    std::vector<std::shared_ptr<Light>> lights;

    // Cool moon as a back/rim light, so the snow's scattering lobe is visible
    // along the snowman's right edge. A faint front fill keeps the face and
    // coal details readable.
    lights.push_back(std::make_shared<PointLight>(
        Point3(-5.0f, 9.0f + kBaseTopY, -7.0f),
        Color(0.50f, 0.68f, 1.05f), 19.0f));
    lights.push_back(std::make_shared<PointLight>(
        Point3(3.5f, 4.0f + kBaseTopY, 8.0f),
        Color(0.09f, 0.125f, 0.22f), 14.0f));

    // Lay out the swag now so every material below receives the complete list
    // of lights. Shaders keep a copy of the light list at construction time.
    const float sag = kCableEndY - kCableLowY;
    const float catenaryScale = solve_catenary_scale(kPostX, sag);
    auto cableY = [catenaryScale](float x) {
        return kBaseTopY + kCableLowY + catenaryScale
             * (std::cosh(x / catenaryScale) - 1.0f);
    };

    constexpr int bulbCount = 25;
    constexpr int centerBulb = (bulbCount - 1) / 2;
    constexpr float firstBulbX = -4.6f;
    constexpr float lastBulbX = 4.6f;
    const float bulbStep = (lastBulbX - firstBulbX) / (bulbCount - 1);
    auto bulbX = [bulbStep](int index) {
        return -4.6f + bulbStep * static_cast<float>(index);
    };

    // The five bulbs that also illuminate the scene. The center one sits over
    // the snowman; the others wash the pond and snow with colored light.
    const std::array<int, 5> litBulbs = {3, 7, centerBulb, 17, 21};
    const std::array<float, 5> litPeaks = {1.15f, 1.15f, 1.30f, 1.15f, 1.10f};
    const std::array<float, 5> litFalloff = {2.8f, 2.7f, 2.15f, 2.7f, 2.8f};
    for (size_t l = 0; l < litBulbs.size(); ++l) {
        const int index = litBulbs[l];
        const float x = bulbX(index);
        const float wireY = cableY(x);
        const Color emission = bulb_emission(index);
        // Nudge the actual point light toward the camera a little so it
        // lights the snowman's face rather than only the top of its head.
        const float towardCamera = (index == centerBulb) ? 0.42f : 0.34f;
        const Point3 lightPos(x, wireY - 0.02f, kPostZ + towardCamera);
        lights.push_back(std::make_shared<PointLight>(
            lightPos, light_from_bulb(emission, litPeaks[l]), litFalloff[l]));
    }

    // ---------------------------------------------------------------------
    // Materials shared by the scene
    // ---------------------------------------------------------------------
    auto wood = std::make_shared<BlinnPhongShader>(
        Color(0.22f, 0.12f, 0.065f), lights,
        Color(0.35f, 0.28f, 0.20f), 18.0f, 0.18f);
    // The wire is a nearly black silhouette. Rendering it unlit also keeps its
    // thread-thin moon shadow from breaking into dashes across the snow.
    auto cable = std::make_shared<EmissiveShader>(Color(0.026f, 0.026f, 0.032f));
    auto groundSnow = make_snow_shader(Color(0.85f, 0.90f, 0.97f), 0.35f, lights);
    auto iceMaterial = std::make_shared<IceShader>(
        Color(0.075f, 0.13f, 0.21f), Color(0.88f, 0.93f, 1.0f),
        0.14f, kPondRadiusX, kPondRadiusZ, lights);
    auto pineNeedles = std::make_shared<BlinnPhongShader>(
        Color(0.045f, 0.16f, 0.075f), lights,
        Color(0.35f, 0.48f, 0.38f), 20.0f, 0.12f);
    auto snowCap = make_snow_shader(Color(0.86f, 0.91f, 0.98f), 0.30f, lights);

    // ---------------------------------------------------------------------
    // Ground snow and the frozen pond
    // ---------------------------------------------------------------------
    add_square(scene, Point3(-320, 0, 320), Vec3(640, 0, 0),
               Vec3(0, 0, -640), groundSnow);

    // Distant half-buried snow hills break up the horizon and hide the seam
    // where the photographic sky meets the ground.
    struct Hill {
        float x;
        float z;
        float radius;
        float rise;
    };
    const std::array<Hill, 5> hills = {{
        {-27.0f, -41.0f, 17.0f, 3.0f},
        {-10.0f, -47.0f, 21.0f, 3.4f},
        {8.0f, -43.0f, 18.0f, 2.8f},
        {25.0f, -45.0f, 19.0f, 3.2f},
        {38.0f, -38.0f, 14.0f, 2.4f},
    }};
    for (const Hill& hill : hills) {
        scene.objects.push_back(std::make_shared<Sphere>(
            Point3(hill.x, hill.rise - hill.radius, hill.z),
            hill.radius, groundSnow));
    }

    // ---------------------------------------------------------------------
    // Snow-globe pedestal and interior snow floor
    // ---------------------------------------------------------------------
    // Two stacked wooden drums, using the same wood material as the posts.
    add_cylinder(scene, Point3(0.0f, 0.0f, 0.0f), kBasePlinthRadius,
                 kPlinthHeight, 64, wood);
    add_cylinder(scene, Point3(0.0f, kPlinthHeight, 0.0f), kBaseDrumRadius,
                 kBaseWoodTopY - kPlinthHeight, 64, wood);

    // Snow floor on top of the pedestal, inside the globe. Its radius matches
    // the globe's cross-section at the pedestal top, leaving the wooden rim
    // visible around the outside of the glass.
    add_disc(scene, Point3(0.0f, kBaseTopY, 0.0f), kInteriorSnowRadius,
             kPondSegments, groundSnow);

    // Elliptical pond as a fan slightly above the interior snow so the two
    // never z-fight. Winding is (center, next, current) so the normal is up.
    const float floorIceY = kBaseTopY + kIceY;
    const Point3 iceCenter(0.0f, floorIceY, 0.0f);
    for (int i = 0; i < kPondSegments; ++i) {
        const float a0 = 2.0f * kPi * static_cast<float>(i) / kPondSegments;
        const float a1 = 2.0f * kPi * static_cast<float>(i + 1) / kPondSegments;
        const Point3 p0(kPondRadiusX * std::cos(a0), floorIceY,
                        kPondRadiusZ * std::sin(a0));
        const Point3 p1(kPondRadiusX * std::cos(a1), floorIceY,
                        kPondRadiusZ * std::sin(a1));
        scene.objects.push_back(
            std::make_shared<Triangle>(iceCenter, p1, p0, iceMaterial));
    }

    // ---------------------------------------------------------------------
    // Snow-dusted pine trees outside the globe (trunks reuse post wood)
    // ---------------------------------------------------------------------
    struct Pine {
        float x;
        float z;
        float scale;
    };
    const std::array<Pine, 8> pines = {{
        {-11.4f, -2.0f, 1.05f},
        {-13.5f, 1.8f, 0.85f},
        {-10.4f, 4.6f, 0.62f},
        {-10.6f, -9.2f, 0.95f},
        {11.3f, -2.3f, 1.10f},
        {13.8f, 1.4f, 0.86f},
        {10.6f, 4.7f, 0.60f},
        {10.8f, -9.5f, 1.00f},
    }};
    for (const Pine& pine : pines) {
        add_pine_tree(scene, Point3(pine.x, 0.0f, pine.z), pine.scale,
                      wood, pineNeedles, snowCap);
    }

    // ---------------------------------------------------------------------
    // Posts, swag, and bulbs
    // ---------------------------------------------------------------------
    for (float side : {-1.0f, 1.0f}) {
        const Point3 base(side * kPostX, kBaseTopY, kPostZ);
        add_cylinder(scene, base, kPostRadius, kPostHeight, 12, wood);

        // Small snow drift at the foot of each post.
        scene.objects.push_back(std::make_shared<Sphere>(
            Point3(side * kPostX, kBaseTopY - 0.28f, kPostZ), 0.45f, groundSnow));

        // Snow cap sitting on each post top.
        const Point3 capCenter(side * kPostX, kBaseTopY + kPostHeight + 0.01f,
                               kPostZ);
        scene.objects.push_back(std::make_shared<Sphere>(
            capCenter, 0.22f,
            make_snow_shader(Color(0.86f, 0.91f, 0.98f), 0.35f, lights,
                             0.22f, 0.9f)));
    }

    std::vector<Point3> cablePoints;
    constexpr int cableSegments = 72;
    for (int i = 0; i <= cableSegments; ++i) {
        const float x = -kPostX + 2.0f * kPostX
                      * static_cast<float>(i) / cableSegments;
        cablePoints.emplace_back(x, cableY(x), kPostZ);
    }
    add_tube(scene, cablePoints, 0.016f, cable);

    for (int i = 0; i < bulbCount; ++i) {
        const float x = bulbX(i);
        const float wireY = cableY(x);
        const Point3 bulbCenter(x, wireY - kBulbHang, kPostZ);
        scene.objects.push_back(std::make_shared<Sphere>(
            bulbCenter, kBulbRadius,
            std::make_shared<EmissiveShader>(bulb_emission(i))));
    }

    // ---------------------------------------------------------------------
    // The original snowman, unchanged except for its position and snow lobe
    // ---------------------------------------------------------------------
    add_original_snowman(scene, kSnowmanOffset, lights);

    // ---------------------------------------------------------------------
    // Snow-globe glass. Clear on entry from outside; frostier on the inside
    // face so the inside camera sees a snowy, lit backdrop through the glass.
    // ---------------------------------------------------------------------
    auto globeGlass = std::make_shared<DielectricShader>(
        1.31f, Color(0.90f, 0.96f, 1.0f),
        0.02f, 0.03f,   // outer face: clear glass so the scene shows through
        lights,
        0.24f, 0.58f);  // inner face: cloudy/textured like falling snow
    scene.objects.push_back(std::make_shared<Sphere>(
        kGlobeCenter, kGlobeRadius, globeGlass));

    // ---------------------------------------------------------------------
    // Cameras: one Scene, two shots (outside the globe and inside it)
    // ---------------------------------------------------------------------
    PerspectiveCamera outsideCam;
    outsideCam.lookfrom = Point3(0.0f, 3.45f, 30.0f);
    outsideCam.lookat = Point3(0.0f, 4.2f, 0.0f);
    outsideCam.focal_length = 2.2f;
    outsideCam.max_depth = 8;

    PerspectiveCamera insideCam;
    insideCam.lookfrom = Point3(4.0f, kBaseTopY + 2.2f, 4.1f);
    insideCam.lookat = Point3(0.0f, kBaseTopY + 1.6f, 0.0f);
    insideCam.focal_length = 1.2f;
    insideCam.max_depth = 8;

    // The target hero aspect is 16:10. Narrower outputs widen the vertical
    // field of view so the horizontal framing stays intact.
    constexpr float targetAspect = 1.6f;
    float outsidePlaneHeight = 1.45f;
    float insidePlaneHeight = 1.40f;
    if (aspect_ratio < targetAspect) {
        const float widen = targetAspect / aspect_ratio;
        outsidePlaneHeight *= widen;
        insidePlaneHeight *= widen;
    }

    const int samples = std::max(1, samples_per_pixel);
    const auto configureCamera = [&](PerspectiveCamera& camera, float planeHeight) {
        camera.image_plane_height = planeHeight;
        camera.samples_per_pixel = samples;
        camera.image_width = image_width;
        camera.aspect_ratio = aspect_ratio;
        camera.bloom.enabled = true;
        camera.bloom.threshold = 1.05f;
        camera.bloom.strength = 0.62f;
        camera.bloom.sigma = 2.2f;
        camera.bloom.levels = 3;
    };
    configureCamera(outsideCam, outsidePlaneHeight);
    configureCamera(insideCam, insidePlaneHeight);

    // The sky plate has to cover both cameras. Center it on the outside
    // camera's forward direction and widen its azimuth to cover the wider
    // inside lens as well.
    const Vec3 viewForward = unit_vector(outsideCam.lookat - outsideCam.lookfrom);
    const float outsideHalfTan =
        (outsidePlaneHeight * aspect_ratio * 0.5f) / outsideCam.focal_length;
    const float insideHalfTan =
        (insidePlaneHeight * aspect_ratio * 0.5f) / insideCam.focal_length;
    const float skyHalfAzimuth =
        std::atan(std::max(outsideHalfTan, insideHalfTan)) * 1.08f;
    const float skyTopElevation = 28.0f * kPi / 180.0f;

    auto skyPlate = std::make_shared<SkyPlate>();
    std::string skyError;
    if (!skyPlate->load(sky_path, skyError)) {
        std::clog << "Warning: could not load sky image '" << sky_path
                  << "': " << skyError
                  << " (using procedural night sky instead)\n";
    }
    skyPlate->setProjection(viewForward, skyHalfAzimuth, skyTopElevation, 0.88f);

    scene.sky = [skyPlate](const Vec3& direction) {
        Color color;
        if (skyPlate->sample(direction, color)) {
            // Feather the bottom few degrees into the procedural night
            // gradient so the photographic horizon never reads as a hard cut.
            const float elevation = std::asin(
                std::clamp(unit_vector(direction).y(), 0.0f, 1.0f));
            const float t = std::clamp(elevation / (5.0f * kPi / 180.0f),
                                       0.0f, 1.0f);
            const float blend = t * t * (3.0f - 2.0f * t);
            return blend * color + (1.0f - blend) * night_gradient(direction);
        }
        return night_gradient(direction);
    };

    build_bvh(scene.objects);
    outsideCam.render(scene, "snowman_pond.png");
    insideCam.render(scene, "snowman_pond_inside.png");
}
