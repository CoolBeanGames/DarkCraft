#include "render.hpp"

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <gl/GL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace darkcraft {
namespace {
struct Color { float r, g, b; };
constexpr Color colors[]{
    {}, {.42f,.42f,.45f}, {.69f,.60f,.46f}, {.46f,.27f,.23f},
    {.36f,.24f,.14f}, {.40f,.28f,.20f}, {.16f,.49f,.57f}, {1.f,.63f,.24f}
};
constexpr int vertices[6][4][3]{
    {{1,0,0},{1,1,0},{1,1,1},{1,0,1}},
    {{0,0,1},{0,1,1},{0,1,0},{0,0,0}},
    {{0,1,0},{0,1,1},{1,1,1},{1,1,0}},
    {{0,0,1},{0,0,0},{1,0,0},{1,0,1}},
    {{1,0,1},{1,1,1},{0,1,1},{0,0,1}},
    {{0,0,0},{0,1,0},{1,1,0},{1,0,0}}
};

void createTexture(unsigned texture, int material) {
    constexpr int size = 32;
    std::array<unsigned char, size * size * 3> pixels{};
    std::uint32_t noise = 91u + unsigned(material);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            noise = noise * 1664525u + 1013904223u;
            const float grain = float(noise >> 24) / 255.f;
            float tone = .68f + grain * .42f;
            auto color = colors[material];
            if (material <= int(Material::ironstone)) {
                const bool joint = y % 16 == 0 || (x + (y >= 16 ? 8 : 0)) % 16 == 0;
                tone *= joint ? .37f : 1.f + .13f * std::sin(float(x + y) * .43f);
            } else if (material == int(Material::books)) {
                const int spine = x / 5;
                color = { .24f + (spine % 3) * .10f, .17f + (spine % 2) * .08f, .12f + (spine % 4) * .04f };
                if (y < 5 || y > 28) color = colors[int(Material::timber)];
                else if (x % 5 == 0) tone *= .4f;
                else if (y == 8 || y == 24) tone *= 1.45f;
            } else if (material == int(Material::timber)) {
                tone *= .77f + .23f * std::cos(float(x) * 2.1f);
            } else if (material == int(Material::growth)) {
                if (grain < .82f) tone *= .28f;
            } else {
                tone = 1.f - .45f * grain;
            }

            const int offset = (y * size + x) * 3;
            pixels[offset] = static_cast<unsigned char>(std::clamp(color.r * tone, 0.f, 1.f) * 255);
            pixels[offset + 1] = static_cast<unsigned char>(std::clamp(color.g * tone, 0.f, 1.f) * 255);
            pixels[offset + 2] = static_cast<unsigned char>(std::clamp(color.b * tone, 0.f, 1.f) * 255);
        }
    }
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, size, size, 0, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
}

void print(unsigned font, int x, int y, const char* text) {
    glRasterPos2i(x, y);
    glListBase(font);
    glCallLists(GLsizei(std::strlen(text)), GL_UNSIGNED_BYTE, text);
}
}

