#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#define GLM_FORCE_RADIANS
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/gtc/type_ptr.hpp"

#include "GLSL.h" // Open Graphics Library
#include "Texture.h"
#include "model_obj.h"
#include "orthographic_camera.h"
#include "perspective_camera.h"

namespace {

enum ShaderMode {
    LAMBERTIAN,
    BLINN_PHONG,
    NORMAL_SHADER,
    NumShaders
};

const char* shaderNames[NumShaders] = { "Lambertian", "Blinn-Phong", "Normal" };

// Which object is on screen: the scene, the textured quad, or the atlas faces.
// Keys 4 and 5 switch.
enum TextureDemo {
    SCENE,
    TEXTURED_QUAD, // one quad sampling the whole texture map
    TEXTURE_ATLAS, // two box faces in one VBO, an atlas quadrant each
    NumTextureDemos
};

const char* textureDemoNames[NumTextureDemos] = { "scene", "textured quad", "texture atlas" };

// Texture unit the fragment shader samples the diffuse map from.
constexpr int kDiffuseTextureUnit = 0;

// Uniform locations are per program. A location of -1 means that program does
// not use the uniform, and glUniform silently ignores -1.
struct ShaderUniforms {
    GLint projMatrixID = -1;
    GLint viewMatrixID = -1;
    GLint modelMatrixID = -1;
    GLint normalMatrixID = -1;
    GLint lightPosWorldID = -1;
    GLint diffuseComponentID = -1;
    GLint specularComponentID = -1;
    GLint phongExponentID = -1;
    GLint eyePosWorldID = -1;
    GLint diffuseTextureID = -1;
    GLint useTextureID = -1;
};

// The interleaved vertex layout every mesh uses, matching the vertex shader's
// layout(location=...) declarations:
//   0: position (3 floats), 1: normal (3 floats), 2: texture coords (2 floats)
constexpr int kPositionOffset = 0;
constexpr int kNormalOffset = 3;
constexpr int kTexCoordOffset = 6;
constexpr int kFloatsPerVertex = 8;
constexpr GLsizei kVertexStride = kFloatsPerVertex * sizeof(GLfloat);

// How one object is shaded. A null map means the flat color is used.
struct Material {
    glm::vec3 diffuse;
    glm::vec3 specular;
    const GLTexture* diffuseMap = nullptr;
};

// A mesh on the GPU: interleaved position+normal+texCoord vertices and an index
// buffer, wrapped in a VAO so drawing it is one glDrawElements call.
struct GLMesh {
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ebo = 0;
    GLsizei indexCount = 0;
};

GLMesh uploadMesh(const std::vector<float>& vertices,
                  const std::vector<unsigned int>& indices) {
    GLMesh mesh;
    glGenVertexArrays(1, &mesh.vao);
    glBindVertexArray(mesh.vao);

    glGenBuffers(1, &mesh.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                 vertices.data(), GL_STATIC_DRAW);

    // The element buffer binding belongs to the VAO, so bind it while the VAO
    // is bound or glDrawElements will not find it.
    glGenBuffers(1, &mesh.ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(indices.size() * sizeof(unsigned int)),
                 indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, kVertexStride,
                          reinterpret_cast<void*>(kPositionOffset * sizeof(GLfloat)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, kVertexStride,
                          reinterpret_cast<void*>(kNormalOffset * sizeof(GLfloat)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, kVertexStride,
                          reinterpret_cast<void*>(kTexCoordOffset * sizeof(GLfloat)));

    glBindVertexArray(0);
    mesh.indexCount = static_cast<GLsizei>(indices.size());
    return mesh;
}

// Same as above for meshes that do not share vertices: the index list is just
// 0, 1, 2, ...
GLMesh uploadMesh(const std::vector<float>& vertices) {
    std::vector<unsigned int> indices(vertices.size() / kFloatsPerVertex);
    for (std::size_t i = 0; i < indices.size(); ++i)
        indices[i] = static_cast<unsigned int>(i);
    return uploadMesh(vertices, indices);
}

// Sphere triangles are emitted as a list (position = normal on the unit
// sphere); the radius comes from the model matrix at draw time. The spheres are
// drawn with a flat color, so their texture coordinates are (0, 0).
void addSphereTriangle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
                       std::vector<float>& vertices) {
    const glm::vec3 corners[3] = { a, b, c };
    for (const glm::vec3& v : corners)
        vertices.insert(vertices.end(), { v.x, v.y, v.z, v.x, v.y, v.z, 0.0f, 0.0f });
}

// Week 11 lecture: split a triangle into four and push the edge midpoints out
// onto the sphere, then recurse. A latitude/longitude sphere would pinch at the
// poles; starting from an icosahedron distributes the vertices evenly.
void subdivideSphere(glm::vec3 v0, glm::vec3 v1, glm::vec3 v2, int depth,
                     std::vector<float>& vertices) {
    if (depth == 0) {
        addSphereTriangle(v0, v1, v2, vertices); // record the triangle
        return;
    }

    const glm::vec3 v0v1 = glm::normalize((v0 + v1) * 0.5f);
    const glm::vec3 v1v2 = glm::normalize((v1 + v2) * 0.5f);
    const glm::vec3 v2v0 = glm::normalize((v2 + v0) * 0.5f);

    subdivideSphere(v0, v0v1, v2v0, depth - 1, vertices);
    subdivideSphere(v0v1, v1, v1v2, depth - 1, vertices);
    subdivideSphere(v2v0, v1v2, v2, depth - 1, vertices);
    subdivideSphere(v0v1, v1v2, v2v0, depth - 1, vertices);
}

// Builds a unit sphere from an icosahedron (12 vertices, 20 triangles) by
// recursive subdivision. depth 3 is 20 * 4^3 = 1280 triangles.
void buildSphere(int depth, std::vector<float>& vertices) {
    const float phi = (1.0f + std::sqrt(5.0f)) * 0.5f;
    const glm::vec3 corners[12] = {
        { -1, phi, 0 }, { 1, phi, 0 }, { -1, -phi, 0 }, { 1, -phi, 0 },
        { 0, -1, phi }, { 0, 1, phi }, { 0, -1, -phi }, { 0, 1, -phi },
        { phi, 0, -1 }, { phi, 0, 1 }, { -phi, 0, -1 }, { -phi, 0, 1 },
    };
    const int faces[20][3] = {
        { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 },
        { 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 },
        { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 },
        { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 },
    };

    for (const auto& face : faces) {
        subdivideSphere(glm::normalize(corners[face[0]]),
                        glm::normalize(corners[face[1]]),
                        glm::normalize(corners[face[2]]),
                        depth, vertices);
    }
}


void addQuad(const glm::vec3 corners[4], const glm::vec3& normal,
             float u0, float v0, float u1, float v1, std::vector<float>& vertices) {
    const float u[4] = { u0, u1, u1, u0 };
    const float v[4] = { v0, v0, v1, v1 };
    const int triangleCorners[6] = { 0, 1, 2, 0, 2, 3 };
    for (const int corner : triangleCorners) {
        const glm::vec3& p = corners[corner];
        vertices.insert(vertices.end(),
                        { p.x, p.y, p.z, normal.x, normal.y, normal.z, u[corner], v[corner] });
    }
}

// Two triangles covering [-1, 1] in x and z at y = 0, normal +y. The floor
// scales this up through its model matrix.
void buildPlane(std::vector<float>& vertices) {
    const glm::vec3 corners[4] = {
        { -1, 0,  1 }, { 1, 0,  1 }, { 1, 0, -1 }, { -1, 0, -1 },
    };
    addQuad(corners, glm::vec3(0.0f, 1.0f, 0.0f), 0.0f, 0.0f, 1.0f, 1.0f, vertices);
}

// A square in the xy plane facing +z with the whole texture mapped onto it.
void buildTexturedQuad(float halfSize, std::vector<float>& vertices) {
    const glm::vec3 corners[4] = {
        { -halfSize, -halfSize, 0.0f }, { halfSize, -halfSize, 0.0f },
        { halfSize, halfSize, 0.0f },   { -halfSize, halfSize, 0.0f },
    };
    addQuad(corners, glm::vec3(0.0f, 0.0f, 1.0f), 0.0f, 0.0f, 1.0f, 1.0f, vertices);
}


// Each face samples a different atlas quadrant, and the edge they share keeps the same u so the atlas runs continuously around the corner.
void buildAtlasFaces(float halfSize, std::vector<float>& vertices) {
    const float s = halfSize;

    // Front face (normal +z): top left quadrant, u [0, 0.5], v [0.5, 1].
    const glm::vec3 front[4] = {
        { -s, -s, s }, { s, -s, s }, { s, s, s }, { -s, s, s },
    };
    addQuad(front, glm::vec3(0.0f, 0.0f, 1.0f), 0.0f, 0.5f, 0.5f, 1.0f, vertices);

    // Right face (normal +x): top right quadrant. Its first corner is the shared
    // edge, so its u range starts where the front face's ends.
    const glm::vec3 right[4] = {
        { s, -s, s }, { s, -s, -s }, { s, s, -s }, { s, s, s },
    };
    addQuad(right, glm::vec3(1.0f, 0.0f, 0.0f), 0.5f, 0.5f, 1.0f, 1.0f, vertices);
}

} // namespace

int CheckGLErrors(const char *s)
{
    int errCount = 0;
    return errCount;
}

int main(int argc, char* argv[]) // Host = CPU, Device = GPU
{
    // Resolve files (shaders, textures) relative to the current directory first, then the directory containing this executable, so the program can be launched from anywhere (e.g. "./buildVCPkg/OpenGL/glfwExample").
    namespace fs = std::filesystem;
    fs::path exeDir = (argc > 0) ? fs::absolute(argv[0]).parent_path() : fs::path();
    auto resolveAssetPath = [&](const std::string& file) -> std::string {
        if (fs::exists(file)) return file;                           // cwd
        fs::path nearExe = exeDir / file;
        if (fs::exists(nearExe)) return nearExe.string();            // next to the binary
        return file; // let the caller report the missing file
    };

    // Optional command line argument to start in a given shading mode, so the
    // same executable can be launched straight into one shader for screenshots:
    //   ./glfwExample blinn   |   ./glfwExample normal   |   ./glfwExample lambert
    int activeShader = LAMBERTIAN;
    int textureDemo = SCENE;
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "blinn" || arg == "--blinn" || arg == "blinn-phong") {
            activeShader = BLINN_PHONG;
        }
        else if (arg == "normal" || arg == "--normal") {
            activeShader = NORMAL_SHADER;
        }
        else if (arg == "lambert" || arg == "--lambert" || arg == "lambertian") {
            activeShader = LAMBERTIAN;
        }
    }

    /* Initialize the library */
    if (!glfwInit()) { // Initializing the GLFW system
        exit (-1);
    }
    // throw std::runtime_error("Error! initialization of glfw failed!");

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);

    /* Create a windowed mode window and its OpenGL context */
    int winWidth = 1000;
    float aspectRatio = 1.0; // 16.0 / 9.0; // winWidth / (float)winHeight;
    int winHeight = winWidth / aspectRatio;

    GLFWwindow* window = glfwCreateWindow(winWidth, winHeight, "GLFW Example", NULL, NULL); // This says make me a window that works in OpenGL
    if (!window) {
        std::cerr << "GLFW did not create a window!" << std::endl; // If no window shows up, end the program.

        glfwTerminate();
        return -1;
    }

    /* Make the window's context current */
    glfwMakeContextCurrent(window);

    glewExperimental = GL_TRUE;
    GLenum err=glewInit();
    if(err != GLEW_OK) {
        std::cerr <<"GLEW Error! glewInit failed, exiting."<< std::endl;
        exit(EXIT_FAILURE);
    }

    const GLubyte* renderer = glGetString (GL_RENDERER);
    const GLubyte* version = glGetString (GL_VERSION);
    std::cout << "Renderer: " << renderer << std::endl;
    std::cout << "OpenGL version supported: " << version << std::endl;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glClearColor(0.0, 0.0, 0.0, 1.0);

    int fb_width, fb_height;
    glfwGetFramebufferSize(window, &fb_width, &fb_height);
    glViewport(0, 0, fb_width, fb_height);

    // Projection data comes from the same camera classes the ray tracer uses.
    // The orthographic box is 15 x 15 to match the lab; the perspective camera
    // has an image plane 2 tall at focal length 2 (about a 53 degree vertical FOV).
    OrthographicCamera orthoCam;
    orthoCam.aspect_ratio = aspectRatio;
    orthoCam.image_plane_height = 15.0f;

    PerspectiveCamera perspCam;
    perspCam.aspect_ratio = aspectRatio;
    perspCam.image_plane_height = 2.0f;
    perspCam.focal_length = 2.0f;

    // Positive distances in front of the camera; glm::perspective requires near > 0.
    const float near = 0.1f;
    const float far = 1000.0f;

    Camera* activeCamera = &perspCam;

    GLint major_version;
    glGetIntegerv(GL_MAJOR_VERSION, &major_version);
    std::cout << "GL_MAJOR_VERSION: " << major_version << std::endl;

    // Load the bunny mesh: center it and scale its longest side to 6 units.
    ModelOBJ obj;
    if (!obj.import("assets/bunny.obj")) {
        std::cerr << "Could not load assets/bunny.obj (run from the project root)." << std::endl;
        glfwTerminate();
        return -1;
    }
    obj.normalize(6.0f, true);

    // Pack position, normal, and texture coordinates per vertex, the layout the
    // shaders expect.
    std::vector< float > bunnyVertices;
    bunnyVertices.reserve(obj.getNumberOfVertices() * kFloatsPerVertex);
    for (int i = 0; i < obj.getNumberOfVertices(); i++) {
        const ModelOBJ::Vertex& v = obj.getVertex(i);
        bunnyVertices.insert(bunnyVertices.end(),
                             { v.position[0], v.position[1], v.position[2],
                               v.normal[0], v.normal[1], v.normal[2],
                               v.texCoord[0], v.texCoord[1] });
    }
    std::vector< unsigned int > bunnyIndices(
        obj.getIndexBuffer(), obj.getIndexBuffer() + obj.getNumberOfIndices());

    GLMesh bunny = uploadMesh(bunnyVertices, bunnyIndices);

    // Spheres are triangle meshes too: subdivide an icosahedron and project the
    // new vertices onto the sphere (Week 11 lecture). depth 3 is 1280 triangles.
    std::vector< float > sphereVertices;
    buildSphere(3, sphereVertices);
    GLMesh sphereMesh = uploadMesh(sphereVertices);

    // Two triangles for the floor; its model matrix scales it out to the edges.
    std::vector< float > floorVertices;
    buildPlane(floorVertices);
    GLMesh floorMesh = uploadMesh(floorVertices);

    std::vector< float > quadVertices;
    buildTexturedQuad(3.2f, quadVertices);
    GLMesh quadMesh = uploadMesh(quadVertices);

    std::vector< float > atlasVertices;
    buildAtlasFaces(2.0f, atlasVertices);
    GLMesh atlasMesh = uploadMesh(atlasVertices);

    // Load the maps once, before the render loop: reading a PNG and copying it to
    // the device is too slow to do per frame.
    GLTexture textureMap;
    GLTexture textureAtlas;
    if (!loadTextureFromPNG(resolveAssetPath("assets/textureMap.png"), textureMap) ||
        !loadTextureFromPNG(resolveAssetPath("assets/textureAtlas.png"), textureAtlas)) {
        std::cerr << "Could not load the texture maps (run from the project root)." << std::endl;
        glfwTerminate();
        return -1;
    }

    // Bound to the units a draw does not texture.
    const GLTexture whiteTexture = createWhiteTexture();

    // Three programs share the same vertex shader; only the fragment programs
    // differ between shading models.
    const char* prepVertexShader = "vertexShader_PrepForPerFragment.glsl";
    const char* fragmentShaders[NumShaders] = {
        "fragmentShader_Lambertian.glsl",
        "fragmentShader_BlinnPhong.glsl",
        "fragmentShader_Normal.glsl",
    };

    sivelab::GLSLObject shaders[NumShaders];
    ShaderUniforms uniforms[NumShaders];

    for (int i = 0; i < NumShaders; i++) {
        shaders[i].addShader( resolveAssetPath(prepVertexShader).c_str(), sivelab::GLSLObject::VERTEX_SHADER );
        shaders[i].addShader( resolveAssetPath(fragmentShaders[i]).c_str(), sivelab::GLSLObject::FRAGMENT_SHADER );
        shaders[i].createProgram();

        uniforms[i].projMatrixID = shaders[i].createUniform("projMatrix");
        uniforms[i].viewMatrixID = shaders[i].createUniform("viewMatrix");
        uniforms[i].modelMatrixID = shaders[i].createUniform("modelMatrix");
        uniforms[i].normalMatrixID = shaders[i].createUniform("normalMatrix");
        uniforms[i].lightPosWorldID = shaders[i].createUniform("lightPosWorld");
        uniforms[i].diffuseComponentID = shaders[i].createUniform("diffuseComponent");
        uniforms[i].specularComponentID = shaders[i].createUniform("specularComponent");
        uniforms[i].phongExponentID = shaders[i].createUniform("phongExponent");
        uniforms[i].eyePosWorldID = shaders[i].createUniform("eyePosWorld");
        uniforms[i].diffuseTextureID = shaders[i].createUniform("diffuseTexture");
        uniforms[i].useTextureID = shaders[i].createUniform("useTexture");
    }

    // Sampler uniforms are program state: point each one at its texture unit once
    // here instead of every frame. -1 (no such uniform) is ignored by glUniform.
    for (int i = 0; i < NumShaders; i++) {
        shaders[i].activate();
        glUniform1i(uniforms[i].diffuseTextureID, kDiffuseTextureUnit);
        glUniform1i(uniforms[i].useTextureID, 0);
        shaders[i].deactivate();
    }

    // Adds a point light in front of the scene, above the camera.
    const glm::vec4 lightPosWorld(0.0f, 6.0f, 5.0f, 1.0f);
    const glm::vec3 diffuseComponent(0.8f, 0.3f, 0.8f); // Set color of the triangle here for non-normal.
    const glm::vec3 specularComponent(1.0f, 1.0f, 1.0f);
    const float phongExponent = 32.0f;

    // Sphere instances: two snowmen (the same model as the ray tracer's
    // snowman scene) plus one colored ball. They all share the sphere mesh
    // above; the model matrix supplies position and radius.
    struct SphereInstance {
        glm::vec3 center;
        float radius;
        glm::vec3 color;
    };
    std::vector< SphereInstance > spheres;

    const glm::vec3 snowColor(0.95f, 0.95f, 0.95f);
    const glm::vec3 coalColor(0.03f, 0.03f, 0.03f);
    const glm::vec3 carrotColor(1.0f, 0.35f, 0.05f);

    // `base` is the center of the bottom snowball. The buttons, eyes, and nose
    // sit on the +z side, which faces the camera.
    const auto addSnowman = [&spheres, &snowColor, &coalColor, &carrotColor](
                                const glm::vec3& base) {
        spheres.push_back({ base, 0.75f, snowColor });
        spheres.push_back({ base + glm::vec3(0.0f, 1.125f, 0.0f), 0.60f, snowColor });
        spheres.push_back({ base + glm::vec3(0.0f, 1.875f, 0.0f), 0.405f, snowColor });

        spheres.push_back({ base + glm::vec3(0.0f, 0.90f, 0.556f), 0.09f, coalColor });
        spheres.push_back({ base + glm::vec3(0.0f, 1.125f, 0.60f), 0.09f, coalColor });
        spheres.push_back({ base + glm::vec3(0.0f, 1.35f, 0.556f), 0.09f, coalColor });

        spheres.push_back({ base + glm::vec3(-0.30f, 1.975f, 0.28f), 0.17f, coalColor });
        spheres.push_back({ base + glm::vec3(0.30f, 1.975f, 0.28f), 0.17f, coalColor });
        spheres.push_back({ base + glm::vec3(0.0f, 1.82f, 0.40f), 0.10f, carrotColor });
    };

    addSnowman(glm::vec3(-2.9f, -2.25f, 2.2f));
    addSnowman(glm::vec3(2.9f, -2.25f, 2.2f));

    // Sun: the same huge background sphere used in the snowman scene.
    spheres.push_back({ glm::vec3(0.0f, 100.0f, -200.0f), 100.0f,
                        glm::vec3(1.0f, 0.9f, 0.15f) });

    // Floor color; specular is zeroed for it so it reads as diffuse only.
    const glm::vec3 floorColor(0.45f, 0.45f, 0.42f);
    const glm::vec3 noSpecular(0.0f);

    std::cout << "Shading keys: 1 = Lambertian, 2 = Blinn-Phong, 3 = Normal\n";
    std::cout << "Texture demos: 4 = textured quad, 5 = texture atlas"
                 " (press the same key again to go back to the scene)\n";

    // Model transform state, changed every frame (spin) and by the keyboard.
    glm::vec3 modelTranslation(0.0f, 0.0f, 0.0f);
    float modelScale = 1.0f;
    float modelAngle = 0.0f;
    bool spinning = false;
    bool spinKeyWasDown = false;
    bool quadKeyWasDown = false;
    bool atlasKeyWasDown = false;
    const float spinRatePerSecond = glm::radians(45.0f);

    glm::vec3 m_pos(0,0,10);
    glm::vec3 m_U(1,0,0), m_V(0,1,0), m_W(0,0,1);

    // Camera look direction is derived from the basis: forward = -m_W.
    // (Pitch/yaw rotation disabled for now — ortho camera only needs WASD.)
    // const glm::vec3 upWorld(0.0f, 1.0f, 0.0f); // fixed axis we yaw around
    // float pitchAngle = 0.0f; // accumulated look-up/down angle
    // const float rotateRatePerFrame = glm::radians(1.0f);
    // const float pitchClamp = glm::radians(85.0f); // don't flip over the top

    double timeDiff = 0.0, startFrameTime = 0.0, endFrameTime = 0.0;
    int shownShader = -1;
    int shownDemo = -1;

    /* Loop until the user closes the window */
    while (!glfwWindowShouldClose(window))
    {
        endFrameTime = glfwGetTime();
        timeDiff = endFrameTime - startFrameTime;
        startFrameTime = glfwGetTime();

        // Clear the window's buffer (or clear the screen to our
        // background color)
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        /* Render your objects here */
        activeCamera->lookfrom = Point3(m_pos.x, m_pos.y, m_pos.z);
        glm::vec3 target = m_pos - m_W;
        activeCamera->lookat = Point3(target.x, target.y, target.z);
        activeCamera->vup = Vec3(m_V.x, m_V.y, m_V.z);

        glm::mat4 M_view = activeCamera->viewMatrix();
        glm::mat4 M_proj = activeCamera->projectionMatrix(near, far);

        // Spin about the triangle's Y axis when enabled (R toggles it). This
        // makes the changing normal visible in the normal shader.
        if (spinning) {
            modelAngle += spinRatePerSecond * static_cast<float>(timeDiff);
        }

        // Scale, then rotate about the triangle's own Y axis, then translate.
        glm::mat4 M_model = glm::translate(glm::mat4(1.0f), modelTranslation);
        M_model = glm::rotate(M_model, modelAngle, glm::vec3(0.0f, 1.0f, 0.0f));
        M_model = glm::scale(M_model, glm::vec3(modelScale));


        sivelab::GLSLObject& shader = shaders[activeShader];
        const ShaderUniforms& u = uniforms[activeShader];

        if (shownShader != activeShader || shownDemo != textureDemo) {
            const std::string title = std::string("GLFW Example - ") + shaderNames[activeShader]
                                      + " - " + textureDemoNames[textureDemo];
            glfwSetWindowTitle(window, title.c_str());
            shownShader = activeShader;
            shownDemo = textureDemo;
        }

        shader.activate();

        // copy from the host to the device the projection, view, and model matrices
        glUniformMatrix4fv(u.projMatrixID, 1, GL_FALSE, glm::value_ptr( M_proj ));
        glUniformMatrix4fv(u.viewMatrixID, 1, GL_FALSE, glm::value_ptr( M_view ));

        const glm::vec4 eyePosWorld(m_pos, 1.0f);
        glUniform4fv(u.lightPosWorldID, 1, glm::value_ptr(lightPosWorld));
        glUniform4fv(u.eyePosWorldID, 1, glm::value_ptr(eyePosWorld));
        glUniform1f(u.phongExponentID, phongExponent);

        // Every per-object uniform goes through here: the matrices, the flat
        // colors, the texture bindings, and the flags that say whether to sample.
        const auto drawMesh = [&](const GLMesh& mesh, const glm::mat4& M, const Material& material) {
            const glm::mat4 N = glm::transpose(glm::inverse(M));
            glUniformMatrix4fv(u.modelMatrixID, 1, GL_FALSE, glm::value_ptr(M));
            glUniformMatrix4fv(u.normalMatrixID, 1, GL_FALSE, glm::value_ptr(N));
            glUniform3fv(u.diffuseComponentID, 1, glm::value_ptr(material.diffuse));
            glUniform3fv(u.specularComponentID, 1, glm::value_ptr(material.specular));

            glActiveTexture(GL_TEXTURE0 + kDiffuseTextureUnit);
            glBindTexture(GL_TEXTURE_2D,
                          material.diffuseMap ? material.diffuseMap->id : whiteTexture.id);
            glUniform1i(u.useTextureID, material.diffuseMap ? 1 : 0);

            glBindVertexArray(mesh.vao);
            glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
        };

        if (textureDemo == SCENE) {
            drawMesh(bunny, M_model, { diffuseComponent, specularComponent });

            // Each sphere reuses the same triangle mesh, moved and scaled.
            for (const SphereInstance& sphere : spheres) {
                const glm::mat4 M_sphere =
                    glm::translate(glm::mat4(1.0f), sphere.center)
                    * glm::scale(glm::mat4(1.0f), glm::vec3(sphere.radius));
                drawMesh(sphereMesh, M_sphere, { sphere.color, specularComponent });
            }

            // Floor: the same two triangles, scaled out and moved down to y = -3.
            const glm::mat4 M_floor =
                glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -3.0f, 0.0f))
                * glm::scale(glm::mat4(1.0f), glm::vec3(100.0f, 1.0f, 100.0f));
            drawMesh(floorMesh, M_floor, { floorColor, noSpecular });
        }
        else if (textureDemo == TEXTURED_QUAD) {
            // The whole map on one quad; the flat colors are unused here.
            drawMesh(quadMesh, M_model, { diffuseComponent, specularComponent, &textureMap });
        }
        else if (textureDemo == TEXTURE_ATLAS) {
            // Turned 45 degrees so the camera sees into the corner the faces share
            // and both faces sit at the same angle to the light.
            const glm::mat4 M_atlas =
                M_model * glm::rotate(glm::mat4(1.0f), glm::radians(-45.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            drawMesh(atlasMesh, M_atlas, { diffuseComponent, specularComponent, &textureAtlas });
        }

        glBindVertexArray(0);

        /* Poll for and process events */
        glfwPollEvents();

        // float moveRatePerFrame = 0.05;
        float moveSpeedPerSecond = 5.0f; // Changed it to be per second instead of per frame because on my PC I was moving too fast.
        float moveStep = moveSpeedPerSecond * static_cast<float>(timeDiff);

        // Toggles act once per press, not once per frame; `wasDown` holds the
        // previous frame's state.
        const auto toggled = [&window](int key, bool& wasDown) {
            const bool down = glfwGetKey(window, key) == GLFW_PRESS;
            const bool pressed = down && !wasDown;
            wasDown = down;
            return pressed;
        };

        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
        m_pos = m_pos + -m_W * moveStep;
        }
        else if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
        m_pos = m_pos - m_U * moveStep;
        }
        else if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
        m_pos = m_pos + m_W * moveStep;
        }
        else if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
        m_pos = m_pos + m_U * moveStep;
        }

        // How to rotate the camera view: rotate the camera basis vectors.
        // (Disabled for now — only WASD movement is needed.)
        //
        //   F / H — yaw: rotate the basis around the world up axis
        //   T / G — pitch: rotate V (up) and W (back) around U (right)
        // if (glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS) {
        //     glm::mat4 R_yaw = glm::rotate(glm::mat4(1.0f), rotateRatePerFrame, upWorld);
        //     m_U = glm::vec3(R_yaw * glm::vec4(m_U, 0.0f));
        //     m_V = glm::vec3(R_yaw * glm::vec4(m_V, 0.0f));
        //     m_W = glm::vec3(R_yaw * glm::vec4(m_W, 0.0f));
        // }
        // else if (glfwGetKey(window, GLFW_KEY_H) == GLFW_PRESS) {
        //     glm::mat4 R_yaw = glm::rotate(glm::mat4(1.0f), -rotateRatePerFrame, upWorld);
        //     m_U = glm::vec3(R_yaw * glm::vec4(m_U, 0.0f));
        //     m_V = glm::vec3(R_yaw * glm::vec4(m_V, 0.0f));
        //     m_W = glm::vec3(R_yaw * glm::vec4(m_W, 0.0f));
        // }

        // if (glfwGetKey(window, GLFW_KEY_T) == GLFW_PRESS && pitchAngle < pitchClamp) {
        //     pitchAngle += rotateRatePerFrame;
        //     glm::mat4 R_pitch = glm::rotate(glm::mat4(1.0f), rotateRatePerFrame, m_U);
        //     m_V = glm::vec3(R_pitch * glm::vec4(m_V, 0.0f));
        //     m_W = glm::vec3(R_pitch * glm::vec4(m_W, 0.0f));
        // }
        // else if (glfwGetKey(window, GLFW_KEY_G) == GLFW_PRESS && pitchAngle > -pitchClamp) {
        //     pitchAngle -= rotateRatePerFrame;
        //     glm::mat4 R_pitch = glm::rotate(glm::mat4(1.0f), -rotateRatePerFrame, m_U);
        //     m_V = glm::vec3(R_pitch * glm::vec4(m_V, 0.0f));
        //     m_W = glm::vec3(R_pitch * glm::vec4(m_W, 0.0f));
        // }

        if (glfwGetKey(window, GLFW_KEY_Y) == GLFW_PRESS) {
        std::cout << "fps: " << 1.0 / timeDiff << std::endl;
        }

        //   1 / 2 / 3 — Lambertian / Blinn-Phong / Normal shading
        if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS) {
            activeShader = LAMBERTIAN;
        }
        else if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS) {
            activeShader = BLINN_PHONG;
        }
        else if (glfwGetKey(window, GLFW_KEY_3) == GLFW_PRESS) {
            activeShader = NORMAL_SHADER;
        }

        //   4 / 5 — textured quad / atlas faces; the same key goes back to the
        //   scene. Data only shows under Blinn-Phong, so entering one selects it.
        const auto toggleDemo = [&](int key, bool& wasDown, int demo) {
            if (!toggled(key, wasDown))
                return;
            textureDemo = (textureDemo == demo) ? SCENE : demo;
            if (textureDemo != SCENE)
                activeShader = BLINN_PHONG;
        };
        toggleDemo(GLFW_KEY_4, quadKeyWasDown, TEXTURED_QUAD);
        toggleDemo(GLFW_KEY_5, atlasKeyWasDown, TEXTURE_ATLAS);

        //   P / O — perspective / orthographic projection
        if (glfwGetKey(window, GLFW_KEY_P) == GLFW_PRESS) {
            activeCamera = &perspCam;
        }
        else if (glfwGetKey(window, GLFW_KEY_O) == GLFW_PRESS) {
            activeCamera = &orthoCam;
        }

        // Model matrix controls:
        //   arrow keys — translate the triangle in X / Y
        //   Z / X      — shrink / grow the triangle
        //   R          — toggle spinning
        if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS) {
            modelTranslation.x -= moveStep;
        }
        else if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS) {
            modelTranslation.x += moveStep;
        }
        if (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS) {
            modelTranslation.y += moveStep;
        }
        else if (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS) {
            modelTranslation.y -= moveStep;
        }

        float scaleStep = 0.3f * static_cast<float>(timeDiff);

        if (glfwGetKey(window, GLFW_KEY_Z) == GLFW_PRESS) {
            modelScale = glm::max(0.1f, modelScale - scaleStep);
        }
        else if (glfwGetKey(window, GLFW_KEY_X) == GLFW_PRESS) {
            modelScale += scaleStep;
        }

        if (toggled(GLFW_KEY_R, spinKeyWasDown)) {
            spinning = !spinning;
        }

        shader.deactivate();

        // Swap the front and back buffers
        glfwSwapBuffers(window);

        /* Poll for and process events */ // Checks i someone is using keyboard or mouse to move or adjust the scene
        glfwPollEvents();

        if (glfwGetKey( window, GLFW_KEY_ESCAPE ) == GLFW_PRESS) {
            glfwSetWindowShouldClose(window, 1);
        }
    }

    glfwTerminate();
    return 0;
}
