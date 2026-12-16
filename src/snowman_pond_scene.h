#ifndef SNOWMAN_POND_SCENE_H
#define SNOWMAN_POND_SCENE_H

#include <string>

// Fifth ray-tracer scene: a snow globe containing the original snowman on a
// frozen pond at night, with a swag of glowing Christmas lights between two
// wooden posts. One Scene is rendered from two cameras: outside the globe
// (snowman_pond.png) and inside it (snowman_pond_inside.png).
void render_snowman_pond_scene(
    int image_width,
    float aspect_ratio,
    int samples_per_pixel,
    const std::string& sky_path = "assets/sky/lake_superior_aurora.png");

#endif
