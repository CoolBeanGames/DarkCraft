#include "render.hpp"

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <gl/GL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdio>

namespace darkcraft {
namespace {
struct Color { float r, g, b; };
Color tint(Material material) {
    const auto [r, g, b] = block(material).tint;
    return {r, g, b};
}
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
            auto color = tint(Material(material));
            if (material <= int(Material::ironstone)) {
                const bool joint = y % 16 == 0 || (x + (y >= 16 ? 8 : 0)) % 16 == 0;
                tone *= joint ? .37f : 1.f + .13f * std::sin(float(x + y) * .43f);
            } else if (material == int(Material::books)) {
                const int spine = x / 5;
                color = { .24f + (spine % 3) * .10f, .17f + (spine % 2) * .08f, .12f + (spine % 4) * .04f };
                if (y < 5 || y > 28) color = tint(Material::timber);
                else if (x % 5 == 0) tone *= .4f;
                else if (y == 8 || y == 24) tone *= 1.45f;
            } else if (material == int(Material::timber)) {
                tone *= .77f + .23f * std::cos(float(x) * 2.1f);
            } else if (material == int(Material::growth)) {
                if (grain < .82f) tone *= .28f;
            } else if (material == int(Material::ember)) {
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

SceneRenderer::~SceneRenderer() {
    if (mesh_) glDeleteLists(mesh_, 1);
    for (const auto& [key, mesh] : meshes_) glDeleteLists(mesh, 1);
    if (textures_[0]) glDeleteTextures(int(Material::count), textures_);
}

void SceneRenderer::initTextures() {
    if (textures_[0]) return;
    glGenTextures(int(Material::count), textures_);
    for (int material = 1; material < int(Material::count); ++material)
        createTexture(textures_[material], material);
}

void SceneRenderer::rebuild(const World& world) {
    initTextures();
    if (world.outdoors()) return;
    if (!mesh_) mesh_ = glGenLists(1);
    compile(mesh_, world.exposedFaces(), world.lightsNear({}), 0, 0);
}

void SceneRenderer::update(const World& world, Vec3 eye, std::unordered_set<ChunkKey, ChunkHash> dirty) {
    if (!world.outdoors()) return;
    for (const auto key : dirty) {
        if (world.loaded(key)) pending_.insert(key);
        else {
            pending_.erase(key);
            const auto found = meshes_.find(key);
            if (found != meshes_.end()) {
                glDeleteLists(found->second, 1);
                meshes_.erase(found);
            }
        }
    }

    const auto player = chunkAt(int(std::floor(eye.x)), int(std::floor(eye.z)));
    for (int budget = 0; budget < 2 && !pending_.empty(); ++budget) {
        auto distance = [player](ChunkKey key) {
            const int dx = key.x - player.x, dz = key.z - player.z;
            return dx * dx + dz * dz;
        };
        const auto next = std::min_element(pending_.begin(), pending_.end(),
            [&](ChunkKey a, ChunkKey b) { return distance(a) < distance(b); });
        const auto key = *next;
        pending_.erase(next);
        auto& mesh = meshes_[key];
        if (!mesh) mesh = glGenLists(1);
        compile(mesh, world.exposedFaces(key), world.lightsNear(key), key.x * chunkSize, key.z * chunkSize);
    }
}

void SceneRenderer::compile(unsigned mesh, const std::vector<Face>& faces,
                            const std::vector<LightSource>& emitters, int originX, int originZ) const {
    glNewList(mesh, GL_COMPILE);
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
                const Cell p{cell.x + corner[0], cell.y + corner[1], cell.z + corner[2]};
                Color light{.015f, .017f, .021f};
                for (const auto& source : emitters) {
                    const float dx = float(p.x - source.cell.x) - .5f;
                    const float dy = float(p.y - source.cell.y) - .5f;
                    const float dz = float(p.z - source.cell.z) - .5f;
                    const auto& def = block(source.material);
                    const float falloff = def.emission *
                        std::max(0.f, 1.f - std::sqrt(dx*dx + dy*dy + dz*dz) / def.lightRange);
                    const auto color = tint(source.material);
                    light.r += color.r * falloff;
                    light.g += color.g * falloff;
                    light.b += color.b * falloff;
                }
                if (block(faceMaterial).emission > 0) light = {1.f, 1.f, 1.f};
                glColor3f(light.r * shade[side], light.g * shade[side], light.b * shade[side]);
                glTexCoord2fv(uv[i]);
                glVertex3i(p.x - originX, p.y, p.z - originZ);
            }
        }
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
    glEndList();
}

void SceneRenderer::drawMeshes(Vec3 eye, int referenceX, int referenceZ) const {
    if (mesh_) {
        glCallList(mesh_);
        return;
    }
    for (const auto& [key, mesh] : meshes_) {
        const int ox = key.x * chunkSize, oz = key.z * chunkSize;
        const double dx = eye.x - std::clamp(eye.x, double(ox), double(ox + chunkSize));
        const double dz = eye.z - std::clamp(eye.z, double(oz), double(oz + chunkSize));
        // The widest supported fog view can see horizontally beyond camera depth.
        if (dx * dx + dz * dz > 46 * 46) continue;
        glPushMatrix();
        glTranslatef(float(ox - referenceX), 0, float(oz - referenceZ));
        glCallList(mesh);
        glPopMatrix();
    }
}

void SceneRenderer::draw(Vec3 eye, float yaw, float pitch, int width, int height, unsigned font,
                         const char* overlay, const char* status, bool detailed, bool flashlight, const Hotbar& hotbar, float health) const {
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
    const auto key = chunkAt(int(std::floor(eye.x)), int(std::floor(eye.z)));
    const int referenceX = mesh_ ? 0 : key.x * chunkSize;
    const int referenceZ = mesh_ ? 0 : key.z * chunkSize;
    glTranslatef(float(referenceX - eye.x), float(-eye.y), float(referenceZ - eye.z));
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 4.f);
    glFogf(GL_FOG_END, 14.f);
    drawMeshes(eye, referenceX, referenceZ);
    if (flashlight) {
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_EQUAL);
        drawMeshes(eye, referenceX, referenceZ);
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

