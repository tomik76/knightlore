#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <iostream>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <ctime>

// Window dimensions
const GLuint WIDTH = 1280;
const GLuint HEIGHT = 720;

// Bee Flight State
struct Bee {
    glm::vec3 position = glm::vec3(0.0f, 5.0f, 0.0f);
    glm::vec3 velocity = glm::vec3(0.0f, 0.0f, 0.0f);
    float pitch = 0.0f; // x-axis rotation
    float yaw = -90.0f;   // y-axis rotation
    float roll = 0.0f;  // z-axis rotation
    float speed = 0.0f;
    float maxSpeed = 15.0f;
    float throttle = 0.0f;
};

Bee playerBee;

// Flower structure
struct Flower {
    glm::vec3 position;
    glm::vec3 color;
};

std::vector<Flower> flowers;

// Input state
bool keys[1024];

void key_callback(GLFWwindow* window, int key, int scancode, int action, int mode) {
    (void)scancode;
    (void)mode;
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(window, GL_TRUE);
    if (key >= 0 && key < 1024) {
        if (action == GLFW_PRESS)
            keys[key] = true;
        else if (action == GLFW_RELEASE)
            keys[key] = false;
    }
}

// Shaders
const char* vertexShaderSource = "#version 330 core\n"
"layout (location = 0) in vec3 aPos;\n"
"layout (location = 1) in vec3 aNormal;\n"
"out vec3 FragPos;\n"
"out vec3 Normal;\n"
"uniform mat4 model;\n"
"uniform mat4 view;\n"
"uniform mat4 projection;\n"
"void main()\n"
"{\n"
"   FragPos = vec3(model * vec4(aPos, 1.0));\n"
"   Normal = mat3(transpose(inverse(model))) * aNormal;\n"
"   gl_Position = projection * view * model * vec4(aPos, 1.0);\n"
"}\n";

const char* fragmentShaderSource = "#version 330 core\n"
"out vec4 FragColor;\n"
"in vec3 FragPos;\n"
"in vec3 Normal;\n"
"uniform vec3 objectColor;\n"
"uniform vec3 lightPos;\n"
"uniform vec3 viewPos;\n"
"void main()\n"
"{\n"
"   // Ambient\n"
"   float ambientStrength = 0.3;\n"
"   vec3 ambient = ambientStrength * vec3(1.0, 1.0, 1.0);\n"
"   \n"
"   // Diffuse\n"
"   vec3 norm = normalize(Normal);\n"
"   vec3 lightDir = normalize(lightPos - FragPos);\n"
"   float diff = max(dot(norm, lightDir), 0.0);\n"
"   vec3 diffuse = diff * vec3(1.0, 1.0, 1.0);\n"
"   \n"
"   vec3 result = (ambient + diffuse) * objectColor;\n"
"   FragColor = vec4(result, 1.0);\n"
"}\n";

