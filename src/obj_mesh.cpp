#include "obj_mesh.hpp"

#include <charconv>
#include <cmath>
#include <fstream>
#include <limits>
#include <locale>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{
// Преобразует положительный или отрицательный индекс OBJ в индекс массива.
std::size_t resolveIndex(std::string_view token, std::size_t count)
{
    if (token.empty())
        throw std::runtime_error("Face corner is missing an index");

    int index = 0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), index);
    if (error != std::errc{} || end != token.data() + token.size() || index == 0)
        throw std::runtime_error("Invalid OBJ index '" + std::string(token) + "'");

    // В OBJ индекс 1 указывает на первый элемент, а индекс -1 указывает на последний прочитанный.
    const auto offset = static_cast<std::int64_t>(count);
    const auto resolved = index > 0 ? index - 1 : offset + index;
    if (resolved < 0 || resolved >= offset)
        throw std::runtime_error("OBJ index out of range '" + std::string(token) + "'");
    return static_cast<std::size_t>(resolved);
}

// Угол грани ссылается на позицию, UV и нормаль по отдельным индексам.
using Corner = std::array<std::size_t, 3>;

// Разбирает запись v/vt/vn и возвращает индексы атрибутов угла грани.
Corner parseCorner(std::string_view token, std::size_t positionCount,
                   std::size_t uvCount, std::size_t normalCount)
{
    const auto firstSlash = token.find('/');
    const auto lastSlash = token.rfind('/');
    if (firstSlash == lastSlash)
        throw std::runtime_error("Expected a v/vt/vn face corner");
    return {resolveIndex(token.substr(0, firstSlash), positionCount),
            resolveIndex(token.substr(firstSlash + 1, lastSlash - firstSlash - 1), uvCount),
            resolveIndex(token.substr(lastSlash + 1), normalCount)};
}

// Считывает заданное число координат и проверяет, что все значения конечны.
template <std::size_t Size>
std::array<float, Size> readCoordinates(std::istringstream& line)
{
    std::array<float, Size> coordinates{};
    for (float& coordinate : coordinates)
    {
        if (!(line >> coordinate) || !std::isfinite(coordinate))
            throw std::runtime_error("Invalid OBJ coordinates");
    }
    return coordinates;
}
}

// Читает вершины, UV, нормали и грани из OBJ и собирает треугольники для OpenGL.
ObjMesh loadObj(const std::filesystem::path& path)
{
    std::ifstream input(path);
    if (!input)
        throw std::runtime_error("Cannot open OBJ file: " + path.u8string());

    ObjMesh mesh;
    std::vector<std::array<float, 3>> positions, normals;
    std::vector<std::array<float, 2>> uvs;
    // У одной позиции могут быть разные UV и нормали на соседних гранях.
    std::map<Corner, std::uint32_t> vertexIndices;
    std::vector<std::uint32_t> face;
    std::size_t lineNumber = 0;
    std::string line;
    while (std::getline(input, line))
    {
        ++lineNumber;
        if (const auto comment = line.find('#'); comment != std::string::npos)
            line.resize(comment);
        std::istringstream fields(line);
        // Координаты в OBJ используют точку независимо от языка системы.
        fields.imbue(std::locale::classic());
        std::string record;
        fields >> record;

        try
        {
            // Сначала собираем атрибуты из v, vt и vn, затем читаем ссылки на них из f.
            if (record == "v")
                positions.push_back(readCoordinates<3>(fields));
            else if (record == "vt")
                uvs.push_back(readCoordinates<2>(fields));
            else if (record == "vn")
                normals.push_back(readCoordinates<3>(fields));
            else if (record == "f")
            {
                face.clear();
                std::string token;
                while (fields >> token)
                {
                    const auto corner = parseCorner(token, positions.size(), uvs.size(), normals.size());
                    if (mesh.vertices.size() >= std::numeric_limits<std::uint32_t>::max())
                        throw std::runtime_error("Too many unique vertices");
                    const auto [vertex, inserted] = vertexIndices.try_emplace(
                        corner, static_cast<std::uint32_t>(mesh.vertices.size()));
                    // При повторной ссылке на ту же тройку используем готовую вершину.
                    if (inserted)
                        mesh.vertices.push_back({positions[corner[0]], uvs[corner[1]], normals[corner[2]]});
                    face.push_back(vertex->second);
                }

                if (face.size() < 3)
                    throw std::runtime_error("Face must have at least three corners");
                // Разбиваем выпуклую грань на треугольники с общей вершиной face[0].
                for (std::size_t i = 1; i + 1 < face.size(); ++i)
                    mesh.indices.insert(mesh.indices.end(), {face[0], face[i], face[i + 1]});
            }
        }
        catch (const std::runtime_error& error)
        {
            // Имя файла и номер строки помогают найти ошибочную запись в OBJ.
            throw std::runtime_error(path.u8string() + ":" + std::to_string(lineNumber) + ": " + error.what());
        }
    }

    if (input.bad())
        throw std::runtime_error("Cannot finish reading OBJ file: " + path.u8string());
    if (mesh.indices.empty())
        throw std::runtime_error("OBJ file contains no textured faces: " + path.u8string());
    return mesh;
}
