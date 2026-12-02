#pragma once

#include "world.hpp"
#include "drops.hpp"
#include "options.hpp"
#include "livestock.hpp"

#include <filesystem>

namespace darkcraft {
class SceneRenderer {
public:
    ~SceneRenderer();
    void exportContent(const std::filesystem::path& folder) ;
    void setLighting(const World& world, int mode);
    void rebuild(const World& world);
    void update(const World& world, Vec3 eye, std::unordered_set<ChunkKey, ChunkHash> dirty);
    void draw(Vec3 eye, float yaw, float pitch, int width, int height, unsigned font,
              const char* overlay, const char* status, bool detailed, bool flashlight, const Inventory& inventory, float health,
              const DropField& drops, float seconds, bool menuOpen, int mouseX, int mouseY, const GraphicsOptions& graphics,
              PausePage pause, float daylight, bool testDay, const SidePanel& side, float swing, std::optional<Vec3> enemy, bool hitFlash, bool dead,
              const std::array<Animal,2>& livestock, float aim,
              std::optional<std::pair<Vec3,Vec3>> arrow, bool sleeping) const;
private:
    struct Mesh {
        unsigned terrain = 0, lit = 0, transparent = 0;
        std::vector<Face> plants;
    };
    Mesh mesh_;
    int lighting_ = 1;
    std::unordered_map<ChunkKey, Mesh, ChunkHash> meshes_;
    std::unordered_set<ChunkKey, ChunkHash> pending_;
    void initTextures();
    static void release(const Mesh& mesh);
    void compile(Mesh& mesh, const World& world, const std::vector<Face>& faces,
                 const std::vector<LightSource>& lights, int originX, int originZ) const;
    void drawMeshes(Vec3 eye, int referenceX, int referenceZ, int pass, int radius) const;
    unsigned textures_[int(Material::count) + 1]{};
};

bool saveFrame(const std::filesystem::path& path, int width, int height);
}
