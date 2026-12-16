# Ray Tracer

A ray tracer that renders spheres and triangles with Lambertian, Blinn-Phong, and mirror materials. It writes PNG images through a framebuffer, and the image size comes from the command line.

## Build

This project uses CMake and [vcpkg](https://learn.microsoft.com/en-us/vcpkg/get_started/overview). `VCPKG_ROOT` must point at a bootstrapped vcpkg install.

On macOS, the renderer also needs the OpenMP runtime:

```
brew install cmake libomp
```

From the project root:

```
cmake --preset=default
cmake --build buildVCPkg
```

## Run

```
./buildVCPkg/main --width [width] --height [height]
```

With no size flags the images are 1000×1000. Passing only `--width` or only `--height` keeps the image square. `--aspect` overrides that ratio.

Running the program with no `--scene` option renders five scenes:

| `--scene` value | Output | Contents |
|---|---|---|
| `comparison` | `raytrace.png` | Ray tracer half of the ray tracer / OpenGL comparison |
| `snowman` | `snowman.png` | Original snowman on its teal ground under a sun |
| `snowman_pond` | `snowman_pond.png` (outside the globe), `snowman_pond_inside.png` (inside the globe) | A snow globe on a wooden pedestal containing the snowman on a frozen pond at night: snowbanks, two wooden posts, a glowing string of Christmas lights, snow-dusted pine trees outside, and a two-sided frosted glass globe |
| `rubiks` | `rubiks.png` | Rubik's cube with colored mirror tiles and a mirror behind it |
| `test` | `scene_perspective.png`, `scene_orthographic.png` | Every shader, drawn with both cameras |

Use `--scene <name>` to render just one, or `--scene all` (the default) to render everything. The comparison scene renders at 16 rays per pixel unless `--rpp` is given; the snowman and Rubik scenes default to 1, the test scene to 100, and the snowman pond scene to 16.

For the snow globe hero renders:

```
./buildVCPKg/main --scene snowman_pond --width 1600 --height 1000 --rpp 16
```

`snowman_pond` builds one `Scene` and renders it from two cameras. The outside camera looks at the globe on its two-tier wooden pedestal, framed by snow-dusted pine trees whose trunks reuse the post wood material; the inside camera sits within the glass and looks across the pond. The globe uses `DielectricShader` with separate outer and inner surface properties: clear glass on entry so the snowman, pond, and lights stay readable from outside, and a rougher, cloudier interior face so the inside view gets the frosted, snowstorm-like backdrop. Its snow material adds wrapped diffuse lighting and a backlit subsurface-scattering lobe, the pond uses a Fresnel ice shader with procedural frost, and the bulbs are HDR emitters with a multi-scale bloom pass.

The night-sky plate is a public-domain NOAA photograph of the aurora over frozen Lake Superior, cropped to the sky. It is not a Duluth photograph; attribution and source details are in [`assets/sky/ATTRIBUTION.md`](assets/sky/ATTRIBUTION.md). If the image is missing, the scene falls back to a procedural dark blue gradient.

## Gold Project: Programming Skill Development – Gold Level

For this final Gold Level project I decided to once again use my snowman from the semester, this time adding new shaders, lighting techniques, and post-processing effects. The result is a night-time snow globe scene rendered from two cameras, outside and inside the globe.

| Outside camera (`snowman_pond.png`) | Inside camera (`snowman_pond_inside.png`) |
|---|---|
| ![Outside the snow globe](snowman_pond.png) | ![Inside the snow globe](snowman_pond_inside.png) |

### Point-light attenuation and emissive bulbs

One of the first things I added was distance-based light attenuation. In real life, light intensity decreases as distance increases according to the inverse-square law. I approximated inverse-square falloff with

```
att(p) = r² / (r² + d²)
```

where `r` is the radius at which the light reaches half of its original intensity, and `d` is the distance between the light and the shading point. When objects are close to the bulbs the attenuation value is close to one, so they are fully lit; the farther away they move, the smaller the attenuation becomes and the less illuminated they are.

Second, I added an emissive shader. Unlike the Lambertian and Blinn-Phong shaders, where color depends on how much light reaches the surface, the emissive shader returns a preset HDR color regardless of the scene lighting. This makes the bulbs appear much brighter than other objects. It also solves the problem of having point lights inside the spherical bulbs: the emissive shader's `castsShadow()` returns `false`, so shadow rays pass through the bulb as if nothing is there and the bulb does not block its own light.

| Point-light falloff | Emissive vs. diffuse material with lights off |
|---|---|
| ![Light falloff comparison](figures/fig4_light_falloff.png) | ![Emissive material comparison](figures/fig3_emissive_material.png) |

### Bloom post-processing

Another feature that makes the Christmas lights more realistic is bloom post-processing. In real life a glow appears around bright lights; without bloom it is less obvious where the light is coming from, and the bulb spheres have sharper edges instead of a soft glowing aura.

My implementation performs a bright pass over the framebuffer. This finds pixels above a chosen brightness threshold (`1.05`) and creates a new image containing their excess brightness. The raytracer then downsamples that image into layers at 1/2, 1/4, and 1/8 of the original resolution, each blurred with a Gaussian blur that distributes the glowing brightness to nearby pixels using weighted contributions. Using multiple layers gives both a close, concentrated glow around the bulb and a wider, softer halo. Finally, bilinear interpolation scales each blurred layer back to the original resolution and adds it to the framebuffer. I found this pyramid-blur method online as a cheaper alternative to other bloom approaches.

![Bloom comparison](figures/fig2_bloom.png)

### Sky image and directional mapping

For the background of the snowman pond scene I found an image of the northern lights over Lake Superior. Instead of placing a flat rectangle in the background, I added a system that maps the direction of a ray to a position in the sky image. It first normalizes the ray direction and calculates azimuth and elevation. Azimuth represents how far left or right the ray points relative to the forward direction of the sky plate, while elevation represents how far above the horizon it points. These are converted to `U` and `V` texture coordinates that tell the raytracer where to sample the image.

The main reason I added this was so reflected rays could use the sky too, allowing the northern lights to appear in the pond's reflection and in the snow globe's glass.

![Sky plate direction-to-UV mapping](figures/fig6_sky_mapping.png)

### Frozen pond shader

For the pond I created a custom ice shader with reflection, diffuse lighting, specular highlights, and procedural frost. A key part of the shader is the Fresnel effect, which makes the ice behave more like a frozen pond than a plain mirror. Looking straight down at the ice makes the reflection harder to see, while looking at a glancing angle makes the reflected image much clearer.

To make the frozen pond more realistic, I also used procedural noise based on world-space coordinates to create white frost patterns on the ice. I increased the amount of frost around the edges of the pond to simulate a shallow shoreline where snow is visible beneath the ice. Frosted areas are lighter and mostly diffuse, while clear non-frosted areas keep sharper reflections and specular highlights.

![Frozen pond Fresnel comparison](figures/fig1_pond_fresnel.png)

### Snow shader and approximate subsurface scattering

One material that also received an upgrade was the snow. Instead of my default Lambertian shader, I added an approximation of subsurface scattering to show light passing through the snow's surface the way it does in real life. One part of this is wrapped diffuse lighting, which extends the diffuse falloff past the 90-degree normal terminator. This lets light wrap a little farther around the snow, making it look as though the light is traveling through the material.

For the subsurface-scattering approximation, the raytracer calculates the chord length through the sphere from the light direction. This chord represents the distance light would have to travel through the snowball. Exponential attenuation then determines how much light remains after traveling that distance. The effect is most visible near the edges of the snowman, where the distance through the snow is shorter; the edges of the snowman's spheres glow slightly with the colors of the bulbs.

![Snow scattering comparison](figures/fig5_snow_scattering.png)

### Two-sided dielectric snow-globe shader

The final piece of the scene was the dielectric shader used for the inside and outside of the snow globe. This shader lets light both reflect off the surface and refract through it. My implementation uses the index of refraction, Schlick's approximation, and total internal reflection to determine how rays react to the material.

One of the most important features of this shader and the scene as a whole is the ability to assign different roughness and cloudiness values to the inside and outside faces of the globe. This lets the outside camera view the inside of the globe with clear glass, delicate refractions of the lights, and distortions around the edges. The inside view uses much higher roughness and cloudiness, creating more distortion and white patterns in the glass that give the illusion of being inside a snowstorm. Roughness is implemented by randomly perturbing the surface normal before calculating reflection and refraction, while cloudiness blends transmitted light with a directly illuminated scattering color and procedurally generated noise for the random, frosted look.

![Two-sided snow-globe dielectric comparison](figures/fig7_dielectric_snowglobe.png)

All figures above are rendered with this ray tracer and reproduced in `figures/`; the unlabelled raw renders are in `figures/raw/`. Attribution for the sky photograph is in `assets/sky/ATTRIBUTION.md`.

## OpenGL controls

Controls for the interactive OpenGL rasterizer (`buildVCPkg/OpenGL/glfwExample`):

| Key | Action |
|---|---|
| `W` / `S` | move camera forward / backward along its view direction |
| `A` / `D` | move camera left / right along its right vector |
| `Left` / `Right` | translate the bunny along world X |
| `Up` / `Down` | translate the bunny along world Y |
| `Z` / `X` | shrink / grow the bunny |
| `R` | toggle the bunny's continuous spin about Y |
| `1` / `2` / `3` | Lambertian / Blinn-Phong / Normal shading |
| `P` / `O` | perspective / orthographic projection |
| `Y` | print the current frames per second |
| `Esc` | quit |

## Side-by-side comparison

The same scene rendered two ways: `raytrace.png` (ray tracer) and `rasterizer.png` (OpenGL).

| Ray tracer | OpenGL rasterizer |
|---|---|
| ![Ray tracer](raytrace.png) | ![OpenGL](rasterizer.png) |

Both use the same geometry (bunny + two snowmen built from spheres + a sun sphere in the background), the same point light at `(0, 6, 5)`, the same camera at `(0, 0, 10)` with a 53° vertical field of view, and the same Blinn-Phong parameters (exponent 32, white specular). The ray tracer image uses 16 jittered samples per pixel; the OpenGL image is a 1000×1000 capture of the window in Blinn-Phong mode.

Visual differences:

- **Shadows.** One of the first things I noticed when comparing the two scenes was the shadows. Right now in the rasterizer there is no shadow mapping so the spheres appear to just be floating.
- **Bunny shading.** In the rasterizer, there are smooth per-vertex normals generated by the OBJ loader so the bunny appears curved while in the raytracer it appears jagged and angular. This makes it so you can see the mesh more clearly in the raytracer.
- **Background.** Another big one is the sky. The raytracer has a sky in the background where the rasterizer just is black.
- **Antialiasing.** The raytracer has 16 samples per pixel compared to the rasterizers 1 so the raytracer appears to have smoother highlights.

## Tests

```
./buildVCPkg/utests/utest_Success
```
