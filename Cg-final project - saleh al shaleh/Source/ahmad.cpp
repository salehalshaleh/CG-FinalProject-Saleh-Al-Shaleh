#define GLEW_STATIC
#define STB_IMAGE_IMPLEMENTATION

#pragma comment(lib, "opengl32.lib")
#pragma comment(lib, "glfw3.lib")
#pragma comment(lib, "glew32s.lib")
#pragma comment(lib, "Windowscodecs.lib")

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include "stb_image.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <iostream>
#include <cmath>
#include <filesystem>
#include <vector>
#include <array>
#include <string>

#ifdef _WIN32
#include <windows.h>
#include <wincodec.h>
#endif

namespace fs = std::filesystem;

// ===============================
// حل مسار الملفات
// ===============================

static fs::path getExeDir()
{
#ifdef _WIN32
    char buf[MAX_PATH];
    GetModuleFileNameA(NULL, buf, MAX_PATH);
    return fs::path(buf).remove_filename();
#else
    return fs::current_path();
#endif
}

static std::string resolvePath(const char* p)
{
    fs::path req(p);

    if (fs::exists(req))
        return req.string();

    fs::path cwd = fs::current_path();
    fs::path exe = getExeDir();

    const std::array<fs::path, 6> roots = {
        cwd,
        cwd / "assets",
        cwd / "x64" / "Debug",
        cwd / "x64" / "Debug" / "assets",
        exe,
        exe / "assets"
    };

    for (auto& r : roots)
    {
        fs::path cand = r / req;

        if (fs::exists(cand))
            return cand.string();
    }

    return std::string(p);
}

// ===============================
// تحميل الصور باستخدام WIC كحل بديل
// ===============================

#ifdef _WIN32
static bool loadImageWithWIC(
    const std::string& filename,
    int& w,
    int& h,
    int& ch,
    std::vector<unsigned char>& pixels
)
{
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool com = SUCCEEDED(hr) && hr != RPC_E_CHANGED_MODE;

    IWICImagingFactory* factory = nullptr;

    if (FAILED(CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory)
    )) || !factory)
    {
        if (com) CoUninitialize();
        return false;
    }

    std::wstring wpath = fs::path(filename).wstring();

    IWICBitmapDecoder* decoder = nullptr;

    if (FAILED(factory->CreateDecoderFromFilename(
        wpath.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnLoad,
        &decoder
    )) || !decoder)
    {
        factory->Release();
        if (com) CoUninitialize();
        return false;
    }

    IWICBitmapFrameDecode* frame = nullptr;

    if (FAILED(decoder->GetFrame(0, &frame)) || !frame)
    {
        decoder->Release();
        factory->Release();
        if (com) CoUninitialize();
        return false;
    }

    UINT width = 0;
    UINT height = 0;

    if (FAILED(frame->GetSize(&width, &height)) || width == 0 || height == 0)
    {
        frame->Release();
        decoder->Release();
        factory->Release();
        if (com) CoUninitialize();
        return false;
    }

    IWICFormatConverter* converter = nullptr;

    if (FAILED(factory->CreateFormatConverter(&converter)) || !converter)
    {
        frame->Release();
        decoder->Release();
        factory->Release();
        if (com) CoUninitialize();
        return false;
    }

    if (FAILED(converter->Initialize(
        frame,
        GUID_WICPixelFormat32bppRGBA,
        WICBitmapDitherTypeNone,
        nullptr,
        0.0,
        WICBitmapPaletteTypeCustom
    )))
    {
        converter->Release();
        frame->Release();
        decoder->Release();
        factory->Release();
        if (com) CoUninitialize();
        return false;
    }

    pixels.resize(width * height * 4);

    if (FAILED(converter->CopyPixels(
        nullptr,
        width * 4,
        static_cast<UINT>(pixels.size()),
        pixels.data()
    )))
    {
        pixels.clear();
        converter->Release();
        frame->Release();
        decoder->Release();
        factory->Release();
        if (com) CoUninitialize();
        return false;
    }

    w = static_cast<int>(width);
    h = static_cast<int>(height);
    ch = 4;

    converter->Release();
    frame->Release();
    decoder->Release();
    factory->Release();

    if (com) CoUninitialize();

    return true;
}
#endif

// ===============================
// إعدادات اللاعب والكاميرا
// ===============================

