#include "textured_model.hpp"

#include <SFML/Window.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#endif

namespace
{
constexpr char vertexSource[] = R"glsl(
#version 330 core
layout (location = 0) in vec3 position;
layout (location = 1) in vec2 uv;
layout (location = 2) in vec3 normal;
uniform vec3 uOffset;
uniform float uScale;
uniform float uAspect;
out vec2 textureUv;
out vec3 worldPosition;
out vec3 worldNormal;

const vec3 cameraPosition = vec3(6.0, 5.3, 9.0);
const vec3 cameraTarget = vec3(0.0, 0.15, 0.0);

// Проецирует вершину на экран и передаёт её мировые координаты, нормаль и UV дальше.
void main()
{
    worldPosition = position * uScale + uOffset;
    // Перенос и равномерное масштабирование сохраняют направление нормали.
    worldNormal = normal;
    textureUv = uv;

    // Базис неподвижной камеры и перспективная проекция.
    vec3 forward = normalize(cameraTarget - cameraPosition);
    vec3 right = normalize(cross(forward, vec3(0.0, 1.0, 0.0)));
    vec3 up = cross(right, forward);
    vec3 relative = worldPosition - cameraPosition;
    vec2 screen = vec2(dot(right, relative), dot(up, relative));
    float depth = dot(forward, relative);
    // Сохраняем пропорции объектов при изменении размеров окна.
    vec2 scale = vec2(min(1.0, 1.0 / uAspect), min(1.0, uAspect));
    float near = 0.1;
    float far = 60.0;
    float clipZ = ((far + near) * depth - 2.0 * far * near) / (far - near);
    gl_Position = vec4(2.15 * scale * screen, clipZ, depth);
}
)glsl";

constexpr char fragmentSource[] = R"glsl(
#version 330 core
in vec2 textureUv;
uniform sampler2D uTexture;
out vec4 fragmentColor;

// Задаёт цвет фрагмента по интерполированным UV и текстуре модели.
void main()
{
    fragmentColor = texture(uTexture, textureUv);
}
)glsl";

// Компилирует оба шейдера и связывает их в одну программу OpenGL.
GLuint createProgram()
{
    const GLuint program = glCreateProgram();
    // Компилирует отдельный шейдер и прикрепляет его к программе.
    const auto attach = [program](GLenum type, const char* source)
    {
        const GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint compiled = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
        if (compiled != GL_TRUE)
        {
            char log[1024]{};
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << log << '\n';
        }
        glAttachShader(program, shader);
        glDeleteShader(shader);
    };
    attach(GL_VERTEX_SHADER, vertexSource);
    attach(GL_FRAGMENT_SHADER, fragmentSource);
    glLinkProgram(program);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE)
    {
        char log[1024]{};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        glDeleteProgram(program);
        throw std::runtime_error(std::string("Cannot link shaders: ") + log);
    }
    return program;
}

// Возвращает путь к папке assets рядом с исполняемым файлом.
std::filesystem::path assetDirectory([[maybe_unused]] const char* program)
{
#ifdef _WIN32
    std::wstring filename(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, filename.data(), static_cast<DWORD>(filename.size()));
    if (length == 0 || length >= filename.size())
        throw std::runtime_error("Cannot find the executable directory");
    filename.resize(length);
    return std::filesystem::path(filename).parent_path() / "assets";
#else
    return std::filesystem::absolute(program).parent_path() / "assets";
#endif
}

#ifdef _WIN32
constexpr int loadButtonId = 1;
constexpr int toolbarHeight = 44;

