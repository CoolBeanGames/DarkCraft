#include "render.hpp"
#include "lighting.hpp"

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <gl/GL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <utility>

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

constexpr int grassSide = int(Material::count);
void createTexture(unsigned texture, int material) {
    constexpr int size = 32;
    std::array<unsigned char, size * size * 3> pixels{};
    std::uint32_t noise = 91u + unsigned(material);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            noise = noise * 1664525u + 1013904223u;
            const float grain = float(noise >> 24) / 255.f;
            float tone = .68f + grain * .42f;
            auto color = tint(material == grassSide ? Material::soil : Material(material));
            if (material == grassSide && y >= 25 + (x * 17 % 5))
                color = tint(Material::grass);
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
            } else if (material == int(Material::stone) || material == int(Material::coalOre) ||
                       material == int(Material::cobblestone) || material == int(Material::gravel)) {
                const int size = material == int(Material::gravel) ? 5 : 11;
                const int tile = (x + y / size * 4) / size + y / size * 11;
                tone *= .79f + float(tile * 29 % 19) * .023f;
                const bool seam = y % size == 0 || (x + y / size * 4) % size == 0;
                if (seam && material != int(Material::stone)) tone *= .65f;
                if (material == int(Material::coalOre) &&
                    ((x / 4 * 19 + y / 4 * 53 + x / 8 * y / 8) % 13 < 4) && grain > .12f)
                    tone *= .18f;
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
void rect(UiRect r) {
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2i(r.x, r.y);
    glTexCoord2f(1, 0); glVertex2i(r.x + r.width, r.y);
    glTexCoord2f(1, 1); glVertex2i(r.x + r.width, r.y + r.height);
    glTexCoord2f(0, 1); glVertex2i(r.x, r.y + r.height);
    glEnd();
}

void icon(Stack stack, UiRect r, const unsigned* textures) {
    if (!stack.count) return;
    if (stack.material() != Material::air) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, textures[int(stack.material())]);
        glColor3f(1, 1, 1);
        rect(r);
        glDisable(GL_TEXTURE_2D);
    } else if (stack.item == Item::coal) {
        const int u = std::max(1, r.width / 6);
        glColor3f(.26f, .25f, .23f);
        rect({r.x + u, r.y + u, 4 * u, 4 * u});
        glColor3f(.44f, .42f, .38f);
        rect({r.x + 2 * u, r.y + u, 2 * u, 2 * u});
        glColor3f(.13f, .12f, .11f);
        rect({r.x + 2 * u, r.y + 4 * u, 2 * u, u});
    } else if (stack.item == Item::pick) {
        const int u = std::max(1, r.width / 7);
        glColor3f(.54f, .33f, .17f);
        rect({r.x + 3 * u, r.y + 2 * u, u, 5 * u});
        glColor3f(.66f, .67f, .63f);
        rect({r.x, r.y + u, 7 * u, u});
        rect({r.x, r.y + 2 * u, u, 2 * u});
        rect({r.x + 6 * u, r.y + 2 * u, u, u});
    } else {
        glColor3f(.52f, .54f, .56f);
        rect({r.x + r.width / 4, r.y + r.height / 4, r.width / 2, r.height / 2});
    }
}

void slot(unsigned font, UiRect r, Stack stack, bool highlight, char key, const unsigned* textures) {
    if (highlight) glColor3f(.76f, .59f, .34f);
    else glColor3f(.29f, .26f, .22f);
    rect(r);
    glColor3f(.105f, .095f, .083f);
    rect({r.x + 2, r.y + 2, r.width - 4, r.height - 4});
    icon(stack, {r.x + 8, r.y + 6, r.width - 16, r.height - 16}, textures);
    glColor3f(.90f, .87f, .79f);
    if (key) {
        const char text[]{key, 0};
        print(font, r.x + 4, r.y + 15, text);
    }
    if (stack.count) {
        char count[16];
        std::snprintf(count, sizeof(count), "%u", stack.count);
        const int left = std::max(r.x + 3, r.x + r.width - 4 - int(std::strlen(count)) * 9);
        const int baseline = r.y + r.height - 4;
        glColor3f(.095f, .081f, .06f);
        rect({left - 2, baseline - 11, r.x + r.width - left - 1, 12});
        glColor3f(.97f, .92f, .81f);
        print(font, left, baseline, count);
    }
}

