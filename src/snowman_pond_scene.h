#ifndef SNOWMAN_POND_SCENE_H
#define SNOWMAN_POND_SCENE_H

#include <string>

void render_snowman_pond_scene(
    int image_width, 
    float aspect_ratio, 
    int samples_per_pixel,
const std::string& sky_path = ""); // add path to the sky plate image here.

#endif