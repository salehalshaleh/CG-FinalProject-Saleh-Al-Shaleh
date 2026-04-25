#define GLEW_STATIC
#pragma comment(lib, "opengl32.lib")
#pragma comment(lib, "glfw3.lib")
#pragma comment(lib, "glew32s.lib")

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>

glm::vec3 playerPos = glm::vec3(1.0f, 0.5f, 1.0f);
float yaw = -90.0f;

glm::vec3 coins[] = { {1.0f, 0.0f, 4.0f}, {4.0f, 0.0f, 1.0f}, {6.0f, 0.0f, 1.0f}, {8.0f, 0.0f, 8.0f} };
bool collected[4] = { false, false, false, false };

const char* vertexShaderSource = R"glsl(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoord;
out vec2 TexCoord;
uniform mat4 model, view, projection;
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
void main() { FragColor = texture(wallTexture, TexCoord); }
)glsl";

int maze[10][10] = {
    {1,1,1,1,1,1,1,1,1,1}, {1,0,0,0,0,0,0,0,0,1}, {1,0,1,1,1,0,1,1,0,1}, {1,0,1,0,0,0,0,1,0,1},
    {1,0,0,0,0,0,0,0,0,1}, {1,0,1,1,1,1,1,1,0,1}, {1,0,0,0,0,0,0,1,0,1}, {1,0,1,1,1,1,0,0,0,1},
    {1,0,0,0,0,0,0,0,0,1}, {1,1,1,1,1,1,1,1,1,1}
};

void checkCollection() {
    int count = 0;
    for (int i = 0; i < 4; i++) {
        if (!collected[i]) {
            if (glm::distance(playerPos, coins[i]) < 0.7f) collected[i] = true;
        }
        else {
            count++;
        }
    }
    if (count == 4) exit(0);
}

void processInput(GLFWwindow* window) {
    float moveSpeed = 0.003f;
    float rotSpeed = 0.07f;

    glm::vec3 front = glm::vec3(cos(glm::radians(yaw)), 0, sin(glm::radians(yaw)));
    glm::vec3 right = glm::normalize(glm::cross(front, glm::vec3(0, 1, 0)));
    glm::vec3 nextPos = playerPos;

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) nextPos += front * moveSpeed;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) nextPos -= front * moveSpeed;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) nextPos -= right * moveSpeed;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) nextPos += right * moveSpeed;
    if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS) yaw -= rotSpeed;
    if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS) yaw += rotSpeed;

    int gridX = (int)(nextPos.x + 0.5f);
    int gridZ = (int)(nextPos.z + 0.5f);
    if (gridX >= 0 && gridX < 10 && gridZ >= 0 && gridZ < 10 && maze[gridZ][gridX] == 0) {
        playerPos = nextPos;
    }
}

unsigned int loadTexture(const char* path) {
    unsigned int id; glGenTextures(1, &id); glBindTexture(GL_TEXTURE_2D, id);
    int w, h, ch; unsigned char* data = stbi_load(path, &w, &h, &ch, 0);
    if (data) { glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, data); glGenerateMipmap(GL_TEXTURE_2D); }
    stbi_image_free(data); return id;
}