void drawInventory(unsigned font, int width, int height, const Inventory& inventory,
                   int mouseX, int mouseY, const unsigned* textures) {
    const InventoryLayout layout(width, height);
    const auto panel = layout.panel;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(.045f, .039f, .03f, .70f);
    rect({0, 0, width, height});
    glDisable(GL_BLEND);
    glColor3f(.35f, .28f, .19f);
    rect(panel);
    glColor3f(.074f, .065f, .054f);
    rect({panel.x + 2, panel.y + 2, panel.width - 4, panel.height - 4});
    glColor3f(.92f, .83f, .66f);
    print(font, panel.x + 24, panel.y + 30, "PLAYER INVENTORY");
    print(font, panel.x + panel.width - 104, panel.y + 30, "TAB CLOSE");
    const int hover = layout.at(mouseX, mouseY);
    for (int i = 0; i < Inventory::slots; ++i) {
        const bool key = i < Hotbar::slots;
        slot(font, layout.slots[i], inventory.at(i), i == hover || (key && i == inventory.hotbar.selected()),
             key ? char('0' + (i + 1) % Hotbar::slots) : 0, textures);
    }
    glColor3f(.76f, .69f, .56f);
    print(font, panel.x + 24, panel.y + 59, "EQUIPMENT");
    for (int i = 0; i < Inventory::equipment; ++i) {
        const auto box = layout.slots[Inventory::equipmentStart + i];
        const char* label = Inventory::equipmentLabels[i];
        if (layout.cell >= 55) print(font, box.x + std::max(0, (box.width - int(std::strlen(label)) * 9) / 2), box.y - 6, label);
        else print(font, box.x + 2, box.y - 6, i == 0 ? "Off" : i == 1 ? "Head" : i == 2 ? "Body" :
                   i == 3 ? "Legs" : i == 4 ? "Feet" : "Hands");
    }
    print(font, panel.x + 24, layout.slots[Hotbar::slots].y - 7, "INVENTORY");
    print(font, panel.x + 24, layout.slots[0].y - 7, "HOTBAR");
    const auto active = inventory.carried.count ? inventory.carried :
        hover >= 0 ? inventory.at(hover) : Stack{};
    if (active.count) {
        char text[96];
        const auto name = itemName(active.item);
        std::snprintf(text, sizeof(text), "%.*s  x%u", int(name.size()), name.data(), active.count);
        print(font, panel.x + 24, panel.y + panel.height - 16, text);
    } else if (panel.width >= 570) {
        const char* hint = panel.width >= 670
            ? "Drag stack   Right-click split   Right-drag places one   Drop outside"
            : "Drag stack   Right-click split   Click to place one";
        print(font, panel.x + 24, panel.y + panel.height - 16, hint);
    }
    if (inventory.carried.count)
        slot(font, {mouseX + 12, mouseY + 12, 42, 42}, inventory.carried, true, 0, textures);
}

void dropBox(float w, float h, float d, float x, float y, float z) {
    constexpr float shades[]{.7f,.9f,1.f,.50f,.85f,.60f};
    constexpr float uv[4][2]{{0,0},{0,1},{1,1},{1,0}};
    glBegin(GL_QUADS);
    for (int face = 0; face < 6; ++face) {
        const auto shade = shades[face];
        glColor3f(.81f * shade, .78f * shade, .72f * shade);
        for (int i = 0; i < 4; ++i) {
            const auto v = vertices[face][i];
            glTexCoord2fv(uv[i]);
            glVertex3f(x + w * (v[0] - .5f), y + h * (v[1] - .5f), z + d * (v[2] - .5f));
        }
    }
    glEnd();
}