// Отмечает нажатие кнопки «Загрузить OBJ» для обработки в основном цикле.
LRESULT CALLBACK handleLoadButton(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR, DWORD_PTR data)
{
    if (message == WM_COMMAND && LOWORD(wParam) == loadButtonId && HIWORD(wParam) == BN_CLICKED)
    {
        // Диалог открываем в основном цикле, где активен контекст OpenGL.
        *reinterpret_cast<bool*>(data) = true;
        return 0;
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

// Открывает диалог выбора файла и возвращает пустой путь при отмене.
std::filesystem::path chooseFile(HWND owner, const wchar_t* title, const wchar_t* filter)
{
    // Широкие строки позволяют выбирать файлы с кириллицей в пути.
    std::wstring filename(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrTitle = title;
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = filename.data();
    dialog.nMaxFile = static_cast<DWORD>(filename.size());
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&dialog))
        return filename.c_str();
    if (CommDlgExtendedError() != 0)
        throw std::runtime_error("Cannot open the file dialog");
    return {};
}

// Загружает выбранный OBJ с текстурой и подгоняет размер модели для сцены.
std::unique_ptr<TexturedModel> chooseModel(HWND owner)
{
    const auto obj = chooseFile(owner, L"Выберите модель OBJ", L"Модели OBJ (*.obj)\0*.obj\0");
    if (obj.empty())
        return {};
    auto mesh = loadObj(obj);

    // Сначала ищем изображение с именем модели, затем предлагаем выбрать его вручную.
    std::filesystem::path texture;
    for (const auto* extension : {L".png", L".jpg", L".jpeg"})
    {
        auto candidate = obj;
        candidate.replace_extension(extension);
        if (std::filesystem::is_regular_file(candidate))
        {
            texture = std::move(candidate);
            break;
        }
    }
    if (texture.empty())
        texture = chooseFile(owner, L"Выберите текстуру модели",
                             L"Текстуры (*.png; *.jpg; *.jpeg)\0*.png;*.jpg;*.jpeg\0");
    if (texture.empty())
        return {};

    // Ставим основание модели на землю и приводим наибольший размер к единице.
    auto low = mesh.vertices.front().position;
    auto high = low;
    for (const auto& vertex : mesh.vertices)
        for (std::size_t axis = 0; axis < low.size(); ++axis)
        {
            low[axis] = std::min(low[axis], vertex.position[axis]);
            high[axis] = std::max(high[axis], vertex.position[axis]);
        }
    const double width = static_cast<double>(high[0]) - low[0];
    const double height = static_cast<double>(high[1]) - low[1];
    const double depth = static_cast<double>(high[2]) - low[2];
    const double span = std::max({width, height, depth});
    if (span == 0.0)
        throw std::runtime_error("Model dimensions are zero");
    const std::array<double, 3> origin = {low[0] + width / 2, low[1], low[2] + depth / 2};
    for (auto& vertex : mesh.vertices)
        for (std::size_t axis = 0; axis < origin.size(); ++axis)
            vertex.position[axis] = static_cast<float>((vertex.position[axis] - origin[axis]) / span);
    return std::make_unique<TexturedModel>(mesh, texture);
}
#else
constexpr int toolbarHeight = 0;
#endif

// Рисует сцену, обрабатывает события окна и добавляет выбранные пользователем модели.
void showScene(sf::Window& window, const std::filesystem::path& assets)
{
    struct SceneObject
    {
        std::array<float, 3> offset;
        TexturedModel model;
    };
    // Загружает встроенный объект по имени и задаёт его положение в сцене.
    const auto load = [&](const std::string& name, std::array<float, 3> offset) -> SceneObject
    {
        return {offset, {loadObj(assets / (name + ".obj")), assets / (name + ".png")}};
    };
    // Координаты здесь задают положение каждого предмета на площадке.
    const SceneObject scene[] = {
        load("ground", {0.f, 0.f, 0.f}),
        load("tent", {-1.65f, 0.f, -0.65f}),
        load("pine", {2.35f, 0.f, -1.65f}),
        load("crate", {1.10f, 0.f, 0.45f}),
        load("rock", {2.55f, 0.f, 1.70f}),
        load("log", {-3.06f, 0.f, 1.95f}),
    };

    const GLuint program = createProgram();
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "uTexture"), 0);
    const GLint offset = glGetUniformLocation(program, "uOffset");
    const GLint scale = glGetUniformLocation(program, "uScale");
    const GLint aspect = glGetUniformLocation(program, "uAspect");
    // Буфер глубины оставляет видимыми ближайшие поверхности.
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glClearColor(0.13f, 0.18f, 0.21f, 1.f);
    window.setFramerateLimit(60);