int main() {
    glfwInit();
    GLFWmonitor* primaryMonitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = glfwGetVideoMode(primaryMonitor);

    GLFWwindow* window = glfwCreateWindow(mode->width, mode->height, "Maze Final Game", primaryMonitor, NULL);
    glfwMakeContextCurrent(window);
    glewInit();
    glEnable(GL_DEPTH_TEST);

    unsigned int v = glCreateShader(GL_VERTEX_SHADER); glShaderSource(v, 1, &vertexShaderSource, 0); glCompileShader(v);
    unsigned int f = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(f, 1, &fragmentShaderSource, 0); glCompileShader(f);
    unsigned int shader = glCreateProgram(); glAttachShader(shader, v); glAttachShader(shader, f); glLinkProgram(shader);

    float vertices[] = { -0.5f,-0.5f,-0.5f, 0.0f,0.0f, 0.5f,-0.5f,-0.5f, 1.0f,0.0f, 0.5f,0.5f,-0.5f, 1.0f,1.0f, 0.5f,0.5f,-0.5f, 1.0f,1.0f, -0.5f,0.5f,-0.5f, 0.0f,1.0f, -0.5f,-0.5f,-0.5f, 0.0f,0.0f, -0.5f,-0.5f,0.5f, 0.0f,0.0f, 0.5f,-0.5f,0.5f, 1.0f,0.0f, 0.5f,0.5f,0.5f, 1.0f,1.0f, 0.5f,0.5f,0.5f, 1.0f,1.0f, -0.5f,0.5f,0.5f, 0.0f,1.0f, -0.5f,-0.5f,0.5f, 0.0f,0.0f, -0.5f,0.5f,0.5f, 1.0f,0.0f, -0.5f,0.5f,-0.5f, 1.0f,1.0f, -0.5f,-0.5f,-0.5f, 0.0f,1.0f, -0.5f,-0.5f,-0.5f, 0.0f,1.0f, -0.5f,-0.5f,0.5f, 0.0f,0.0f, -0.5f,0.5f,0.5f, 1.0f,0.0f, 0.5f,0.5f,0.5f, 1.0f,0.0f, 0.5f,0.5f,-0.5f, 1.0f,1.0f, 0.5f,-0.5f,-0.5f, 0.0f,1.0f, 0.5f,-0.5f,-0.5f, 0.0f,1.0f, 0.5f,-0.5f,0.5f, 0.0f,0.0f, 0.5f,0.5f,0.5f, 1.0f,0.0f, -0.5f,-0.5f,-0.5f, 0.0f,1.0f, 0.5f,-0.5f,-0.5f, 1.0f,1.0f, 0.5f,-0.5f,0.5f, 1.0f,0.0f, 0.5f,-0.5f,0.5f, 1.0f,0.0f, -0.5f,-0.5f,0.5f, 0.0f,0.0f, -0.5f,-0.5f,-0.5f, 0.0f,1.0f, -0.5f,0.5f,-0.5f, 0.0f,1.0f, 0.5f,0.5f,-0.5f, 1.0f,1.0f, 0.5f,0.5f,0.5f, 1.0f,0.0f, 0.5f,0.5f,0.5f, 1.0f,0.0f, -0.5f,0.5f,0.5f, 0.0f,0.0f, -0.5f,0.5f,-0.5f, 0.0f,1.0f };
    unsigned int VBO, VAO; glGenVertexArrays(1, &VAO); glGenBuffers(1, &VBO);
    glBindVertexArray(VAO); glBindBuffer(GL_ARRAY_BUFFER, VBO); glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float))); glEnableVertexAttribArray(1);

    unsigned int wallTex = loadTexture("wall.png");
    unsigned int floorTex = loadTexture("floor.png"); 

    while (!glfwWindowShouldClose(window)) {
        processInput(window);
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, true);
        checkCollection();

        int width, height;
        glfwGetFramebufferSize(window, &width, &height);

        glViewport(0, 0, width, height);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glUseProgram(shader);

        glm::vec3 front;
        front.x = cos(glm::radians(yaw)); front.y = 0; front.z = sin(glm::radians(yaw));
        glm::mat4 view = glm::lookAt(playerPos, playerPos + front, glm::vec3(0, 1, 0));

        glBindTexture(GL_TEXTURE_2D, floorTex);
        glm::mat4 floorModel = glm::mat4(1.0f);
        floorModel = glm::translate(floorModel, glm::vec3(4.5f, -0.5f, 4.5f));
        floorModel = glm::scale(floorModel, glm::vec3(10.0f, 0.1f, 10.0f));
        glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, glm::value_ptr(floorModel));
        glDrawArrays(GL_TRIANGLES, 0, 36);

        glm::mat4 proj = glm::perspective(glm::radians(45.0f), (float)width / (float)height, 0.1f, 100.0f);

        glUniformMatrix4fv(glGetUniformLocation(shader, "projection"), 1, GL_FALSE, glm::value_ptr(proj));
        glUniformMatrix4fv(glGetUniformLocation(shader, "view"), 1, GL_FALSE, glm::value_ptr(view));

        glBindTexture(GL_TEXTURE_2D, wallTex);
        for (int i = 0; i < 10; i++) for (int j = 0; j < 10; j++) if (maze[i][j]) {
            glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(j, 0, i));
            glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, glm::value_ptr(model));
            glDrawArrays(GL_TRIANGLES, 0, 36);

        for (int i = 0; i < 4; i++) {
            if (!collected[i]) {
                glm::mat4 model = glm::translate(glm::mat4(1.0f), coins[i]);
                model = glm::scale(model, glm::vec3(0.3f));
                glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, glm::value_ptr(model));
                glDrawArrays(GL_TRIANGLES, 0, 36);
            }
        }
        glfwSwapBuffers(window); glfwPollEvents();
    }
    glfwTerminate(); return 0;
}