void drawDrops(const DropField& drops, Vec3 eye, int referenceX, int referenceZ,
               float seconds, const unsigned* textures) {
    for (const auto& drop : drops.entries()) {
        const auto p = drop.position;
        const auto dx = p.x - eye.x, dy = p.y - eye.y, dz = p.z - eye.z;
        if (dx * dx + dy * dy + dz * dz > 21 * 21) continue;
        glPushMatrix();
        glTranslatef(float(p.x - referenceX), float(p.y + .28 + .08 * std::sin(seconds * 3)), float(p.z - referenceZ));
        glRotatef(seconds * 85, 0, 1, 0);
        glEnable(GL_TEXTURE_2D);
        const auto material = drop.stack.material();
        if (material != Material::air) {
            glBindTexture(GL_TEXTURE_2D, textures[int(material)]);
            dropBox(.26f, .26f, .26f, 0, 0, 0);
        } else if (drop.stack.item == Item::coal) {
            glBindTexture(GL_TEXTURE_2D, textures[int(Material::coalOre)]);
            dropBox(.21f, .15f, .17f, 0, 0, 0);
            dropBox(.10f, .10f, .11f, .04f, .06f, -.02f);
        } else if (drop.stack.item == Item::pick) {
            glRotatef(-24, 0, 0, 1);
            glBindTexture(GL_TEXTURE_2D, textures[int(Material::timber)]);
            dropBox(.06f, .36f, .055f, 0, -.04f, 0);
            glBindTexture(GL_TEXTURE_2D, textures[int(Material::slate)]);
            dropBox(.37f, .065f, .075f, 0, .11f, 0);
            dropBox(.055f, .095f, .075f, -.16f, .075f, 0);
        } else {
            glBindTexture(GL_TEXTURE_2D, textures[int(Material::ironstone)]);
            dropBox(.26f, .26f, .12f, 0, 0, 0);
        }
        glDisable(GL_TEXTURE_2D);
        glPopMatrix();
    }
}

}

SceneRenderer::~SceneRenderer() {
    release(mesh_);
    for (const auto& [key, mesh] : meshes_) release(mesh);
    if (textures_[0]) glDeleteTextures(int(Material::count) + 1, textures_);
}

void SceneRenderer::release(Mesh mesh) {
    if (mesh.terrain) glDeleteLists(mesh.terrain, 1);
    if (mesh.lit) glDeleteLists(mesh.lit, 1);
}

void SceneRenderer::initTextures() {
    if (textures_[0]) return;
    glGenTextures(int(Material::count) + 1, textures_);
    for (int material = 1; material <= int(Material::count); ++material)
        createTexture(textures_[material], material);
}

void SceneRenderer::rebuild(const World& world) {
    initTextures();
    if (world.outdoors()) return;
    compile(mesh_, world, world.exposedFaces(), world.lightsNear({}), 0, 0);
}

