#include "overworld.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <utility>

namespace darkcraft {
namespace {
constexpr std::uint32_t format = 1;
constexpr std::array<char, 4> magic{'D', 'C', 'O', 'W'};
void put(std::ostream& out, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) out.put(char((value >> shift) & 255));
}
std::uint32_t read(std::istream& in) {
    std::uint32_t result = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const int byte = in.get();
        if (byte == std::char_traits<char>::eof()) throw std::runtime_error("Truncated chunk data");
        result |= std::uint32_t(byte) << shift;
    }
    return result;
}
bool wanted(ChunkKey key, ChunkKey first, int size) {
    return key.x >= first.x && key.x < first.x + size &&
           key.z >= first.z && key.z < first.z + size;
}
}

Overworld::Overworld(std::filesystem::path root, std::uint32_t seed,Dimension dimension)
    : root_(std::move(root)), seed_(seed), dimension_(dimension) {
    std::filesystem::create_directories(root_);
    worker_ = std::thread(&Overworld::run, this);
}

Overworld::~Overworld() {
    {
        const std::scoped_lock lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    worker_.join();
}

std::filesystem::path Overworld::pathFor(ChunkKey key) const {
    return root_ / (std::to_string(key.x) + "_" + std::to_string(key.z) + ".dchunk");
}

TerrainColumn Overworld::loadOrGenerate(ChunkKey key) const {
    const auto path = pathFor(key);
    if (!std::filesystem::exists(path)) {
        auto column = generateColumn(seed_, key,dimension_);
        for(int i=0;i<columnCells;++i)
            if(block(column.blocks[i]).emission>0 &&
               (dimension_==Dimension::overworld || column.blocks[i]!=Material::lavaSource ||
                 (i>=columnIndex(0,0,0) && i<columnIndex(0,1,0) && i%23==0)))
                column.lights.insert(i);
        write(key, column);
        return column;
    }

    try {
        std::ifstream in(path, std::ios::binary);
        std::array<char, 4> signature{};
        in.read(signature.data(), signature.size());
        if (signature != magic || read(in) != format || read(in) != seed_ ||
            read(in) != std::uint32_t(key.x) || read(in) != std::uint32_t(key.z))
            throw std::runtime_error("Unsupported chunk header");

        TerrainColumn result;
        in.read(reinterpret_cast<char*>(result.blocks.data()), columnCells);
        if (!in || std::ranges::any_of(result.blocks, [](Material id) { return id >= Material::count; }))
            throw std::runtime_error("Invalid block data");
        for (int i = 0; i < columnCells; ++i)
            if (block(result.blocks[i]).emission > 0 &&
                (dimension_==Dimension::overworld || result.blocks[i]!=Material::lavaSource || (i>=columnIndex(0,0,0) && i<columnIndex(0,1,0) && i%23==0)))
                result.lights.insert(i);
        const auto count = read(in);
        if (count > columnCells) throw std::runtime_error("Invalid block state count");
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto index = read(in);
            const float health = std::bit_cast<float>(read(in));
            const float stress = std::bit_cast<float>(read(in));
            if (index >= columnCells || result.blocks[index] == Material::air ||
                !std::isfinite(health) || health <= 0 || health > block(result.blocks[index]).maxHealth ||
                !std::isfinite(stress) || stress < 0 || !result.states.emplace(index, BlockState{health, stress}).second)
                throw std::runtime_error("Invalid local block state");
        }
        if (in.peek() != std::char_traits<char>::eof()) throw std::runtime_error("Unexpected trailing chunk data");
        return result;
    } catch (const std::exception& error) {
        throw std::runtime_error("Cannot load chunk " + path.filename().string() + ": " + error.what());
    }
}

void Overworld::write(ChunkKey key, const TerrainColumn& column) const {
    const auto path = pathFor(key);
    auto temporary = path;
    temporary += ".tmp";
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    out.write(magic.data(), magic.size());
    put(out, format);
    put(out, seed_);
    put(out, std::uint32_t(key.x));
    put(out, std::uint32_t(key.z));
    out.write(reinterpret_cast<const char*>(column.blocks.data()), columnCells);
    put(out, std::uint32_t(column.states.size()));
    for (const auto& [index, state] : column.states) {
        put(out, std::uint32_t(index));
        put(out, std::bit_cast<std::uint32_t>(state.health));
        put(out, std::bit_cast<std::uint32_t>(state.stress));
    }
    out.close();
    if (!out) throw std::runtime_error("Cannot write chunk " + path.filename().string());
    std::filesystem::rename(temporary, path);
}