    const int size = std::clamp(width / 15, 24, 55);
    const int start = (width - Hotbar::slots * size) / 2;
    const int topSlot = height - size - 24;
    auto rect = [](int x, int y, int w, int h) {
        glBegin(GL_QUADS);
        glTexCoord2f(0, 0); glVertex2i(x, y);
        glTexCoord2f(1, 0); glVertex2i(x + w, y);
        glTexCoord2f(1, 1); glVertex2i(x + w, y + h);
        glTexCoord2f(0, 1); glVertex2i(x, y + h);
        glEnd();
    };
    for (int i = 0; i < Hotbar::slots; ++i) {
        const int x = start + i * size;
        if (i == hotbar.selected()) glColor3f(.82f, .67f, .43f);
        else glColor3f(.30f, .29f, .27f);
        rect(x, topSlot, size - 3, size - 3);
        glColor3f(.10f, .10f, .09f);
        rect(x + 2, topSlot + 2, size - 7, size - 7);
        const auto& stack = hotbar.stacks()[i];
        if (stack.count) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, textures_[int(stack.material)]);
            glColor3f(1, 1, 1);
            rect(x + 9, topSlot + 6, size - 21, size - 21);
            glDisable(GL_TEXTURE_2D);
        }
        glColor3f(.90f, .87f, .79f);
        char key[]{char('0' + (i + 1) % Hotbar::slots), 0};
        print(font, x + 4, topSlot + 15, key);
        if (stack.count) {
            char count[16];
            std::snprintf(count, sizeof(count), "%u", stack.count);
            print(font, x + std::max(4, size - 6 - 9 * int(std::strlen(count))), topSlot + size - 8, count);
        }
    }
    char label[96];
    const auto name = block(hotbar.selectedStack().material).name;
    std::snprintf(label, sizeof(label), "HP %.0f    %.*s", health, int(name.size()), name.data());
    glColor3f(.9f, .87f, .79f);
    print(font, start, topSlot - 8, label);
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