glm::vec3 playerPos = glm::vec3(1.0f, 0.5f, 1.0f);

float yaw = -90.0f;
float pitch = 0.0f;

float lastX = 960.0f;
float lastY = 540.0f;
bool firstMouse = true;

// ===============================
// التوكنات
// ===============================

glm::vec3 coins[] = {
    {1.0f, 0.0f, 4.0f},
    {4.0f, 0.0f, 1.0f},
    {6.0f, 0.0f, 1.0f},
    {8.0f, 0.0f, 8.0f}
};

bool collected[4] = { false, false, false, false };

// ===============================
// حالة اللعبة
// ===============================

float gameTime = 60.0f;
float lastFrame = 0.0f;

bool won = false;
bool lost = false;

// ===============================
// Shaders
// ===============================

const char* vertexShaderSource = R"glsl(
#version 330 core

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoord;

out vec2 TexCoord;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

void main() {
    gl_Position = projection * view * model * vec4(aPos, 1.0);
    TexCoord = aTexCoord;
}
)glsl";

const char* fragmentShaderSource = R"glsl(
#version 330 core

out vec4 FragColor;
in vec2 TexCoord;

uniform sampler2D wallTexture;

void main() {
    FragColor = texture(wallTexture, TexCoord);
}
)glsl";

// ===============================
// المتاهة
// ===============================

int maze[10][10] = {
    {1,1,1,1,1,1,1,1,1,1},
    {1,0,0,0,0,0,0,0,0,1},
    {1,0,1,1,1,0,1,1,0,1},
    {1,0,1,0,0,0,0,1,0,1},
    {1,0,0,0,0,0,0,0,0,1},
    {1,0,1,1,1,1,1,1,0,1},
    {1,0,0,0,0,0,0,1,0,1},
    {1,0,1,1,1,1,0,0,0,1},
    {1,0,0,0,0,0,0,0,0,1},
    {1,1,1,1,1,1,1,1,1,1}
};

// ===============================
// mouse callback
// ===============================

void mouse_callback(GLFWwindow*, double xpos, double ypos)
{
    if (firstMouse)
    {
        lastX = (float)xpos;
        lastY = (float)ypos;
        firstMouse = false;
    }

    float xoffset = (float)xpos - lastX;
    float yoffset = lastY - (float)ypos;

    lastX = (float)xpos;
    lastY = (float)ypos;

    float sensitivity = 0.1f;

    xoffset *= sensitivity;
    yoffset *= sensitivity;

    yaw += xoffset;
    pitch += yoffset;

    if (pitch > 89.0f)
        pitch = 89.0f;

    if (pitch < -89.0f)
        pitch = -89.0f;
}

// ===============================
// فحص جمع التوكنات
// ===============================

void checkCollection(GLFWwindow* window)
{
    int count = 0;

    for (int i = 0; i < 4; i++)
    {
        if (!collected[i])
        {
            glm::vec3 coinPos = coins[i];
            coinPos.y = playerPos.y;

            if (glm::distance(playerPos, coinPos) < 0.7f)
            {
                collected[i] = true;
                std::cout << "Token collected: " << i + 1 << std::endl;
            }
        }

        if (collected[i])
            count++;
    }

    if (count == 4)
    {
        won = true;

        std::cout << "\n====================\n";
        std::cout << "YOU WIN\n";
        std::cout << "All tokens collected\n";
        std::cout << "====================\n";

        glfwSetWindowShouldClose(window, true);
    }
}

// ===============================
// حركة اللاعب مع Collision محسن
// ===============================