#ifdef _WIN32
    const HWND owner = window.getNativeHandle();
    // Исключаем область кнопки из области рисования родительского окна.
    SetWindowLongPtrW(owner, GWL_STYLE, GetWindowLongPtrW(owner, GWL_STYLE) | WS_CLIPCHILDREN);
    const HWND button = CreateWindowW(L"BUTTON", L"Загрузить OBJ", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      12, 8, 148, 28, owner, reinterpret_cast<HMENU>(INT_PTR{loadButtonId}),
                                      GetModuleHandleW(nullptr), nullptr);
    bool loadRequested = false;
    if (!button || !SetWindowSubclass(owner, handleLoadButton, loadButtonId,
                                     reinterpret_cast<DWORD_PTR>(&loadRequested)))
        throw std::runtime_error("Cannot create the load button");
    SendMessageW(button, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    std::vector<std::unique_ptr<TexturedModel>> imported;
#endif

    bool running = true;
    while (running)
    {
        while (const auto event = window.pollEvent())
        {
            const auto* key = event->getIf<sf::Event::KeyPressed>();
            if (event->is<sf::Event::Closed>() || (key && key->scancode == sf::Keyboard::Scancode::Escape))
                running = false;
        }
        if (!running)
            break;

#ifdef _WIN32
        if (std::exchange(loadRequested, false))
        {
            try
            {
                // Модель попадает в сцену только после успешной загрузки текстуры.
                if (auto model = chooseModel(owner))
                    imported.push_back(std::move(model));
            }
            catch (const std::exception& error)
            {
                const std::string details = error.what();
                const auto message = sf::String::fromUtf8(details.begin(), details.end()).toWideString();
                MessageBoxW(owner, message.c_str(), L"Ошибка загрузки OBJ", MB_OK | MB_ICONERROR);
            }
            SetFocus(owner);
        }
#endif

        const auto size = window.getSize();
        const auto viewportHeight = static_cast<GLsizei>(size.y) - toolbarHeight;
        if (size.x == 0 || viewportHeight <= 0)
            continue;
        glViewport(0, 0, static_cast<GLsizei>(size.x), viewportHeight);
        glUniform1f(aspect, static_cast<float>(size.x) / static_cast<float>(viewportHeight));
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glUniform1f(scale, 1.f);
        for (const auto& object : scene)
        {
            glUniform3fv(offset, 1, object.offset.data());
            object.model.draw();
        }
#ifdef _WIN32
        if (!imported.empty())
        {
            // Размещаем добавленные модели вдоль переднего края площадки, сохраняя зазоры.
            const float count = static_cast<float>(imported.size());
            const float spacing = std::min(1.f, 7.2f / count);
            glUniform1f(scale, 0.78f * spacing);
            for (std::size_t i = 0; i < imported.size(); ++i)
            {
                const float x = (static_cast<float>(i) - (count - 1.f) / 2.f) * spacing;
                glUniform3f(offset, x, 0.f, 2.7f);
                imported[i]->draw();
            }
        }
#endif
        window.display();
    }
#ifdef _WIN32
    RemoveWindowSubclass(owner, handleLoadButton, loadButtonId);
#endif
    glUseProgram(0);
    glDeleteProgram(program);
}
}

// Создаёт окно с контекстом OpenGL и запускает отрисовку сцены.
int main(int, char* argv[])
try
{
    // SFML создаёт окно, буфер глубины и контекст OpenGL 3.3 Core.
    sf::ContextSettings settings;
    settings.depthBits = 24;
    settings.antiAliasingLevel = 4;
    settings.majorVersion = 3;
    settings.minorVersion = 3;
    settings.attributeFlags = sf::ContextSettings::Core;
    sf::Window window(sf::VideoMode({1000, 750}), "Lab 14 | Campsite | Esc",
                      sf::Style::Default, sf::State::Windowed, settings);
    if (!window.isOpen() || !window.setActive())
        throw std::runtime_error("Cannot activate the OpenGL window");

    // GLEW загружает функции OpenGL после активации контекста окна.
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK || !GLEW_VERSION_3_3 || window.getSettings().depthBits == 0)
        throw std::runtime_error("OpenGL 3.3 and a depth buffer are required");

    showScene(window, assetDirectory(argv[0]));
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
