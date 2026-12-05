#include <cstddef>
#include <iostream>
#include <vector>

#include "png++/png.hpp"

#include "Texture.h"

bool loadTextureFromPNG(const std::string& filename, GLTexture& texture)
{
    texture = GLTexture();

    png::image< png::rgb_pixel > image;
    try {
        std::cout << "Reading texture map data from file: " << filename << std::endl;
        image.read(filename);
    }
    catch (const std::exception& e) {
        std::cerr << "Could not read texture map \"" << filename << "\": " << e.what() << std::endl;
        return false;
    }

    const int width = static_cast<int>(image.get_width());
    const int height = static_cast<int>(image.get_height());
    std::cout << "  texture is " << width << " x " << height << " pixels" << std::endl;

    // Rows are read in reverse so that uv (0, 0) is the bottom left of the image,
    // since PNG rows run top to bottom and v = 0 is the first row uploaded.
    std::vector< unsigned char > texels(static_cast<std::size_t>(width) * height * 3);
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width; ++col) {
            const png::rgb_pixel pixel = image[height - row - 1][col];
            unsigned char* texel = &texels[(static_cast<std::size_t>(row) * width + col) * 3];
            texel[0] = pixel.red;
            texel[1] = pixel.green;
            texel[2] = pixel.blue;
        }
    }

    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);

    // GL_REPEAT lets coordinates outside [0, 1] tile the image.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);

    // Rows of RGB texels are not 4 byte aligned, which is the unpack default.
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    // Host array to device texture object: the driver scales bytes into [0, 1].
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, width, height, 0,
                 GL_RGB, GL_UNSIGNED_BYTE, texels.data());
    glGenerateMipmap(GL_TEXTURE_2D);

    glBindTexture(GL_TEXTURE_2D, 0);

    texture.id = id;
    texture.width = width;
    texture.height = height;
    return true;
}

GLTexture createWhiteTexture()
{
    const unsigned char white[3] = { 255, 255, 255 };

    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, white);
    glBindTexture(GL_TEXTURE_2D, 0);

    return GLTexture{ id, 1, 1 };
}