void SceneRenderer::rebuild(const World& world) {
    if (!mesh_) {
        mesh_ = glGenLists(1);
        glGenTextures(int(Material::count), textures_);
        for (int material = 1; material < int(Material::count); ++material)
            createTexture(textures_[material], material);
    }
    auto faces = world.exposedFaces();
    std::vector<Face> emitters;
    for (const auto& face : faces)
        if (face.side == 2 && face.material >= Material::growth) emitters.push_back(face);

    glNewList(mesh_, GL_COMPILE);
    glEnable(GL_TEXTURE_2D);
    for (int material = 1; material < int(Material::count); ++material) {
        glBindTexture(GL_TEXTURE_2D, textures_[material]);
        glBegin(GL_QUADS);
        for (auto [cell, side, faceMaterial] : faces) {
            if (int(faceMaterial) != material) continue;
            constexpr float shade[]{.73f, .61f, 1.f, .46f, .67f, .85f};
            constexpr float uv[4][2]{{0,0},{0,1},{1,1},{1,0}};
            for (int i = 0; i < 4; ++i) {
                const auto& corner = vertices[side][i];
                const auto normal = neighbors[side];
                glNormal3f(float(normal.x), float(normal.y), float(normal.z));
                const Vec3 p{float(cell.x + corner[0]), float(cell.y + corner[1]), float(cell.z + corner[2])};
                const float lightNearEntry = std::clamp(1.f - p.z / 20.f, 0.f, 1.f);
                Color light{.015f + lightNearEntry * .46f, .017f + lightNearEntry * .4f,
                            .021f + lightNearEntry * .35f};
                for (const auto& source : emitters) {
                    const float dx = p.x - source.cell.x - .5f;
                    const float dy = p.y - source.cell.y - .5f;
                    const float dz = p.z - source.cell.z - .5f;
                    const float falloff = std::max(0.f, 1.f - std::sqrt(dx*dx + dy*dy + dz*dz) / 7.f);
                    const auto tint = colors[int(source.material)];
                    light.r += tint.r * falloff;
                    light.g += tint.g * falloff;
                    light.b += tint.b * falloff;
                }
                if (faceMaterial >= Material::growth) light = {1.f, 1.f, 1.f};
                glColor3f(light.r * shade[side], light.g * shade[side], light.b * shade[side]);
                glTexCoord2fv(uv[i]);
                glVertex3f(p.x, p.y, p.z);
            }
        }
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
    glEndList();
}

void SceneRenderer::draw(Vec3 eye, float yaw, float pitch, int width, int height, unsigned font,
                         const char* overlay, const char* status, bool detailed, bool flashlight) const {
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    const double top = .06;
    const double right = top * width / height;
    glFrustum(-right, right, -top, top, .08, 64);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    if (flashlight) {
        constexpr GLfloat origin[]{0, 0, 0, 1};
        constexpr GLfloat direction[]{0, 0, -1};
        constexpr GLfloat beam[]{1.f, .92f, .75f, 1.f};
        constexpr GLfloat dark[]{0, 0, 0, 1};
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, dark);
        glLightfv(GL_LIGHT0, GL_POSITION, origin);
        glLightfv(GL_LIGHT0, GL_SPOT_DIRECTION, direction);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, beam);
        glMaterialfv(GL_FRONT, GL_AMBIENT, dark);
        glMaterialfv(GL_FRONT, GL_DIFFUSE, beam);
        glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, 31.f);
        glLightf(GL_LIGHT0, GL_SPOT_EXPONENT, 20.f);
        glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, .022f);
    }
    glRotatef(-pitch, 1, 0, 0);
    glRotatef(-yaw, 0, 1, 0);
    glScalef(-1, 1, -1);
    glTranslatef(-eye.x, -eye.y, -eye.z);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 4.f);
    glFogf(GL_FOG_END, 14.f);
    glCallList(mesh_);
    if (flashlight) {
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_EQUAL);
        glCallList(mesh_);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_LIGHT0);
        glDisable(GL_LIGHTING);
    }
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, width, height, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glColor3f(.83f, .81f, .72f);
    glBegin(GL_LINES);
    glVertex2i(width / 2 - 5, height / 2);
    glVertex2i(width / 2 + 6, height / 2);
    glVertex2i(width / 2, height / 2 - 5);
    glVertex2i(width / 2, height / 2 + 6);
    glEnd();
    print(font, 18, 30, overlay);
    if (detailed) print(font, 18, 51, status);
}

bool saveFrame(const std::filesystem::path& path, int width, int height) {
    std::vector<unsigned char> pixels(std::size_t(width) * height * 4);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, width, height, 0x80E1 /* GL_BGRA */, GL_UNSIGNED_BYTE, pixels.data());
    if (glGetError() != GL_NO_ERROR) return false;
    const auto stride = std::size_t(width) * 4;
    for (int y = 0; y < height / 2; ++y) {
        auto row = pixels.begin() + y * stride;
        std::swap_ranges(row, row + stride, pixels.begin() + (height - 1 - y) * stride);
    }
    std::filesystem::create_directories(path.parent_path());
    Gdiplus::Bitmap image(width, height, int(stride), PixelFormat32bppRGB, pixels.data());
    constexpr CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    return image.Save(path.c_str(), &png, nullptr) == Gdiplus::Ok;
}
}
