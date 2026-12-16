add_library (cs4212-util
  ArgumentParsing.cpp ArgumentParsing.h
  handleGraphicsArgs.cpp handleGraphicsArgs.h
  model_obj.cpp model_obj.h
  obj_mesh.h
  camera.h
  perspective_camera.h
  orthographic_camera.h
  color.h
  vec3.h
  ray.h
  shape.h
  sphere.h
  triangle.h
  scene.h
  framebuffer.h
  framebuffer.cc
  triangle.h
  point_light.h
  shader.h
  normal_shader.h
  normal_shader.cc
  lambertian_shader.h
  lambertian_shader.cc
  blinn_phong_shader.h
  blinn_phong_shader.cc
  rubiks_cube.h
  rubiks_cube.cc
  mirror_shader.cc
  mirror_shader.h

  ISceneLoader.h
  SceneLoader.h
  SceneParser_JSON.cpp
  SceneParser_JSON.h

  aabb.h
  bvh.h

  dielectric_shader.h
  dielectric_shader.cc

  emissive_shader.h
  snow_shader.h
  snow_shader.cc
  ice_shader.h
  ice_shader.cc
  sky_plate.h
  sky_plate.cc
  snowman_pond_scene.h
  snowman_pond_scene.cc

)
target_compile_definitions(cs4212-util PUBLIC HAS_GLM)
target_link_libraries(cs4212-util PRIVATE Boost::program_options)
target_link_libraries(cs4212-util PUBLIC glm::glm)

# camera.h carries a `#pragma omp parallel for`, so every translation unit that
# includes it needs both the OpenMP compile flag and the runtime.
if(OpenMP_CXX_FOUND)
  target_link_libraries(cs4212-util PUBLIC OpenMP::OpenMP_CXX)
endif()
