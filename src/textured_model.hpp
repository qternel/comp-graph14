#pragma once

#include <GL/glew.h>

#include <filesystem>

#include "obj_mesh.hpp"

// Хранит ресурсы одной модели в OpenGL. Вызывать draw() можно для каждого экземпляра.
class TexturedModel
{
public:
    // Создаёт модель в OpenGL из геометрии и файла текстуры.
    TexturedModel(const ObjMesh& mesh, const std::filesystem::path& texturePath);

    // Удаляет ресурсы модели из OpenGL.
    ~TexturedModel();

    // Запрещает создание копии, чтобы ресурсы OpenGL принадлежали одной модели.
    TexturedModel(const TexturedModel&) = delete;

    // Запрещает копирующее присваивание, чтобы модели не делили ресурсы OpenGL.
    TexturedModel& operator=(const TexturedModel&) = delete;

    // Рисует модель с её текстурой через активную программу OpenGL.
    void draw() const;

private:
    GLuint vao_ = 0;          // Описание атрибутов и привязка индексного буфера.
    GLuint vertexBuffer_ = 0; // Позиции, UV и нормали.
    GLuint indexBuffer_ = 0;  // Индексы треугольников.
    GLuint texture_ = 0;
    GLsizei indexCount_ = 0;
};