// Simple Cube Geometry for rendering blocks / bee parts / flowers
GLuint cubeVAO = 0, cubeVBO = 0;
void setupCube() {
    float vertices[] = {
        // positions          // normals
        -0.5f, -0.5f, -0.5f,  0.0f,  0.0f, -1.0f,
         0.5f, -0.5f, -0.5f,  0.0f,  0.0f, -1.0f,
         0.5f,  0.5f, -0.5f,  0.0f,  0.0f, -1.0f,
         0.5f,  0.5f, -0.5f,  0.0f,  0.0f, -1.0f,
        -0.5f,  0.5f, -0.5f,  0.0f,  0.0f, -1.0f,
        -0.5f, -0.5f, -0.5f,  0.0f,  0.0f, -1.0f,

        -0.5f, -0.5f,  0.5f,  0.0f,  0.0f, 1.0f,
         0.5f, -0.5f,  0.5f,  0.0f,  0.0f, 1.0f,
         0.5f,  0.5f,  0.5f,  0.0f,  0.0f, 1.0f,
         0.5f,  0.5f,  0.5f,  0.0f,  0.0f, 1.0f,
        -0.5f,  0.5f,  0.5f,  0.0f,  0.0f, 1.0f,
        -0.5f, -0.5f,  0.5f,  0.0f,  0.0f, 1.0f,

        -0.5f,  0.5f,  0.5f, -1.0f,  0.0f,  0.0f,
        -0.5f,  0.5f, -0.5f, -1.0f,  0.0f,  0.0f,
        -0.5f, -0.5f, -0.5f, -1.0f,  0.0f,  0.0f,
        -0.5f, -0.5f, -0.5f, -1.0f,  0.0f,  0.0f,
        -0.5f, -0.5f,  0.5f, -1.0f,  0.0f,  0.0f,
        -0.5f,  0.5f,  0.5f, -1.0f,  0.0f,  0.0f,

         0.5f,  0.5f,  0.5f,  1.0f,  0.0f,  0.0f,
         0.5f,  0.5f, -0.5f,  1.0f,  0.0f,  0.0f,
         0.5f, -0.5f, -0.5f,  1.0f,  0.0f,  0.0f,
         0.5f, -0.5f, -0.5f,  1.0f,  0.0f,  0.0f,
         0.5f, -0.5f,  0.5f,  1.0f,  0.0f,  0.0f,
         0.5f,  0.5f,  0.5f,  1.0f,  0.0f,  0.0f,

        -0.5f, -0.5f, -0.5f,  0.0f, -1.0f,  0.0f,
         0.5f, -0.5f, -0.5f,  0.0f, -1.0f,  0.0f,
         0.5f, -0.5f,  0.5f,  0.0f, -1.0f,  0.0f,
         0.5f, -0.5f,  0.5f,  0.0f, -1.0f,  0.0f,
        -0.5f, -0.5f,  0.5f,  0.0f, -1.0f,  0.0f,
        -0.5f, -0.5f, -0.5f,  0.0f, -1.0f,  0.0f,

        -0.5f,  0.5f, -0.5f,  0.0f,  1.0f,  0.0f,
         0.5f,  0.5f, -0.5f,  0.0f,  1.0f,  0.0f,
         0.5f,  0.5f,  0.5f,  0.0f,  1.0f,  0.0f,
         0.5f,  0.5f,  0.5f,  0.0f,  1.0f,  0.0f,
        -0.5f,  0.5f,  0.5f,  0.0f,  1.0f,  0.0f,
        -0.5f,  0.5f, -0.5f,  0.0f,  1.0f,  0.0f
    };

    glGenVertexArrays(1, &cubeVAO);
    glGenBuffers(1, &cubeVBO);

    glBindVertexArray(cubeVAO);

    glBindBuffer(GL_ARRAY_BUFFER, cubeVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    // Position attribute
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    // Normal attribute
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}

void drawCube(GLuint shaderProgram, glm::vec3 pos, glm::vec3 scale, glm::vec3 color, float rotAngle = 0.0f, glm::vec3 rotAxis = glm::vec3(0,1,0)) {
    glUseProgram(shaderProgram);

    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, pos);
    if (rotAngle != 0.0f) {
        model = glm::rotate(model, glm::radians(rotAngle), rotAxis);
    }
    model = glm::scale(model, scale);

    glUniform3fv(glGetUniformLocation(shaderProgram, "objectColor"), 1, glm::value_ptr(color));
    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "model"), 1, GL_FALSE, glm::value_ptr(model));

    glBindVertexArray(cubeVAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);
}

void drawBee(GLuint shaderProgram, float time) {
    // Bee orientation matrix based on pitch, yaw, roll
    // We render bee relative to its position and orientation
    
    // Convert yaw, pitch, roll to forward vector
    float yawRad = glm::radians(playerBee.yaw);
    float pitchRad = glm::radians(playerBee.pitch);
    
    glm::vec3 forward;
    forward.x = cos(yawRad) * cos(pitchRad);
    forward.y = sin(pitchRad);
    forward.z = sin(yawRad) * cos(pitchRad);
    forward = glm::normalize(forward);

    glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 right = glm::normalize(glm::cross(forward, up));
    up = glm::normalize(glm::cross(right, forward));

    // We can draw bee parts around playerBee.position using transforms
    glm::vec3 pos = playerBee.position;

    // Abdomen (striped yellow/black chunks or brownish)
    drawCube(shaderProgram, pos - forward * 0.4f, glm::vec3(0.5f, 0.5f, 0.8f), glm::vec3(0.9f, 0.7f, 0.1f));
    drawCube(shaderProgram, pos - forward * 0.2f, glm::vec3(0.52f, 0.52f, 0.3f), glm::vec3(0.1f, 0.1f, 0.1f));

    // Thorax
    drawCube(shaderProgram, pos, glm::vec3(0.5f, 0.5f, 0.5f), glm::vec3(0.8f, 0.5f, 0.1f));

    // Head
    drawCube(shaderProgram, pos + forward * 0.4f, glm::vec3(0.4f, 0.4f, 0.4f), glm::vec3(0.2f, 0.2f, 0.2f));

    // Wings (flapping rapidly)
    float wingFlap = sin(time * 50.0f) * 0.5f;
    
    // Left wing
    glm::vec3 leftWingPos = pos + up * 0.4f - right * 0.3f;
    drawCube(shaderProgram, leftWingPos, glm::vec3(0.6f, 0.05f, 0.3f), glm::vec3(0.9f, 0.9f, 1.0f), wingFlap * 45.0f, right);

    // Right wing
    glm::vec3 rightWingPos = pos + up * 0.4f + right * 0.3f;
    drawCube(shaderProgram, rightWingPos, glm::vec3(0.6f, 0.05f, 0.3f), glm::vec3(0.9f, 0.9f, 1.0f), -wingFlap * 45.0f, right);
}

void initFlowers() {
    srand(static_cast<unsigned int>(time(nullptr)));
    for (int i = 0; i < 50; ++i) {
        float x = static_cast<float>((rand() % 200) - 100);
        float z = static_cast<float>((rand() % 200) - 100);
        glm::vec3 col(static_cast<float>(rand()) / RAND_MAX, static_cast<float>(rand()) / RAND_MAX, 0.8f + static_cast<float>(rand()) / RAND_MAX * 0.2f);
        flowers.push_back({glm::vec3(x, 0.0f, z), col});
    }
}

