#include <GL/glew.h>
#include <SFML/Graphics.hpp>
#include <SFML/OpenGL.hpp>
#include <iostream>
#include <vector>
#include <cmath>
#include <optional>

#include "math3d.h"
#include "objloader.h"
#include "camera.h"

GLuint Program = 0;
GLuint InstanceVBO = 0;        // смещения инстансов
GLuint InstanceScaleVBO = 0;   // индивидуальные масштабы инстансов
GLuint fallbackTexture = 0;

Mesh mesh1;
Mesh mesh2;

const float BASE_SCALE_1 = 0.03f;   // масштаб obj1
const float BASE_SCALE_2 = 1.5f;    // масштаб obj2

const int RING_COUNT = 16;          // копий в каждом кольце
const int TOTAL_INSTANCES = RING_COUNT * 3;  // 3 кольца

// Радиусы колец
const float RING_RADIUS_XZ = 0.8f;  // горизонтальное кольцо (в плоскости XZ)
const float RING_RADIUS_XY = 0.7f;  // вертикальное кольцо (в плоскости XY)
const float RING_RADIUS_YZ = 0.75f; // вертикальное кольцо (в плоскости YZ)

// Скорости вращения по орбитам (рад/с)
const float RING_SPEED_XZ = 0.50f;
const float RING_SPEED_XY = 0.35f;
const float RING_SPEED_YZ = 0.25f;

// Скорости вращения вокруг своей оси (рад/с)
const float SPIN_SPEED_1 = 1.2f;
const float SPIN_SPEED_2 = 1.5f;

// Текущее время анимации
float gTime = 0.0f;

// Камера с перспективной проекцией
Camera gCamera;
float gAspect = 800.0f / 600.0f;


const char* VertexShaderSource = R"(
#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec3 aNormal;
layout(location = 3) in vec3 aOffset;      // смещение инстанса
layout(location = 4) in float aInstScale;  // индивидуальный масштаб инстанса

uniform float uScale;
uniform vec3  uCenter;
uniform float uSpin;       // угол вращения вокруг своей оси
uniform mat4  uView;
uniform mat4  uProj;

out vec2 vUV;
out vec3 vNormal;

void main() {
    // Вращение вокруг своей оси (вокруг Y)
    float c = cos(uSpin);
    float s = sin(uSpin);
    mat3 rotY = mat3(
        c, 0.0, s,
        0.0, 1.0, 0.0,
        -s, 0.0, c
    );

    // Масштаб = базовый * индивидуальный
    vec3 pos = aPos * uScale * aInstScale;
    pos = rotY * pos;
    pos += uCenter + aOffset;

    gl_Position = uProj * uView * vec4(pos, 1.0);
    vUV = aUV;
    vNormal = rotY * aNormal;
}
)";

const char* FragShaderSource = R"(
#version 330 core
in vec2 vUV;
in vec3 vNormal;
out vec4 FragColor;

uniform sampler2D uTex;
uniform vec3 uTint;
uniform vec3 uLightDir;

void main() {
    vec3 n = normalize(vNormal);
    float diff = max(dot(n, normalize(-uLightDir)), 0.0);
    float ambient = 0.25;
    vec3 base = texture(uTex, vUV).rgb * uTint;
    FragColor = vec4(base * (ambient + diff), 1.0);
}
)";


void ShaderLog(GLuint shader) {
    int len = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
    if (len > 1) {
        std::vector<char> log(len);
        int written = 0;
        glGetShaderInfoLog(shader, len, &written, log.data());
        std::cout << "InfoLog: " << log.data() << std::endl;
    }
}

const char* getGLErrorString(GLenum error) {
    switch (error) {
    case GL_NO_ERROR:                      return "GL_NO_ERROR";
    case GL_INVALID_ENUM:                  return "GL_INVALID_ENUM";
    case GL_INVALID_VALUE:                 return "GL_INVALID_VALUE";
    case GL_INVALID_OPERATION:             return "GL_INVALID_OPERATION";
    case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
    case GL_OUT_OF_MEMORY:                 return "GL_OUT_OF_MEMORY";
    default:                               return "Unknown OpenGL error";
    }
}

void checkOpenGLerror() {
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        std::cerr << "[OpenGL Error] " << getGLErrorString(err)
            << " (0x" << std::hex << err << std::dec << ")" << std::endl;
    }
}

GLuint createCheckerTexture(int size = 64) {
    std::vector<unsigned char> data(size * size * 3);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            bool c = ((x / 8) ^ (y / 8)) & 1;
            unsigned char v = c ? 220 : 40;
            int idx = (y * size + x) * 3;
            data[idx + 0] = v;
            data[idx + 1] = v;
            data[idx + 2] = v;
        }

    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, size, size, 0,
        GL_RGB, GL_UNSIGNED_BYTE, data.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}