void processInput(GLFWwindow* window, float deltaTime)
{
    float moveSpeed = 2.5f * deltaTime;

    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
    {
        glfwSetWindowShouldClose(window, true);
    }

    glm::vec3 front = glm::vec3(
        cos(glm::radians(yaw)),
        0.0f,
        sin(glm::radians(yaw))
    );

    front = glm::normalize(front);

    glm::vec3 right = glm::normalize(
        glm::cross(front, glm::vec3(0.0f, 1.0f, 0.0f))
    );

    glm::vec3 nextPos = playerPos;

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        nextPos += front * moveSpeed;

    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        nextPos -= front * moveSpeed;

    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        nextPos -= right * moveSpeed;

    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        nextPos += right * moveSpeed;

    float playerRadius = 0.25f;

    auto isWall = [&](float x, float z)
        {
            int gx = (int)(x + 0.5f);
            int gz = (int)(z + 0.5f);

            if (gx < 0 || gx >= 10 || gz < 0 || gz >= 10)
                return true;

            return maze[gz][gx] == 1;
        };

    if (
        !isWall(nextPos.x + playerRadius, playerPos.z) &&
        !isWall(nextPos.x - playerRadius, playerPos.z) &&
        !isWall(nextPos.x, playerPos.z + playerRadius) &&
        !isWall(nextPos.x, playerPos.z - playerRadius)
        )
    {
        playerPos.x = nextPos.x;
    }

    if (
        !isWall(playerPos.x + playerRadius, nextPos.z) &&
        !isWall(playerPos.x - playerRadius, nextPos.z) &&
        !isWall(playerPos.x, nextPos.z + playerRadius) &&
        !isWall(playerPos.x, nextPos.z - playerRadius)
        )
    {
        playerPos.z = nextPos.z;
    }
}

// ===============================
// تحميل Texture
// ===============================

unsigned int loadTexture(const char* path)
{
    unsigned int id = 0;

    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    int w = 0;
    int h = 0;
    int ch = 0;

    stbi_set_flip_vertically_on_load(true);

    std::string resolvedPath = resolvePath(path);

    std::cout << "Trying to load texture from: " << resolvedPath << std::endl;

    std::vector<unsigned char> fallbackPixels;

    unsigned char* data = stbi_load(
        resolvedPath.c_str(),
        &w,
        &h,
        &ch,
        0
    );

#ifdef _WIN32
    if (!data && loadImageWithWIC(resolvedPath, w, h, ch, fallbackPixels))
    {
        data = fallbackPixels.data();
    }
#endif

    if (data)
    {
        GLenum format = GL_RGB;

        if (ch == 1)
            format = GL_RED;
        else if (ch == 3)
            format = GL_RGB;
        else if (ch == 4)
            format = GL_RGBA;

        glTexImage2D(
            GL_TEXTURE_2D,
            0,
            format,
            w,
            h,
            0,
            format,
            GL_UNSIGNED_BYTE,
            data
        );

        glGenerateMipmap(GL_TEXTURE_2D);

        if (fallbackPixels.empty())
            stbi_image_free(data);

        std::cout << "Texture loaded successfully." << std::endl;
    }
    else
    {
        std::cout << "Failed to load texture: " << resolvedPath << std::endl;

        unsigned char white[] = { 255, 255, 255, 255 };

        glTexImage2D(
            GL_TEXTURE_2D,
            0,
            GL_RGBA,
            1,
            1,
            0,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            white
        );
    }

    return id;
}

// ===============================
// main
// ===============================