void drawEnvironment(GLuint shaderProgram) {
    // Ground (large flat green box/plane)
    drawCube(shaderProgram, glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(300.0f, 2.0f, 300.0f), glm::vec3(0.2f, 0.6f, 0.2f));

    // Flowers
    for (const auto& flower : flowers) {
        // Stem
        drawCube(shaderProgram, flower.position + glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(0.1f, 1.0f, 0.1f), glm::vec3(0.1f, 0.5f, 0.1f));
        // Petals / Flower head
        drawCube(shaderProgram, flower.position + glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.6f, 0.2f, 0.6f), flower.color);
    }
}

int main() {
    // Initialize GLFW
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW" << std::endl;
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "3D Bee Flight Simulator", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetKeyCallback(window, key_callback);

    // Initialize GLEW
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        std::cerr << "Failed to initialize GLEW" << std::endl;
        return -1;
    }

    glViewport(0, 0, WIDTH, HEIGHT);
    glEnable(GL_DEPTH_TEST);

    // Compile shaders
    GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertexShader, 1, &vertexShaderSource, NULL);
    glCompileShader(vertexShader);

    GLuint fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragmentShader, 1, &fragmentShaderSource, NULL);
    glCompileShader(fragmentShader);

    GLuint shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    setupCube();
    initFlowers();

    std::cout << "=== 3D BEE FLIGHT SIMULATOR ===" << std::endl;
    std::cout << "Controls:" << std::endl;
    std::cout << " W / S : Increase / Decrease Throttle (Speed)" << std::endl;
    std::cout << " A / D : Turn Left / Right (Yaw)" << std::endl;
    std::cout << " UP / DOWN Arrow : Pitch Up / Down" << std::endl;
    std::cout << " Q / E : Roll Left / Right" << std::endl;
    std::cout << " ESC : Exit" << std::endl;

    float deltaTime = 0.0f;
    float lastFrame = 0.0f;

    while (!glfwWindowShouldClose(window)) {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        glfwPollEvents();

        // Flight Physics Update
        if (keys[GLFW_KEY_W]) playerBee.throttle = std::min(playerBee.throttle + 10.0f * deltaTime, playerBee.maxSpeed);
        if (keys[GLFW_KEY_S]) playerBee.throttle = std::max(playerBee.throttle - 10.0f * deltaTime, 0.0f);

        if (keys[GLFW_KEY_A]) playerBee.yaw += 60.0f * deltaTime;
        if (keys[GLFW_KEY_D]) playerBee.yaw -= 60.0f * deltaTime;

        if (keys[GLFW_KEY_UP]) playerBee.pitch += 40.0f * deltaTime;
        if (keys[GLFW_KEY_DOWN]) playerBee.pitch -= 40.0f * deltaTime;

        if (keys[GLFW_KEY_Q]) playerBee.roll += 60.0f * deltaTime;
        if (keys[GLFW_KEY_E]) playerBee.roll -= 60.0f * deltaTime;

        // Auto-level roll slightly
        playerBee.roll *= (1.0f - 2.0f * deltaTime);

        playerBee.speed = playerBee.throttle;

        // Calculate forward direction vector from yaw and pitch
        float yawRad = glm::radians(playerBee.yaw);
        float pitchRad = glm::radians(playerBee.pitch);
        glm::vec3 forward;
        forward.x = cos(yawRad) * cos(pitchRad);
        forward.y = sin(pitchRad);
        forward.z = sin(yawRad) * cos(pitchRad);
        forward = glm::normalize(forward);

        playerBee.position += forward * playerBee.speed * deltaTime;

        // Ground collision (keep bee above ground)
        if (playerBee.position.y < 0.5f) {
            playerBee.position.y = 0.5f;
            playerBee.pitch = std::max(0.0f, playerBee.pitch);
        }

        // Render
        glClearColor(0.53f, 0.81f, 0.92f, 1.0f); // Sky blue
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glUseProgram(shaderProgram);

        // Camera setup (Third-person chase camera)
        glm::vec3 cameraPos = playerBee.position - forward * 6.0f + glm::vec3(0.0f, 2.0f, 0.0f);
        glm::vec3 cameraTarget = playerBee.position + forward * 2.0f;
        glm::mat4 view = glm::lookAt(cameraPos, cameraTarget, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 projection = glm::perspective(glm::radians(45.0f), (float)WIDTH / (float)HEIGHT, 0.1f, 500.0f);

        glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "view"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "projection"), 1, GL_FALSE, glm::value_ptr(projection));

        glm::vec3 lightPos(50.0f, 100.0f, 50.0f);
        glUniform3fv(glGetUniformLocation(shaderProgram, "lightPos"), 1, glm::value_ptr(lightPos));

        // Draw Environment & Bee
        drawEnvironment(shaderProgram);
        drawBee(shaderProgram, currentFrame);

        glfwSwapBuffers(window);
    }

    glfwTerminate();
    return 0;
}