void SceneRenderer::update(const World& world, Vec3 eye, std::unordered_set<ChunkKey, ChunkHash> dirty) {
    if (!world.outdoors()) return;
    for (const auto key : dirty) {
        if (world.loaded(key)) pending_.insert(key);
        else {
            pending_.erase(key);
            const auto found = meshes_.find(key);
            if (found != meshes_.end()) {
                release(found->second);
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
        compile(mesh, world, world.exposedFaces(key), world.lightsNear(key), key.x * chunkSize, key.z * chunkSize);
    }
}

void SceneRenderer::compile(Mesh& mesh, const World& world, const std::vector<Face>& faces,
                            const std::vector<LightSource>& emitters, int originX, int originZ) const {
    struct LitFace {
        Face face;
        std::array<Color, 4> color;
        bool flip;
    };
    struct AmbientFace { Face face; std::array<float, 4> ao; };
    std::array<std::vector<AmbientFace>, grassSide + 1> groups;
    std::array<std::vector<LitFace>, grassSide + 1> highlights;
    const auto bounces = bakeBounces(world, emitters, DARKCRAFT_BOUNCES, originX, originZ);
    for (const Face face : faces) {
        const auto [cell, side, material] = face;
        const int texture = material == Material::grass && side != 2
            ? (side == 3 ? int(Material::soil) : grassSide) : int(material);
        const auto ao = voxelOcclusion(world, face);
        groups[texture].push_back({face, ao});
        if (emitters.empty()) continue;
        std::array<Color, 4> colors{};
        bool lit = block(material).emission > 0;
        if (lit) {
            colors.fill({1.f, 1.f, 1.f});
        } else {
            const auto n = neighbors[side];
            const Vec3 surface{cell.x + .5 + n.x * .501, cell.y + .5 + n.y * .501,
                               cell.z + .5 + n.z * .501};
            for (const auto& source : emitters) {
                const Vec3 delta{source.cell.x + .5 - surface.x, source.cell.y + .5 - surface.y,
                                 source.cell.z + .5 - surface.z};
                const auto& def = block(source.material);
                const double distance2 = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
                if (distance2 > (def.lightRange + 1) * (def.lightRange + 1) ||
                    delta.x * n.x + delta.y * n.y + delta.z * n.z <= 0) continue;
                const auto distance = std::sqrt(distance2);
                const auto occluder = world.trace(surface, delta * float(1 / distance), float(distance));
                if (!occluder || occluder->block != source.cell) continue;
                const auto tintColor = tint(source.material);
                for (int i = 0; i < 4; ++i) {
                    const auto& corner = vertices[side][i];
                    const float dx = float(cell.x + corner[0] - source.cell.x) - .5f;
                    const float dy = float(cell.y + corner[1] - source.cell.y) - .5f;
                    const float dz = float(cell.z + corner[2] - source.cell.z) - .5f;
                    const float strength = def.emission *
                        std::max(0.f, 1.f - std::sqrt(dx*dx + dy*dy + dz*dz) / def.lightRange);
                    lit |= strength > 0;
                    colors[i].r += tintColor.r * strength;
                    colors[i].g += tintColor.g * strength;
                    colors[i].b += tintColor.b * strength;
                }
            }
        }
        if (block(material).emission == 0) {
            const auto reflected = bounceAtFace(world, face, bounces);
            lit |= reflected[0] + reflected[1] + reflected[2] > .001f;
            for (int i = 0; i < 4; ++i) {
                colors[i].r = (colors[i].r + reflected[0]) * ao[i];
                colors[i].g = (colors[i].g + reflected[1]) * ao[i];
                colors[i].b = (colors[i].b + reflected[2]) * ao[i];
            }
        }
        if (lit) highlights[texture].push_back({face, colors, ao[0] + ao[2] > ao[1] + ao[3]});
    }

    auto emit = [&](Face face, const std::array<Color, 4>& colors, bool flip) {
        constexpr float shade[]{.73f, .61f, 1.f, .46f, .67f, .85f};
        constexpr float uv[4][2]{{0,0},{0,1},{1,1},{1,0}};
        const auto [cell, side, material] = face;
        const auto normal = neighbors[side];
        glNormal3f(float(normal.x), float(normal.y), float(normal.z));
        constexpr std::array<int, 6> regular{0, 1, 2, 0, 2, 3}, flipped{0, 1, 3, 1, 2, 3};
        for (int i : flip ? flipped : regular) {
            const auto& v = vertices[side][i];
            const auto color = colors[i];
            glColor3f(color.r * shade[side], color.g * shade[side], color.b * shade[side]);
            glTexCoord2fv(uv[i]);
            glVertex3i(cell.x + v[0] - originX, cell.y + v[1], cell.z + v[2] - originZ);
        }
    };

    if (!mesh.terrain) mesh.terrain = glGenLists(1);
    glNewList(mesh.terrain, GL_COMPILE);
    glEnable(GL_TEXTURE_2D);
    for (int key = 1; key <= grassSide; ++key) {
        if (groups[key].empty()) continue;
        glBindTexture(GL_TEXTURE_2D, textures_[key]);
        glBegin(GL_TRIANGLES);
        for (const auto& entry : groups[key]) {
            std::array<Color, 4> colors{};
            for (int i = 0; i < 4; ++i)
                colors[i] = {entry.ao[i], entry.ao[i], entry.ao[i]};
            emit(entry.face, colors, entry.ao[0] + entry.ao[2] > entry.ao[1] + entry.ao[3]);
        }
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
    glEndList();

    if (std::ranges::all_of(highlights, [](const auto& faces) { return faces.empty(); })) {
        if (mesh.lit) glDeleteLists(std::exchange(mesh.lit, 0), 1);
        return;
    }
    if (!mesh.lit) mesh.lit = glGenLists(1);
    glNewList(mesh.lit, GL_COMPILE);
    glEnable(GL_TEXTURE_2D);
    for (int key = 1; key <= grassSide; ++key) {
        if (highlights[key].empty()) continue;
        glBindTexture(GL_TEXTURE_2D, textures_[key]);
        glBegin(GL_TRIANGLES);
        for (const auto& face : highlights[key]) emit(face.face, face.color, face.flip);
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
    glEndList();
}

void SceneRenderer::drawMeshes(Vec3 eye, int referenceX, int referenceZ, bool lit) const {
    if (mesh_.terrain) {
        const auto list = lit ? mesh_.lit : mesh_.terrain;
        if (list) glCallList(list);
        return;
    }
    for (const auto& [key, mesh] : meshes_) {
        const auto list = lit ? mesh.lit : mesh.terrain;
        if (!list) continue;
        const int ox = key.x * chunkSize, oz = key.z * chunkSize;
        const double dx = eye.x - std::clamp(eye.x, double(ox), double(ox + chunkSize));
        const double dz = eye.z - std::clamp(eye.z, double(oz), double(oz + chunkSize));
        // Terrain still writes depth throughout the resident window to hide distant lights.
        if (dx * dx + dz * dz > 64 * 64) continue;
        glPushMatrix();
        glTranslatef(float(ox - referenceX), 0, float(oz - referenceZ));
        glCallList(list);
        glPopMatrix();
    }
}

void SceneRenderer::draw(Vec3 eye, float yaw, float pitch, int width, int height, unsigned font,
                         const char* overlay, const char* status, bool detailed, bool flashlight, const Inventory& inventory, float health,
                         const DropField& drops, float seconds, bool menuOpen, int mouseX, int mouseY) const {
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
        constexpr GLfloat beam[]{1.f, .85f, .56f, 1.f};
        glLightfv(GL_LIGHT0, GL_POSITION, origin);
        glLightfv(GL_LIGHT0, GL_SPOT_DIRECTION, direction);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, beam);
        glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, 31.f);
        glLightf(GL_LIGHT0, GL_SPOT_EXPONENT, 20.f);
        glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, .019f);
    }
    glRotatef(-pitch, 1, 0, 0);
    glRotatef(-yaw, 0, 1, 0);
    glScalef(-1, 1, -1);
    const auto key = chunkAt(int(std::floor(eye.x)), int(std::floor(eye.z)));
    const int referenceX = mesh_.terrain ? 0 : key.x * chunkSize;
    const int referenceZ = mesh_.terrain ? 0 : key.z * chunkSize;
    glTranslatef(float(referenceX - eye.x), float(-eye.y), float(referenceZ - eye.z));
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 4.f);
    glFogf(GL_FOG_END, 14.f);
    constexpr GLfloat ambient[]{.015f, .017f, .021f, 1.f};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, ambient);
    glColorMaterial(GL_FRONT, GL_AMBIENT);
    glEnable(GL_COLOR_MATERIAL);
    glEnable(GL_LIGHTING);
    drawMeshes(eye, referenceX, referenceZ, false);
    glDisable(GL_LIGHTING);
    glDisable(GL_COLOR_MATERIAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_EQUAL);
    glFogf(GL_FOG_START, 20.f);
    glFogf(GL_FOG_END, 42.f);
    drawMeshes(eye, referenceX, referenceZ, true);
    if (flashlight) {
        glFogf(GL_FOG_START, 4.f);
        glFogf(GL_FOG_END, 16.f);
        constexpr GLfloat dark[]{0, 0, 0, 1};
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, dark);
        glColorMaterial(GL_FRONT, GL_DIFFUSE);
        glEnable(GL_COLOR_MATERIAL);
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        drawMeshes(eye, referenceX, referenceZ, false);
        glDisable(GL_LIGHT0);
        glDisable(GL_LIGHTING);
        glDisable(GL_COLOR_MATERIAL);
    }
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glFogf(GL_FOG_START, 4.f);
    glFogf(GL_FOG_END, 14.f);
    drawDrops(drops, eye, referenceX, referenceZ, seconds, textures_);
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

    if (menuOpen) {
        drawInventory(font, width, height, inventory, mouseX, mouseY, textures_);
        return;
    }
    const auto& hotbar = inventory.hotbar;
    const int size = std::clamp(width / 15, 24, 55);
    const int start = (width - Hotbar::slots * size) / 2;
    const int topSlot = height - size - 24;
    for (int i = 0; i < Hotbar::slots; ++i)
        slot(font, {start + i * size, topSlot, size - 3, size - 3}, hotbar.stacks()[i],
             i == hotbar.selected(), char('0' + (i + 1) % Hotbar::slots), textures_);
    char label[96];
    const auto name = itemName(hotbar.selectedStack().item);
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
