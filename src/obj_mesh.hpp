#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

struct Vertex
{
    std::array<float, 3> position; // Положение вершины в координатах модели.
    std::array<float, 2> uv;       // Координаты точки на текстуре.
    std::array<float, 3> normal;   // Направление нормали из OBJ.
};

struct ObjMesh
{
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices; // Каждая тройка индексов образует треугольник.
};

// Читает OBJ и собирает вершины и индексы для передачи в OpenGL.
ObjMesh loadObj(const std::filesystem::path& path);