void InitShader() {
    GLuint vShader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vShader, 1, &VertexShaderSource, NULL);
    glCompileShader(vShader);
    std::cout << "vertex shader\n";
    ShaderLog(vShader);

    GLuint fShader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fShader, 1, &FragShaderSource, NULL);
    glCompileShader(fShader);
    std::cout << "fragment shader\n";
    ShaderLog(fShader);

    Program = glCreateProgram();
    glAttachShader(Program, vShader);
    glAttachShader(Program, fShader);
    glLinkProgram(Program);

    int link_ok;
    glGetProgramiv(Program, GL_LINK_STATUS, &link_ok);
    if (!link_ok) {
        std::cout << "error link program\n";
        return;
    }

    checkOpenGLerror();
}


void Init() {
    InitShader();

    mesh1 = loadOBJ("models/obj1/model.obj", "models/obj1");
    mesh2 = loadOBJ("models/obj2/model.obj", "models/obj2");

    for (auto& sm : mesh1.submeshes) setupSubMesh(sm);
    for (auto& sm : mesh2.submeshes) setupSubMesh(sm);

    // Три кольца в разных плоскостях с разными радиусами
    // и разными размерами копий
    std::vector<Vec3>  offsets;
    std::vector<float> scales;
    offsets.reserve(TOTAL_INSTANCES);
    scales.reserve(TOTAL_INSTANCES);

    // добавить кольцо
    // axis: 0 = XZ (Y=0), 1 = XY (Z=0), 2 = YZ (X=0)
    auto addRing = [&](int axis, float radius, float normalOffset,
        float baseScale, float scaleVariation) {
            for (int i = 0; i < RING_COUNT; ++i) {
                float angle = 2.0f * 3.1415926f * i / RING_COUNT;
                float c = std::cos(angle) * radius;
                float s = std::sin(angle) * radius;

                Vec3 pos;
                if (axis == 0)      pos = Vec3(c, normalOffset, s);   // XZ
                else if (axis == 1) pos = Vec3(c, s, normalOffset);   // XY
                else                pos = Vec3(normalOffset, c, s);   // YZ

                offsets.push_back(pos);

                // Разный размер: синусоидальное изменение в пределах ±variation
                float t = (float)i / (float)RING_COUNT;
                float variation = std::sin(t * 6.28318f * 2.0f) * scaleVariation;
                scales.push_back(baseScale * (1.0f + variation));
            }
        };

    // Кольцо 1: XZ (горизонтальное)
    addRing(0, RING_RADIUS_XZ, 0.0f, 1.0f, 0.30f);

    // Кольцо 2: XY (вертикальное)
    addRing(1, RING_RADIUS_XY, -0.5f, 0.85f, 0.25f);

    // Кольцо 3: YZ (вертикальное)
    addRing(2, RING_RADIUS_YZ, 0.0f, 0.7f, 0.20f);

    // Буфер смещений — динамический, потому что пересчитывается каждый кадр
    glGenBuffers(1, &InstanceVBO);
    glBindBuffer(GL_ARRAY_BUFFER, InstanceVBO);
    glBufferData(GL_ARRAY_BUFFER,
        offsets.size() * sizeof(Vec3),
        offsets.data(),
        GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    // Буфер индивидуальных масштабов — статический
    glGenBuffers(1, &InstanceScaleVBO);
    glBindBuffer(GL_ARRAY_BUFFER, InstanceScaleVBO);
    glBufferData(GL_ARRAY_BUFFER,
        scales.size() * sizeof(float),
        scales.data(),
        GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    // Привязываем оба буфера ко всем подмешам obj2
    for (auto& sm : mesh2.submeshes) {
        attachInstanceBuffer(sm, InstanceVBO);
        attachInstanceScaleBuffer(sm, InstanceScaleVBO);
    }

    fallbackTexture = createCheckerTexture();

    glEnable(GL_DEPTH_TEST);
    checkOpenGLerror();
}


// Пересчёт позиций объектов на кольцах с учётом времени.
// Вызывается каждый кадр перед отрисовкой.
void updateOrbits(float time) {
    std::vector<Vec3> offsets;
    offsets.reserve(TOTAL_INSTANCES);

    auto addRing = [&](int axis, float radius, float normalOffset,
        float speed) {
            for (int i = 0; i < RING_COUNT; ++i) {
                // Угол = базовый угол + смещение по времени
                float angle = 2.0f * 3.1415926f * i / RING_COUNT
                    + time * speed;
                float c = std::cos(angle) * radius;
                float s = std::sin(angle) * radius;

                Vec3 pos;
                if (axis == 0)      pos = Vec3(c, normalOffset, s);   // XZ
                else if (axis == 1) pos = Vec3(c, s, normalOffset);   // XY
                else                pos = Vec3(normalOffset, c, s);   // YZ

                offsets.push_back(pos);
            }
        };

    addRing(0, RING_RADIUS_XZ, 0.0f, RING_SPEED_XZ);
    addRing(1, RING_RADIUS_XY, -0.5f, RING_SPEED_XY);
    addRing(2, RING_RADIUS_YZ, 0.0f, RING_SPEED_YZ);

    glBindBuffer(GL_ARRAY_BUFFER, InstanceVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
        offsets.size() * sizeof(Vec3),
        offsets.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}


void drawMesh(const Mesh& mesh, float scale, const Vec3& center,
    const Vec3& tint, bool instanced, int instanceCount,
    float spin) {
    glUniform1f(glGetUniformLocation(Program, "uScale"), scale);
    glUniform3f(glGetUniformLocation(Program, "uCenter"),
        center.x, center.y, center.z);
    glUniform3f(glGetUniformLocation(Program, "uTint"),
        tint.x, tint.y, tint.z);
    glUniform1f(glGetUniformLocation(Program, "uSpin"), spin);

    for (const SubMesh& sm : mesh.submeshes) {
        if (sm.count == 0) continue;

        glActiveTexture(GL_TEXTURE0);
        if (sm.texture != 0)
            glBindTexture(GL_TEXTURE_2D, sm.texture);
        else
            glBindTexture(GL_TEXTURE_2D, fallbackTexture);
        glUniform1i(glGetUniformLocation(Program, "uTex"), 0);

        glBindVertexArray(sm.VAO);
        if (instanced)
            glDrawArraysInstanced(GL_TRIANGLES, 0, sm.count, instanceCount);
        else
            glDrawArrays(GL_TRIANGLES, 0, sm.count);
        glBindVertexArray(0);
    }
}

void Draw() {
    glUseProgram(Program);

    Mat4 view = gCamera.viewMatrix();
    Mat4 proj = gCamera.projectionMatrix(gAspect);
    glUniformMatrix4fv(glGetUniformLocation(Program, "uView"),
        1, GL_FALSE, view.m);
    glUniformMatrix4fv(glGetUniformLocation(Program, "uProj"),
        1, GL_FALSE, proj.m);

    glUniform3f(glGetUniformLocation(Program, "uLightDir"),
        0.5f, -1.0f, -0.5f);

    glVertexAttrib1f(4, 1.0f);

    // obj1 — большой в центре, вращается вокруг своей оси
    drawMesh(mesh1, BASE_SCALE_1, Vec3(0.0f, 0.0f, 0.0f),
        Vec3(1.0f, 0.8f, 0.8f), false, 0,
        gTime * SPIN_SPEED_1);

    // obj2 — три кольца, объекты на орбитах и вращаются вокруг оси
    drawMesh(mesh2, BASE_SCALE_2, Vec3(0.0f, 0.0f, 0.0f),
        Vec3(0.8f, 1.0f, 0.8f), true, TOTAL_INSTANCES,
        gTime * SPIN_SPEED_2);

    glUseProgram(0);
    checkOpenGLerror();
}


void Release() {
    glUseProgram(0);
    glDeleteProgram(Program);
    releaseMesh(mesh1);
    releaseMesh(mesh2);
    if (InstanceVBO) glDeleteBuffers(1, &InstanceVBO);
    if (InstanceScaleVBO) glDeleteBuffers(1, &InstanceScaleVBO);
    if (fallbackTexture) glDeleteTextures(1, &fallbackTexture);
}


int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    sf::ContextSettings settings;
    settings.depthBits = 24;

    sf::Window window(
        sf::VideoMode({ 800, 600 }),
        "OpenGL OBJ + MTL + Instancing (3 rings, orbits + spin) + Camera",
        sf::Style::Default,
        sf::State::Windowed,
        settings
    );

    window.setVerticalSyncEnabled(true);
    window.setActive(true);
    glewInit();

    Init();

    std::cout << "Камера:\n"
        << "  W/S — вперёд/назад (по направлению взгляда)\n"
        << "  A/D — влево/вправо\n"
        << "  Space/Shift — вверх/вниз\n"
        << "  Стрелки — поворот камеры\n";

    sf::Clock clock;

    while (window.isOpen()) {
        while (const std::optional event = window.pollEvent()) {
            if (event->is<sf::Event::Closed>())
                window.close();
            else if (const auto* resized = event->getIf<sf::Event::Resized>()) {
                glViewport(0, 0, resized->size.x, resized->size.y);
                if (resized->size.y > 0)
                    gAspect = float(resized->size.x) / float(resized->size.y);
            }
        }

        // Время анимации и шаг камеры
        float now = clock.getElapsedTime().asSeconds();
        float dt = now - gTime;
        gTime = now;
        gCamera.handleInput(dt);

        // Пересчёт позиций на кольцах
        updateOrbits(gTime);

        glClearColor(0.2f, 0.2f, 0.2f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        Draw();
        window.display();
    }

    Release();
    return 0;
}