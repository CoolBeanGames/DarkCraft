#include "terrain.hpp"

#include <algorithm>
#include <cmath>

namespace darkcraft {
namespace {
std::uint32_t hash(std::uint32_t seed, int x, int y, int z) {
    std::uint32_t h = seed ^ (std::uint32_t(x) * 0x9e3779b9u) ^
        (std::uint32_t(y) * 0x85ebca6bu) ^ (std::uint32_t(z) * 0xc2b2ae35u);
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return h ^ (h >> 16);
}
float value(std::uint32_t seed, int x, int y, int z) {
    return float(hash(seed, x, y, z) >> 8) / 16777215.f;
}
struct Axis {
    int cell;
    float t;
};
Axis lattice(int i, int scale) {
    const int base = floorDiv(i, scale);
    const float f = float(i - base * scale) / scale;
    return {base, f * f * (3.f - 2.f * f)};
}
float noise(std::uint32_t seed, int x, int z, int scale) {
    const auto a = lattice(x, scale), b = lattice(z, scale);
    return std::lerp(std::lerp(value(seed, a.cell, 0, b.cell), value(seed, a.cell + 1, 0, b.cell), a.t),
                     std::lerp(value(seed, a.cell, 0, b.cell + 1), value(seed, a.cell + 1, 0, b.cell + 1), a.t), b.t);
}
float noise3(std::uint32_t seed, int x, int y, int z, int scale) {
    const auto a = lattice(x, scale), b = lattice(y, scale), c = lattice(z, scale);
    auto layer = [&](int height) {
        return std::lerp(std::lerp(value(seed, a.cell, height, c.cell), value(seed, a.cell + 1, height, c.cell), a.t),
                         std::lerp(value(seed, a.cell, height, c.cell + 1), value(seed, a.cell + 1, height, c.cell + 1), a.t), c.t);
    };
    return std::lerp(layer(b.cell), layer(b.cell + 1), b.t);
}

bool cave(std::uint32_t seed, int x, int y, int z, int surface) {
    if (y <= minY + 4 || (std::abs(x) < 12 && std::abs(z) < 12 && y > surface - 6)) return false;
    const float a = noise3(seed + 71, x, y, z, 18) - .5f;
    const float b = noise3(seed + 97, x, y, z, 21) - .5f;
    const float threshold = y > surface - 3 ? .00525f : .00975f;
    return a * a + b * b < threshold;
}
// Grow small connected clusters within the column until its seeded quota is met.
void depositCoal(TerrainColumn& column, std::uint32_t seed, ChunkKey key) {
    std::uint32_t roll = hash(seed + 503, key.x, 0, key.z);
    int remaining = 4 + int(roll % 13);
    auto next = [&] { roll = roll * 1664525u + 1013904223u; return roll; };
    auto vein = [&](int index) {
        std::array<int, 16> cells{};
        int size = 0;
        auto add = [&](int i) {
            if (!remaining || column.blocks[i] != Material::stone) return;
            cells[size++] = i;
            column.blocks[i] = Material::coalOre;
            --remaining;
        };
        add(index);
        for (int i = 0; i < size && remaining > 0; ++i) {
            const int at = cells[i], layer = chunkSize * chunkSize;
            const int x = at % chunkSize, z = at / chunkSize % chunkSize, y = at / layer + minY;
            const std::array<int, 6> steps{
                x > 0 ? at - 1 : at, x < chunkSize - 1 ? at + 1 : at,
                z > 0 ? at - chunkSize : at, z < chunkSize - 1 ? at + chunkSize : at,
                y > minY + 1 ? at - layer : at, y < maxY - 1 ? at + layer : at
            };
            const int offset = int(next() % steps.size());
            for (int j = 0; j < int(steps.size()); ++j) add(steps[(offset + j) % steps.size()]);
        }
    };
    for (int attempt = 0; remaining && attempt < 24; ++attempt) {
        const auto sample = next();
        const int x = int((sample >> 20) % chunkSize), z = int((sample >> 16) % chunkSize);
        const int ceiling = std::min(surfaceAt(seed, key.x * chunkSize + x, key.z * chunkSize + z) - 3, 48);
        const int y = minY + 7 + int((sample >> 1) % (ceiling - (minY + 7) + 1));
        vein(columnIndex(x, y, z));
    }
    for (int i = chunkSize * chunkSize; remaining && i < columnCells; ++i) vein(i);
}
void depositRareOres(TerrainColumn& column,std::uint32_t seed,ChunkKey key) {
    struct Vein { Material type; int low, high, chance, count; };
    constexpr Vein ores[]{
        {Material::copperOre,-12,9,95,8},{Material::ironOre,-29,-4,83,6},
        {Material::goldOre,-47,-18,57,4},{Material::sapphireOre,-56,-33,39,3},
        {Material::diamondOre,-61,-49,25,2}};
    for (int ore=0;ore<5;++ore) {
        const auto spec=ores[ore];
        auto roll=hash(seed+733+unsigned(ore)*37,key.x,0,key.z);
        if (roll%100>=unsigned(spec.chance)) continue;
        auto next=[&]{roll=1664525u*roll+1013904223u;return roll;};
        int remaining=1+int(next()%spec.count);
        for (int attempt=0;attempt<48 && remaining;++attempt) {
            const int x=int((next()>>9)%8),z=int((next()>>14)%8);
            const int y=spec.low+int((next()>>8)%(spec.high-spec.low+1));
            auto add=[&](int a,int b,int c){
                if (!remaining || a<0 || a>=8 || c<0 || c>=8 || b<spec.low || b>spec.high) return;
                auto& block=column.blocks[columnIndex(a,b,c)];
                if (block==Material::stone) { block=spec.type; --remaining; }
            };
            if (column.blocks[columnIndex(x,y,z)]!=Material::stone) continue;
            add(x,y,z);
            add(x+1,y,z);add(x,y,z+1);add(x,y-1,z);add(x-1,y,z);add(x,y,z-1);add(x,y+1,z);
        }
    }
}
}

static float continent(std::uint32_t seed,int x,int z) {
    return noise(seed+7103,x,z,360)*.76f+noise(seed+7177,x,z,105)*.24f;
}
static float openSea(std::uint32_t seed,int x,int z) {
    const float shore=std::clamp((float(std::max(std::abs(x),std::abs(z)))-48.f)/128.f,0.f,1.f);
    return shore*std::clamp((.47f-continent(seed,x,z))*95.f,0.f,29.f);
}
Biome biomeAt(std::uint32_t seed, int x, int z) {
    const float climate = noise(seed + 133, x, z, 104);
    if(openSea(seed,x,z)>10) return Biome::ocean;
    const auto ridge=noise(seed+61,x,z,144);
    const bool cold=std::max(std::abs(x),std::abs(z))>75 && noise(seed+2103,x,z,230)>.63f;
    if(ridge>.86f && std::max(std::abs(x),std::abs(z))>25) return cold?Biome::iceMountain:Biome::mountain;
    if(cold) return Biome::tundra;
    if (climate < .35f) return Biome::desert;
    return climate > .60f ? Biome::forest : Biome::plains;
}

static float islandHeight(std::uint32_t seed,int x,int z) {
    constexpr int spacing=156;
    const auto gx=floorDiv(x,spacing), gz=floorDiv(z,spacing);
    const auto key=hash(seed+7447,gx,0,gz);
    if(key%3==0) return -34.f;
    const int cx=gx*spacing+50+int((key>>8)%55);
    const int cz=gz*spacing+50+int((key>>16)%55);
    const float distance=std::hypot(float(x-cx),float(z-cz));
    const float radius=20.f+float((key>>24)%24);
    return (1.f-distance/radius)*16.f-2.f;
}

int surfaceAt(std::uint32_t seed, int x, int z) {
    const float rolling = noise(seed + 13, x, z, 48);
    const float detail = noise(seed + 37, x, z, 15) - .5f;
    const float grain = noise(seed + 43, x, z, 6) - .5f;
    const float ridge = std::max(0.f, noise(seed + 61, x, z, 144) - .73f);
    const float hills = biomeAt(seed, x, z) == Biome::desert ? .65f : .34f;
    const float normal = 4.f + rolling * 7.f + (detail * 11.f + grain * 4.f) * hills
        + ridge * ridge * (1050.f + detail * 240.f)-openSea(seed,x,z);
    const float raised=openSea(seed,x,z)>12?std::max(normal,islandHeight(seed,x,z)):normal;
    const float spawnBlend = std::clamp((float(std::max(std::abs(x), std::abs(z))) - 1.f) / 12.f, 0.f, 1.f);
    return std::clamp(int(std::round(seed==7241 ? std::lerp(7.f, raised, spawnBlend) : raised)), -34, 108);
}

ChunkKey spawnSite(std::uint32_t seed) {
    ChunkKey result{0,0};
    int best=-100000;
    for(int z=-4;z<=4;++z) for(int x=-4;x<=4;++x) {
        const int height=surfaceAt(seed,x,z);
        int exits=0,clearance=0;
        for(const auto d:{ChunkKey{1,0},ChunkKey{-1,0},ChunkKey{0,1},ChunkKey{0,-1}}) {
            const auto near=surfaceAt(seed,x+d.x,z+d.z);
            const auto far=surfaceAt(seed,x+2*d.x,z+2*d.z);
            exits+=std::abs(height-near)<=1 && std::abs(near-far)<=1;
            clearance+=std::clamp(height-far,-3,3);
        }
        const int score=14*exits+clearance-std::abs(x)-std::abs(z);
        if(score>best) {result={x,z};best=score;}
    }
    return result;
}

int sorrowFloor(std::uint32_t seed,int x,int z) {
    const auto n=noise(seed+8201,x,z,95)*.78f+noise(seed+8231,x,z,24)*.22f;
    return int(std::round((n-.47f)*65.f));
}
static TerrainColumn generateSorrow(std::uint32_t seed,ChunkKey key) {
    TerrainColumn column;
    const int ox=key.x*chunkSize, oz=key.z*chunkSize;
    for(int z=0;z<chunkSize;++z) for(int x=0;x<chunkSize;++x) {
        const int wx=ox+x,wz=oz+z;
        const int floor=sorrowFloor(seed,wx,wz);
        const int ceiling=52+int(noise(seed+8311,wx,wz,122)*44);
        for(int y=minY;y<=floor;++y) {
            auto material=Material::sorrowStone;
            if(y==floor && floor>=seaLevel) material=floor<3?Material::sorrowSand:Material::sorrowDirt;
            else if(y>minY+3 && y<floor-2) {
                const auto roll=hash(seed+8351,wx,y,wz)%1009;
                if(roll<15) material=Material::crystalOre;
                else if(roll<24 && y<7) material=Material::uraniumOre;
                else if(roll<29 && y<-10) material=Material::energeniumOre;
            }
            column.blocks[columnIndex(x,y,z)]=material;
        }
        for(int y=floor+1;y<=seaLevel;++y) column.blocks[columnIndex(x,y,z)]=Material::lavaSource;
        for(int y=ceiling;y<maxY;++y) column.blocks[columnIndex(x,y,z)]=Material::sorrowStone;
    }
    for(int rz=oz-2;rz<oz+chunkSize+2;++rz) for(int rx=ox-2;rx<ox+chunkSize+2;++rx) {
        const int floor=sorrowFloor(seed,rx,rz);
        if(floor<5 || hash(seed+8441,rx,0,rz)%85!=0) continue;
        const auto plant=[&](int x,int y,int z,Material m) {
            if(x<ox || z<oz || x>=ox+chunkSize || z>=oz+chunkSize) return;
            auto& value=column.blocks[columnIndex(x-ox,y,z-oz)];
            if(value==Material::air || (value==Material::sorrowLeaves && m==Material::sorrowTimber)) value=m;
        };
        for(int y=1;y<=6;++y) plant(rx,floor+y,rz,Material::sorrowTimber);
        for(int y=4;y<=7;++y) for(int dz=-2;dz<=2;++dz) for(int dx=-2;dx<=2;++dx)
            if(std::abs(dx)+std::abs(dz)<= (y==7?1:3)) plant(rx+dx,floor+y,rz+dz,Material::sorrowLeaves);
    }
    return column;
}

TerrainColumn generateColumn(std::uint32_t seed, ChunkKey key,Dimension dimension) {
    if(dimension==Dimension::sorrow) return generateSorrow(seed,key);
    TerrainColumn column;
    const int ox = key.x * chunkSize, oz = key.z * chunkSize;
    for (int z = 0; z < chunkSize; ++z) {
        for (int x = 0; x < chunkSize; ++x) {
            const int wx = ox + x, wz = oz + z;
            const auto biome = biomeAt(seed, wx, wz);
            const int surface = surfaceAt(seed, wx, wz);
            const int topsoil = 2 + int(noise(seed + 271, wx, wz, 13) * 4);
            const float gravelCover = noise(seed + 277, wx, wz, 9);
            for (int y = minY; y <= surface; ++y) {
                // Thin surface layers can settle once support is removed.
                if (surface>=seaLevel && cave(seed, wx, y, wz, surface)) continue;
                Material material = Material::stone;
                if (y > surface - topsoil) {
                    if(surface<seaLevel) material=Material::sand;
                    else if(y==surface && (biome==Biome::tundra || biome==Biome::iceMountain))
                        material=hash(seed+9401,wx,0,wz)%(biome==Biome::iceMountain?5:11)==0?Material::ice:Material::snow;
                    else if(y==surface && biome==Biome::mountain) material=Material::stone;
                    else if (biome == Biome::desert) material = Material::sand;
                    else if (gravelCover > .84f && y >= surface - 1) material = Material::gravel;
                    else material = y == surface ? Material::grass : Material::soil;
                } else if (y > minY + 4) {
                    const float patch = noise3(seed + 307, wx, y, wz, 12);
                    if (patch > .79f) material = Material::gravel;
                    else if (patch < .17f) material = Material::soil;
                    else if (noise3(seed + 311, wx, y, wz, 20) > .78f) material = Material::limestone;
                }
                column.blocks[columnIndex(x, y, z)] = material;
            }
            for(int y=surface+1;y<=seaLevel;++y)
                column.blocks[columnIndex(x,y,z)]=Material::waterSource;
        }
    }

    depositCoal(column, seed, key);
    depositRareOres(column,seed,key);
    for (int z=0;z<chunkSize;++z) for (int x=0;x<chunkSize;++x) {
        const int wx=ox+x,wz=oz+z, y=surfaceAt(seed,wx,wz);
        if (hash(seed+903,wx,0,wz)%9==0 && (std::abs(wx)>2 || std::abs(wz)>2) &&
            column.blocks[columnIndex(x,y,z)]==Material::grass)
            column.blocks[columnIndex(x,y+1,z)]=Material::wildGrass;
    }

    const auto spring=hash(seed+6203,key.x,0,key.z);
    if(std::max(std::abs(ox),std::abs(oz))>=48) {
        const int x=int(spring>>6)%chunkSize,z=int(spring>>11)%chunkSize;
        const int wx=ox+x,wz=oz+z, surface=surfaceAt(seed,wx,wz);
        if(spring%53==0 && surface>seaLevel)
            column.blocks[columnIndex(x,surface+1,z)]=Material::waterSource;
        if(spring%97==1) {
            const int candidate=-40+int((spring>>17)%28);
            for(int y=candidate;y>=candidate-5;--y)
                if(column.blocks[columnIndex(x,y,z)]==Material::air &&
                   solid(column.blocks[columnIndex(x,y-1,z)])) {
                    column.blocks[columnIndex(x,y,z)]=Material::lavaSource;
                    break;
                }
        }
    }

    // Consider roots beyond the column so a canopy is independent of load order.
    auto plant = [&](int x, int y, int z, Material material) {
        if (x < ox || x >= ox + chunkSize || z < oz || z >= oz + chunkSize || y >= maxY) return;
        auto& cell = column.blocks[columnIndex(x - ox, y, z - oz)];
        if (cell == Material::air || cell == Material::wildGrass || (cell == Material::leaves && material == Material::timber))
            cell = material;
    };
    for (int rz = oz - 3; rz < oz + chunkSize + 3; ++rz) {
        for (int rx = ox - 3; rx < ox + chunkSize + 3; ++rx) {
            const int distance = std::max(std::abs(rx), std::abs(rz));
            if (distance < 7 && !(seed==7241 && rx==-3 && rz==6)) continue;
            const auto biome = biomeAt(seed, rx, rz);
            const auto h = hash(seed + 167, rx, 0, rz);
            const bool landmark = seed==7241 && rx == -3 && rz == 6;
            const int base=surfaceAt(seed,rx,rz);
            if (!landmark && (base<2 || (biome!=Biome::plains && biome!=Biome::forest) || h % (biome == Biome::forest ? 34 : 250) != 0)) continue;
            if (cave(seed, rx, base, rz, base)) continue;
            const int shape = landmark ? 0 : int((h >> 12) % 3);
            const int trunk = (shape == 1 ? 6 : 4) + int((h >> 19) % 2);
            for (int y = 1; y <= trunk; ++y) plant(rx, base + y, rz, Material::timber);
            for (int dy = -2; dy <= 1; ++dy) {
                const int radius = shape == 1 ? 1 + (1 - dy) / 2 : (dy == 1 ? 1 : (shape == 2 ? 3 : 2));
                for (int dz = -radius; dz <= radius; ++dz)
                    for (int dx = -radius; dx <= radius; ++dx)
                        if (std::abs(dx) + std::abs(dz) <= radius + (dy < 1))
                            plant(rx + dx, base + trunk + dy, rz + dz, Material::leaves);
            }
            if (shape == 2) {
                plant(rx + 1, base + trunk - 2, rz, Material::timber);
                plant(rx - 1, base + trunk - 1, rz, Material::timber);
            }
        }
    }
    return column;
}
}
