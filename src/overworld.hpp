#pragma once

#include "terrain.hpp"

#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_set>

namespace darkcraft {
class Overworld {
public:
    static constexpr int windowSize = 8;
    static constexpr int horizontalLimit = 1 << 27;

    Overworld(std::filesystem::path root, std::uint32_t seed, Dimension dimension=Dimension::overworld);
    ~Overworld();
    std::optional<ChunkKey> tick(ChunkKey center, int size = windowSize);
    void flushOne();
    void flush();
    const TerrainColumn* column(ChunkKey key) const;
    TerrainColumn* column(ChunkKey key);
    std::size_t activeCount() const { return active_.size(); }
    std::uint32_t seed() const { return seed_; }
    void markDirty(ChunkKey key);
    void markBlockEdit(ChunkKey key, int localX, int localZ, bool affectsLight);
    std::unordered_set<ChunkKey, ChunkHash> takeMeshChanges();

private:
    std::filesystem::path root_;
    std::uint32_t seed_;
    Dimension dimension_;
    std::unordered_map<ChunkKey, TerrainColumn, ChunkHash> active_;
    std::unordered_set<ChunkKey, ChunkHash> dirty_, meshChanges_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stopping_ = false, busy_ = false;
    int lastSize_ = windowSize;
    bool leadX_ = true, leadZ_ = true;
    std::optional<ChunkKey> request_, lastCenter_;
    std::optional<std::pair<ChunkKey, TerrainColumn>> ready_;
    std::exception_ptr failure_;
    std::thread worker_;

    void run();
    TerrainColumn loadOrGenerate(ChunkKey key) const;
    void write(ChunkKey key, const TerrainColumn& column) const;
    std::filesystem::path pathFor(ChunkKey key) const;
    void invalidate(ChunkKey key, int radius = 1);
    bool hasNearbyLights(ChunkKey key) const;
};
}