int main()
{
    if (!glfwInit())
    {
        std::cout << "GLFW init failed" << std::endl;
        return -1;
    }

    GLFWmonitor* monitor = glfwGetPrimaryMonitor();

    if (!monitor)
    {
        std::cout << "No primary monitor found" << std::endl;
        glfwTerminate();
        return -1;
    }

    const GLFWvidmode* mode = glfwGetVideoMode(monitor);

    if (!mode)
    {
        std::cout << "No video mode found" << std::endl;
        glfwTerminate();
        return -1;
    }

    lastX = mode->width / 2.0f;
    lastY = mode->height / 2.0f;

    GLFWwindow* window = glfwCreateWindow(
        mode->width,
        mode->height,
        "Maze Final Game",
        monitor,
        NULL
    );

    if (!window)
    {
        std::cout << "Window creation failed" << std::endl;
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);

    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    glfwSetCursorPosCallback(window, mouse_callback);

    if (glewInit() != GLEW_OK)
    {
        std::cout << "GLEW init failed" << std::endl;
        glfwTerminate();
        return -1;
    }

    glViewport(0, 0, mode->width, mode->height);
    glEnable(GL_DEPTH_TEST);

    // ===============================
    // Shader compile
    // ===============================

    unsigned int v = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(v, 1, &vertexShaderSource, 0);
    glCompileShader(v);

    unsigned int f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(f, 1, &fragmentShaderSource, 0);
    glCompileShader(f);

    unsigned int shader = glCreateProgram();
    glAttachShader(shader, v);
    glAttachShader(shader, f);
    glLinkProgram(shader);

    glDeleteShader(v);
    glDeleteShader(f);

    glUseProgram(shader);
    glUniform1i(glGetUniformLocation(shader, "wallTexture"), 0);

    // ===============================
    // Cube vertices
    // ===============================

    float vertices[] = {
        -0.5f,-0.5f,-0.5f, 0.0f,0.0f,
         0.5f,-0.5f,-0.5f, 1.0f,0.0f,
         0.5f, 0.5f,-0.5f, 1.0f,1.0f,
         0.5f, 0.5f,-0.5f, 1.0f,1.0f,
        -0.5f, 0.5f,-0.5f, 0.0f,1.0f,
        -0.5f,-0.5f,-0.5f, 0.0f,0.0f,

        -0.5f,-0.5f, 0.5f, 0.0f,0.0f,
         0.5f,-0.5f, 0.5f, 1.0f,0.0f,
         0.5f, 0.5f, 0.5f, 1.0f,1.0f,
         0.5f, 0.5f, 0.5f, 1.0f,1.0f,
        -0.5f, 0.5f, 0.5f, 0.0f,1.0f,
        -0.5f,-0.5f, 0.5f, 0.0f,0.0f,

        -0.5f, 0.5f, 0.5f, 1.0f,0.0f,
        -0.5f, 0.5f,-0.5f, 1.0f,1.0f,
        -0.5f,-0.5f,-0.5f, 0.0f,1.0f,
        -0.5f,-0.5f,-0.5f, 0.0f,1.0f,
        -0.5f,-0.5f, 0.5f, 0.0f,0.0f,
        -0.5f, 0.5f, 0.5f, 1.0f,0.0f,

         0.5f, 0.5f, 0.5f, 1.0f,0.0f,
         0.5f, 0.5f,-0.5f, 1.0f,1.0f,
         0.5f,-0.5f,-0.5f, 0.0f,1.0f,
         0.5f,-0.5f,-0.5f, 0.0f,1.0f,
         0.5f,-0.5f, 0.5f, 0.0f,0.0f,
         0.5f, 0.5f, 0.5f, 1.0f,0.0f,

        -0.5f,-0.5f,-0.5f, 0.0f,1.0f,
         0.5f,-0.5f,-0.5f, 1.0f,1.0f,
         0.5f,-0.5f, 0.5f, 1.0f,0.0f,
         0.5f,-0.5f, 0.5f, 1.0f,0.0f,
        -0.5f,-0.5f, 0.5f, 0.0f,0.0f,
        -0.5f,-0.5f,-0.5f, 0.0f,1.0f,

        -0.5f, 0.5f,-0.5f, 0.0f,1.0f,
         0.5f, 0.5f,-0.5f, 1.0f,1.0f,
         0.5f, 0.5f, 0.5f, 1.0f,0.0f,
         0.5f, 0.5f, 0.5f, 1.0f,0.0f,
        -0.5f, 0.5f, 0.5f, 0.0f,0.0f,
        -0.5f, 0.5f,-0.5f, 0.0f,1.0f
    };

    unsigned int VBO, VAO;

    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);

    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);

    glBufferData(
        GL_ARRAY_BUFFER,
        sizeof(vertices),
        vertices,
        GL_STATIC_DRAW
    );

    glVertexAttribPointer(
        0,
        3,
        GL_FLOAT,
        GL_FALSE,
        5 * sizeof(float),
        (void*)0
    );
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(
        1,
        2,
        GL_FLOAT,
        GL_FALSE,
        5 * sizeof(float),
        (void*)(3 * sizeof(float))
    );
    glEnableVertexAttribArray(1);

    // الأرض والسقف = wall.jpg
    unsigned int floorTex = loadTexture("assets/wall.jpg");

    // الحيطان = floor.jpg
    unsigned int wallTex = loadTexture("assets/floor.jpg");

    // ===============================
    // Game Loop
    // ===============================

    while (!glfwWindowShouldClose(window))
    {
        float currentFrame = (float)glfwGetTime();
        float deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        if (!won && !lost)
        {
            gameTime -= deltaTime;

            if (gameTime <= 0.0f)
            {
                lost = true;

                std::cout << "\n====================\n";
                std::cout << "YOU LOSE\n";
                std::cout << "Time is over\n";
                std::cout << "====================\n";

#ifdef _WIN32
                Sleep(2000);
#endif

                glfwSetWindowShouldClose(window, true);
            }
        }

        if (!won && !lost)
        {
            processInput(window, deltaTime);
            checkCollection(window);
        }

        std::string title =
            "Maze Final Game | Time: " +
            std::to_string((int)gameTime) +
            " | Tokens: ";

        int score = 0;

        for (int i = 0; i < 4; i++)
        {
            if (collected[i])
                score++;
        }

        title += std::to_string(score) + "/4";

        glfwSetWindowTitle(window, title.c_str());

        glClearColor(0.1f, 0.1f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glUseProgram(shader);

        glm::vec3 front;
        front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
        front.y = sin(glm::radians(pitch));
        front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
        front = glm::normalize(front);

        glm::mat4 view = glm::lookAt(
            playerPos,
            playerPos + front,
            glm::vec3(0.0f, 1.0f, 0.0f)
        );

        glm::mat4 proj = glm::perspective(
            glm::radians(45.0f),
            (float)mode->width / (float)mode->height,
            0.1f,
            100.0f
        );

        glUniformMatrix4fv(
            glGetUniformLocation(shader, "projection"),
            1,
            GL_FALSE,
            glm::value_ptr(proj)
        );

        glUniformMatrix4fv(
            glGetUniformLocation(shader, "view"),
            1,
            GL_FALSE,
            glm::value_ptr(view)
        );

        glActiveTexture(GL_TEXTURE0);
        glBindVertexArray(VAO);

        // ===============================
        // رسم الجدران
        // ===============================

        glBindTexture(GL_TEXTURE_2D, wallTex);

        for (int i = 0; i < 10; i++)
        {
            for (int j = 0; j < 10; j++)
            {
                if (maze[i][j] == 1)
                {
                    glm::mat4 model = glm::mat4(1.0f);
                    model = glm::translate(model, glm::vec3(j, 0.5f, i));
                    model = glm::scale(model, glm::vec3(1.0f, 3.0f, 1.0f));

                    glUniformMatrix4fv(
                        glGetUniformLocation(shader, "model"),
                        1,
                        GL_FALSE,
                        glm::value_ptr(model)
                    );

                    glDrawArrays(GL_TRIANGLES, 0, 36);
                }
            }
        }

        // ===============================
        // رسم الأرض
        // ===============================

        glBindTexture(GL_TEXTURE_2D, floorTex);

        glm::mat4 floorModel = glm::mat4(1.0f);
        floorModel = glm::translate(floorModel, glm::vec3(4.5f, -0.55f, 4.5f));
        floorModel = glm::scale(floorModel, glm::vec3(10.0f, 0.1f, 10.0f));

        glUniformMatrix4fv(
            glGetUniformLocation(shader, "model"),
            1,
            GL_FALSE,
            glm::value_ptr(floorModel)
        );

        glDrawArrays(GL_TRIANGLES, 0, 36);

        // ===============================
        // رسم السقف
        // ===============================

        glBindTexture(GL_TEXTURE_2D, floorTex);

        glm::mat4 ceilingModel = glm::mat4(1.0f);
        ceilingModel = glm::translate(ceilingModel, glm::vec3(4.5f, 2.0f, 4.5f));
        ceilingModel = glm::scale(ceilingModel, glm::vec3(10.0f, 0.1f, 10.0f));

        glUniformMatrix4fv(
            glGetUniformLocation(shader, "model"),
            1,
            GL_FALSE,
            glm::value_ptr(ceilingModel)
        );

        glDrawArrays(GL_TRIANGLES, 0, 36);

        // ===============================
        // رسم التوكنات
        // ===============================

        for (int i = 0; i < 4; i++)
        {
            if (!collected[i])
            {
                glm::mat4 model = glm::mat4(1.0f);
                model = glm::translate(model, coins[i]);
                model = glm::scale(model, glm::vec3(0.3f));

                glUniformMatrix4fv(
                    glGetUniformLocation(shader, "model"),
                    1,
                    GL_FALSE,
                    glm::value_ptr(model)
                );

                glDrawArrays(GL_TRIANGLES, 0, 36);
            }
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteBuffers(1, &VBO);
    glDeleteVertexArrays(1, &VAO);
    glDeleteTextures(1, &wallTex);
    glDeleteTextures(1, &floorTex);

    glfwTerminate();

    return 0;
}
