#ifndef __TEXTURE_H__
#define __TEXTURE_H__

#include <string>

#include <GL/glew.h>

// A texture on the device (GPU). `id` is its OpenGL name, 0 when the load failed.
struct GLTexture {
    GLuint id = 0;
    int width = 0;
    int height = 0;
};

// Reads a PNG on the host with png++ and copies it to the device with glTexImage2D.
// Call once during setup, not per frame. Returns false if the file cannot be read.
bool loadTextureFromPNG(const std::string& filename, GLTexture& texture);

// A 1x1 white texture, bound to the units a draw does not texture: binding 0
// instead leaves the sampler on that unit incomplete.
GLTexture createWhiteTexture();

#endif // __TEXTURE_H__
