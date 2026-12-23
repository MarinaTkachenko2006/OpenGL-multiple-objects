#pragma once
#include "math3d.h"
#include <SFML/Window/Keyboard.hpp>
#include <algorithm>
#include <cmath>

// Свободная камера с перспективной проекцией.
// "Вперёд" — направление взгляда, заданное углами yaw/pitch.
struct Camera {
    Vec3 position{ 0.0f, 0.15f, 2.6f };
    float yaw = -90.0f;     // горизонтальный поворот, градусы; -90 смотрит вдоль -Z
    float pitch = -3.0f;    // вертикальный поворот, градусы
    float fovDeg = 60.0f;
    float nearZ = 0.05f;
    float farZ = 40.0f;
    float moveSpeed = 1.4f;
    float rotateSpeed = 80.0f;

    Vec3 forward() const {
        const float yr = yaw * 3.14159265f / 180.0f;
        const float pr = pitch * 3.14159265f / 180.0f;
        return normalize(Vec3(
            std::cos(pr) * std::cos(yr),
            std::sin(pr),
            std::cos(pr) * std::sin(yr)
        ));
    }

    Vec3 right() const {
        return normalize(cross(forward(), Vec3(0.0f, 1.0f, 0.0f)));
    }

    Mat4 viewMatrix() const {
        Vec3 f = forward();
        return Mat4::lookAt(position, position + f, Vec3(0.0f, 1.0f, 0.0f));
    }

    Mat4 projectionMatrix(float aspect) const {
        if (aspect < 0.01f) aspect = 0.01f;
        return Mat4::perspective(fovDeg, aspect, nearZ, farZ);
    }

    void handleInput(float dt) {
        using Key = sf::Keyboard::Key;
        const Vec3 f = forward();
        const Vec3 r = right();
        const float step = moveSpeed * dt;
        const float turn = rotateSpeed * dt;

        // Вперёд/назад — вдоль направления взгляда
        if (sf::Keyboard::isKeyPressed(Key::W))
            position = position + f * step;
        if (sf::Keyboard::isKeyPressed(Key::S))
            position = position - f * step;

        // Влево/вправо (опционально по заданию)
        if (sf::Keyboard::isKeyPressed(Key::A))
            position = position - r * step;
        if (sf::Keyboard::isKeyPressed(Key::D))
            position = position + r * step;

        // Вверх/вниз вдоль мировой оси Y
        if (sf::Keyboard::isKeyPressed(Key::Space))
            position.y += step;
        if (sf::Keyboard::isKeyPressed(Key::LShift) ||
            sf::Keyboard::isKeyPressed(Key::RShift))
            position.y -= step;

        // Поворот: горизонтально (yaw) и вертикально (pitch)
        if (sf::Keyboard::isKeyPressed(Key::Left))
            yaw -= turn;
        if (sf::Keyboard::isKeyPressed(Key::Right))
            yaw += turn;
        if (sf::Keyboard::isKeyPressed(Key::Up))
            pitch += turn;
        if (sf::Keyboard::isKeyPressed(Key::Down))
            pitch -= turn;

        pitch = std::clamp(pitch, -89.0f, 89.0f);
    }
};