void Overworld::run() {
    std::unique_lock lock(mutex_);
    while (true) {
        wake_.wait(lock, [this] { return stopping_ || request_.has_value(); });
        if (stopping_) return;
        const auto key = *request_;
        request_.reset();
        lock.unlock();
        try {
            auto loaded = loadOrGenerate(key);
            lock.lock();
            ready_.emplace(key, std::move(loaded));
        } catch (...) {
            if (!lock.owns_lock()) lock.lock();
            failure_ = std::current_exception();
        }
        busy_ = false;
    }
}

std::optional<ChunkKey> Overworld::tick(ChunkKey center, int size) {
    std::optional<std::pair<ChunkKey, TerrainColumn>> ready;
    {
        const std::scoped_lock lock(mutex_);
        if (failure_) std::rethrow_exception(failure_);
        ready.swap(ready_);
    }
    if (lastCenter_ == center && lastSize_ == size && active_.size() == std::size_t(size * size) && !ready) return std::nullopt;
    if (lastCenter_) {
        if (center.x != lastCenter_->x) leadX_ = center.x > lastCenter_->x;
        if (center.z != lastCenter_->z) leadZ_ = center.z > lastCenter_->z;
    }
    lastCenter_ = center;
    lastSize_ = size;
    const int half = size / 2;
    const ChunkKey first{center.x - half + int(leadX_), center.z - half + int(leadZ_)};
    std::optional<ChunkKey> activated;
    if (ready && wanted(ready->first, first, size)) {
        const auto key = ready->first;
        active_.emplace(key, std::move(ready->second));
        activated = key;
        invalidate(key, hasNearbyLights(key) ? lightChunkReach : 1);
    }
    for (auto it = active_.begin(); it != active_.end();) {
        const auto key = it->first;
        if (wanted(key, first, size)) {
            ++it;
            continue;
        }
        if (dirty_.contains(key)) write(key, it->second);
        dirty_.erase(key);
        const bool lit = hasNearbyLights(key);
        it = active_.erase(it);
        invalidate(key, lit ? lightChunkReach : 1);
    }

    std::optional<ChunkKey> next;
    int nearest = std::numeric_limits<int>::max();
    for (int z = first.z; z < first.z + size; ++z) {
        for (int x = first.x; x < first.x + size; ++x) {
            const int distance = (center.x - x) * (center.x - x) + (center.z - z) * (center.z - z);
            if (distance >= nearest || active_.contains({x, z})) continue;
            nearest = distance;
            next = ChunkKey{x, z};
        }
    }
    const std::scoped_lock lock(mutex_);
    if (next && !busy_ && !ready_ && !failure_) {
        request_ = next;
        busy_ = true;
        wake_.notify_one();
    }
    return activated;
}

void Overworld::invalidate(ChunkKey key, int radius) {
    for (int dz = -radius; dz <= radius; ++dz)
        for (int dx = -radius; dx <= radius; ++dx)
            meshChanges_.insert({key.x + dx, key.z + dz});
}

bool Overworld::hasNearbyLights(ChunkKey key) const {
    for (int dz = -lightChunkReach; dz <= lightChunkReach; ++dz)
        for (int dx = -lightChunkReach; dx <= lightChunkReach; ++dx) {
            const auto* nearby = column({key.x + dx, key.z + dz});
            if (nearby && !nearby->lights.empty()) return true;
        }
    return false;
}

void Overworld::markDirty(ChunkKey key) { dirty_.insert(key); }

void Overworld::markBlockEdit(ChunkKey key, int localX, int localZ, bool affectsLight) {
    markDirty(key);
    if (affectsLight || hasNearbyLights(key)) {
        invalidate(key, lightChunkReach);
        return;
    }
    meshChanges_.insert(key);
    if (localX == 0) meshChanges_.insert({key.x - 1, key.z});
    if (localX == chunkSize - 1) meshChanges_.insert({key.x + 1, key.z});
    if (localZ == 0) meshChanges_.insert({key.x, key.z - 1});
    if (localZ == chunkSize - 1) meshChanges_.insert({key.x, key.z + 1});
}

void Overworld::flushOne() {
    if (dirty_.empty()) return;
    const auto key = *dirty_.begin();
    write(key, active_.at(key));
    dirty_.erase(key);
}

void Overworld::flush() {
    while (!dirty_.empty()) flushOne();
}

const TerrainColumn* Overworld::column(ChunkKey key) const {
    const auto found = active_.find(key);
    return found == active_.end() ? nullptr : &found->second;
}
TerrainColumn* Overworld::column(ChunkKey key) {
    return const_cast<TerrainColumn*>(std::as_const(*this).column(key));
}
std::unordered_set<ChunkKey, ChunkHash> Overworld::takeMeshChanges() {
    return std::exchange(meshChanges_, {});
}
}
