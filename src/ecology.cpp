#include "world.hpp"

#include <algorithm>
#include <cmath>

namespace darkcraft {
namespace {
Cell offset(Cell a,Cell b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
bool sameFluid(Material a,Material b) { return liquid(a)&&liquid(b)&&lava(a)==lava(b); }
bool replaceable(Material m) { return m==Material::air || plant(m) || liquid(m) || m==Material::fire; }
}

void World::scheduleEnvironment(Cell cell, Material previous) {
    const auto current=get(cell);
    if(water(current))
        for(const auto d:neighbors) {
            const auto adjacent=offset(cell,d);
            if(get(adjacent)==Material::fire) set(adjacent,Material::air);
        }
    if(previous==Material::hopper && current!=Material::hopper) hopperOutlets_.erase(cell);
    if(current==Material::tilledSoil) hydration_.add(cell);
    if(!liquid(current)) claims_.erase(cell);
    if(current==Material::fire || current==Material::burningCoal || lava(current)) fire_.add(cell);
    if(current!=Material::fire && current!=Material::burningCoal) fireAge_.erase(cell);
    if (current==Material::sapling || wheatCrop(current) || current==Material::leaves || torch(current)) flora_.add(cell);
    for (const auto dir:neighbors) {
        const auto neighbor=offset(cell,dir);
        const auto m=get(neighbor);
        if(!dir.y && water(current) && m==Material::tilledSoil) hydration_.add(neighbor);
        if (current==Material::leaves || torch(m)) flora_.add(neighbor);
        if (lava(m)||m==Material::fire||m==Material::burningCoal) fire_.add(neighbor);
        if (liquid(current) || liquid(previous) || liquid(m)) {
            flow_.add(cell);
            flow_.add(neighbor);
        }
    }
    if (previous==Material::timber && current!=Material::timber)
        for (int dy=-5;dy<=5;++dy) for(int dz=-5;dz<=5;++dz) for(int dx=-5;dx<=5;++dx) {
            const auto c=offset(cell,{dx,dy,dz});
            if (get(c)==Material::leaves) flora_.add(c);
        }
}

bool World::leafSupported(Cell leaf) const {
    std::vector<std::pair<Cell,int>> queue{{leaf,0}};
    std::unordered_set<Cell,CellHash> seen{leaf};
    for (std::size_t i=0;i<queue.size();++i) {
        const auto [cell,depth]=queue[i];
        if (depth>=6) continue;
        for(const auto dir:neighbors) {
            const auto next=offset(cell,dir);
            if (!contains(next)) continue;
            if (outdoors() && !loaded(chunkAt(next.x,next.z))) return true;
            const auto m=get(next);
            if (m==Material::timber) return true;
            if (m==Material::leaves && seen.insert(next).second) queue.push_back({next,depth+1});
        }
    }
    return false;
}

bool World::growTree(Cell cell,Vec3 feet) {
    const auto soil=get(offset(cell,{0,-1,0}));
    if (soil!=Material::soil && soil!=Material::grass) return false;
    auto available=[&](Cell c) {
        return contains(c) && (!outdoors()||loaded(chunkAt(c.x,c.z))) &&
            (get(c)==Material::air||get(c)==Material::sapling||plant(get(c))||get(c)==Material::leaves) &&
            !(std::abs(feet.x-c.x-.5)<.8&&std::abs(feet.z-c.z-.5)<.8&&feet.y+1.76>=c.y&&feet.y<c.y+1);
    };
    for(int y=0;y<5;++y) if(!available(offset(cell,{0,y,0}))) return false;
    for(int y=3;y<=5;++y) for(int z=-2;z<=2;++z) for(int x=-2;x<=2;++x) {
        if (std::abs(x)+std::abs(z)>(y==5?2:3)) continue;
        const auto c=offset(cell,{x,y,z});
        if (!available(c)) return false;
    }
    for(int y=0;y<5;++y) set(offset(cell,{0,y,0}),Material::timber);
    for(int y=3;y<=5;++y) for(int z=-2;z<=2;++z) for(int x=-2;x<=2;++x)
        if (std::abs(x)+std::abs(z)<=(y==5?2:3) && (x||z||y==5)) set(offset(cell,{x,y,z}),Material::leaves);
    return true;
}

bool World::fertilize(Cell cell,Vec3 feet) {
    const auto material=get(cell);
    if(material==Material::sapling) return growTree(cell,feet);
    return wheatCrop(material) && material!=Material::wheatRipe && set(cell,Material::wheatRipe);
}

bool World::simulateHydration() {
    bool changed=false;
    const auto count=std::min<std::size_t>(160,hydration_.pending.size());
    for(std::size_t i=0;i<count;++i) {
        const auto c=hydration_.pop();
        if(get(c)!=Material::tilledSoil) continue;
        const auto wet=std::ranges::any_of(neighbors,[&](Cell d){return !d.y && water(get(offset(c,d)));});
        if(!wet) continue;
        farmRandom_=farmRandom_*1664525u+1013904223u;
        if((farmRandom_>>16)%100<10) changed|=set(c,Material::wetTilledSoil);
        else hydration_.add(c);
    }
    return changed;
}

bool World::simulateEnvironment(double elapsed,Vec3 feet) {
    bool changed=false;
    floraTime_+=elapsed;
    fireTime_+=elapsed;
    if(fireTime_>=.35) { fireTime_=0; changed|=simulateFire(); }
    if (floraTime_>=2.) {
        floraTime_=0;
        const auto count=std::min<std::size_t>(160,flora_.pending.size());
        for(std::size_t i=0;i<count;++i) {
            const auto c=flora_.pop();
            const auto m=get(c);
            if(wheatCrop(m)) {
                farmRandom_=farmRandom_*1664525u+1013904223u;
                const auto roll=(farmRandom_>>16)%100;
                const auto soil=get(offset(c,{0,-1,0}));
                if(!farmSoil(soil) && soil!=Material::soil && soil!=Material::grass)
                    changed|=set(c,Material::air);
                else if(m!=Material::wheatRipe) {
                    if(roll<(soil==Material::wetTilledSoil?24:10)) changed|=set(c,Material(int(m)+1));
                    else flora_.add(c);
                }
                continue;
            }
            if(m==Material::leaves) {
                if(leafSupported(c)) { growth_.erase(c); continue; }
                const auto delay=1+CellHash{}(c)%6;
                if(++growth_[c]<delay) { flora_.add(c); continue; }
                growth_.erase(c);
                changed |= set(c,Material::air);
                if (plantDrops_.size()<128) plantDrops_.emplace_back(c,m);
            }
            if(torch(m)) {
                Cell support{0,-1,0};
                if(m>=Material::wallTorchXPos && m<=Material::eternalWallZNeg) {
                    constexpr Cell mounts[]{{-1,0,0},{1,0,0},{0,0,-1},{0,0,1}};
                    support=mounts[(int(m)-int(Material::wallTorchXPos))%4];
                }
                const auto anchor=offset(c,support);
                if ((!outdoors()||loaded(chunkAt(anchor.x,anchor.z)))&&!solid(get(anchor))) {
                    changed |= set(c,Material::air);
                    if(plantDrops_.size()<128) plantDrops_.emplace_back(c,m);
                }
            }
            if(m==Material::sapling) {
                bool lit=false;
                for(const auto& lamp:lightsNear(chunkAt(c.x,c.z))) {
                    const double dx=lamp.cell.x-c.x,dy=lamp.cell.y-c.y,dz=lamp.cell.z-c.z;
                    const auto range=block(lamp.material).lightRange;
                    if(dx*dx+dy*dy+dz*dz<range*range*.65) {lit=true;break;}
                }
                if (lit && ++growth_[c]>=18 && growTree(c,feet)) {
                    growth_.erase(c);
                    changed=true;
                } else flora_.add(c);
            }
        }
    }
    return changed;
}
float World::liquidHeight(Cell cell) const {
    const auto material=get(cell);
    if(!liquid(material)) return 0;
    if(liquid(get(offset(cell,{0,1,0})))) return 1;
    return material==Material::waterMelt75?.75f:fluidStrength(material)*.1f;
}
bool World::waterAt(Vec3 point) const {
    const Cell c{int(std::floor(point.x)),int(std::floor(point.y)),int(std::floor(point.z))};
    return water(get(c)) && point.y-c.y<liquidHeight(c);
}
float World::heatAt(Vec3 feet) const {
    const Cell cell{int(std::floor(feet.x)),int(std::floor(feet.y+.025)),int(std::floor(feet.z))};
    const auto kind=get(cell);
    if(lava(kind) && feet.y+.025-cell.y<liquidHeight(cell)) return 38.f;
    if(kind==Material::fire) return 24.f;
    if(get(offset(cell,{0,-1,0}))==Material::burningCoal && feet.y-cell.y<.16) return 17.f;
    return 0;
}

bool World::igniteFire(Cell cell) {
    const auto below=get(offset(cell,{0,-1,0}));
    if(get(cell)!=Material::air || !solid(below) || below==Material::burningCoal) return false;
    return set(cell,Material::fire);
}

bool World::safeMobStep(Vec3 feet) const {
    // Check the body and the first two cells below it before stepping off an edge.
    auto cell=Cell{int(std::floor(feet.x)),int(std::floor(feet.y)),int(std::floor(feet.z))};
    if(lava(get(cell))) return false;
    cell.y=int(std::floor(feet.y-.08));
    for(int depth=0;depth<2;++depth,--cell.y) {
        const auto m=get(cell);
        if(lava(m)) return false;
        if(solid(m)) return true;
    }
    return true;
}

std::optional<Vec3> World::mobDetour(Vec3 from,Vec3 goal) const {
    // Search a few steps on the current floor. The caller keeps the first waypoint.
    constexpr int radius=4, span=2*radius+1;
    struct Node { int x,z; Vec3 first; };
    std::array<Node,span*span> queue{};
    std::array<bool,span*span> seen{};
    const auto index=[](int x,int z){return (z+radius)*span+x+radius;};
    int count=1;
    seen[index(0,0)]=true;
    const auto distance=[&](Vec3 p) {return std::hypot(goal.x-p.x,goal.z-p.z);};
    double best=distance(from)-.45;
    std::optional<Vec3> result;
    for(int i=0;i<count;++i) {
        const auto [x,z,first]=queue[i];
        for(const auto d:{Cell{1,0,0},Cell{-1,0,0},Cell{0,0,1},Cell{0,0,-1}}) {
            const int nx=x+d.x,nz=z+d.z;
            if(std::abs(nx)>radius || std::abs(nz)>radius || seen[index(nx,nz)]) continue;
            seen[index(nx,nz)]=true;
            const Vec3 p{std::floor(from.x)+.5+nx,from.y,std::floor(from.z)+.5+nz};
            if(!safeMobStep(p) || overlaps(p) || !overlaps(p+Vec3{0,-.12,0})) continue;
            const auto step=i==0?p:first;
            queue[count++]={nx,nz,step};
            const double remaining=distance(p);
            if(remaining<best) {best=remaining;result=step;}
        }
    }
    return result;
}

bool World::simulateFluid() {
    struct Change { Cell cell; Material material; FlowClaims claims; };
    std::vector<Change> changes;
    const auto limit=std::min<std::size_t>(384,flow_.pending.size());
    auto inbound=[&](Cell c,Material m) {
        if(sourceFluid(m)) { FlowClaims source{};source[0]={c,20};return source; }
        const auto it=claims_.find(c);
        return it!=claims_.end()?it->second:FlowClaims{};
    };
    auto add=[](FlowClaims& claims,FluidClaim claim) {
        if(!claim.strength) return;
        for(auto& item:claims) {
            if(item.strength && item.source!=claim.source) continue;
            item={claim.source,std::max(item.strength,claim.strength)};
            return;
        }
        auto least=std::min_element(claims.begin(),claims.end(),[](auto a,auto b){return a.strength<b.strength;});
        if (least->strength<claim.strength) *least=claim;
    };
    auto total=[](const FlowClaims& group) {
        int units=0;
        for(const auto claim:group) units+=claim.strength;
        return units;
    };
    for(std::size_t i=0;i<limit;++i) {
        const auto c=flow_.pop();
        if(!contains(c)||(outdoors()&&!loaded(chunkAt(c.x,c.z)))) continue;
        const auto here=get(c);
        bool wet=false, hot=false;
        for(const auto d:neighbors) {
            const auto adjacent=get(offset(c,d));
            wet |= water(adjacent);
            hot |= lava(adjacent);
        }
        if(hot && (here==Material::sand || here==Material::wetSand || here==Material::sorrowSand)) {
            changes.push_back({c,Material::glass,{}});
            continue;
        }
        if(hot && (here==Material::snow || here==Material::ice)) {
            FlowClaims melt{};
            melt[0]={c,std::uint8_t(here==Material::snow?2:15)};
            changes.push_back({c,here==Material::snow?Material::water1:Material::waterMelt75,melt});
            continue;
        }
        if (wet && here==Material::sand) { changes.push_back({c,Material::wetSand,{}});continue; }
        if (wet && lava(here)) {
            changes.push_back({c,here==Material::lavaSource?Material::obsidian:Material::cobblestone,{}});
            continue;
        }
        if(!replaceable(here)||sourceFluid(here)) continue;
        FlowClaims waterClaims{},lavaClaims{};
        const auto aboveCell=offset(c,{0,1,0});
        const auto above=get(aboveCell);
        bool vertical=false;
        if(liquid(above) && (!liquid(here)||sameFluid(above,here))) {
            auto& group=lava(above)?lavaClaims:waterClaims;
            for(auto donor:inbound(aboveCell,above)) if(donor.strength) {
                donor.strength=20;
                add(group,donor);
                vertical=true;
                break;
            }
        }
        if(!vertical) for(const auto dir:{Cell{1,0,0},Cell{-1,0,0},Cell{0,0,1},Cell{0,0,-1}}) {
            const auto n=offset(c,dir);
            const auto neighbor=get(n);
            if(!liquid(neighbor) || (liquid(here)&&!sameFluid(here,neighbor))) continue;
            const auto floor=offset(n,{0,-1,0});
            if(contains(floor)&&!solid(get(floor))) continue;
            auto& group=lava(neighbor)?lavaClaims:waterClaims;
            const auto donors=inbound(n,neighbor);
            const int upstream=total(donors);
            const int downstream=std::min(upstream,20)-6;
            if(downstream<=0) continue;
            int prefix=0;
            for(auto donor:donors) {
                const int previous=prefix;
                prefix+=donor.strength;
                donor.strength=prefix*downstream/upstream-previous*downstream/upstream;
                add(group,donor);
            }
        }
        const int rawWater=total(waterClaims);
        if(rawWater>=28 && (solid(get(offset(c,{0,-1,0}))) || get(offset(c,{0,-1,0}))==Material::waterSource)) {
            changes.push_back({c,Material::waterSource,{}});
            continue;
        }
        const int blues=std::min(rawWater,20),reds=std::min(total(lavaClaims),20);
        const bool red=reds>blues;
        const int strength=red?reds:blues;
        const auto result=!red && strength==15?Material::waterMelt75:
            strength?Material(int(red?Material::lavaSource:Material::waterSource)+(strength+1)/2):Material::air;
        const auto chosen=red?lavaClaims:waterClaims;
        if ((result!=here && (liquid(result)||liquid(here))) ||
            (liquid(result)&&inbound(c,here)!=chosen)) changes.push_back({c,result,chosen});
    }
    bool changed=false;
    for(const auto& [cell,material,path]:changes) {
        const auto previous=get(cell);
        if(!set(cell,material)) continue;
        if(liquid(material) && !sourceFluid(material)) claims_[cell]=path;
        changed |= previous!=material;
        for(const auto d:neighbors) flow_.add(offset(cell,d));
    }
    return changed;
}

bool World::simulateFire() {
    static const auto offsets=[]{
        std::vector<Cell> result;
        for(int y=-2;y<=2;++y) for(int z=-2;z<=2;++z) for(int x=-2;x<=2;++x)
            if(x*x+y*y+z*z>0 && x*x+y*y+z*z<=4) result.push_back({x,y,z});
        std::stable_sort(result.begin(),result.end(),[](Cell a,Cell b) {
            return a.x*a.x+a.y*a.y+a.z*a.z < b.x*b.x+b.y*b.y+b.z*b.z;
        });
        return result;
    }();
    bool changed=false;
    const auto limit=std::min<std::size_t>(32,fire_.pending.size());
    for(std::size_t i=0;i<limit;++i) {
        const auto c=fire_.pop();
        const auto kind=get(c);
        if(kind!=Material::fire && kind!=Material::burningCoal && !lava(kind)) continue;
        if(kind==Material::fire) {
            bool wet=false;
            for(const auto d:neighbors) wet|=water(get(offset(c,d)));
            if(wet) {changed|=set(c,Material::air);continue;}
        }
        const auto age=fireAge_[c]++;
        if(kind==Material::fire && age>=45) {changed|=set(c,Material::air);continue;}
        const bool lavaHeat=lava(kind);
        const auto first=0u;
        const auto last=offsets.size();
        if(age<3 || age%3!=0 || (kind==Material::fire && age>15)) {fire_.add(c);continue;}
        for(auto j=first;j<last;++j) {
            const auto d=offsets[j], target=offset(c,d);
            const auto material=get(target);
            if(!flammable(material) && material!=Material::coalBlock) continue;
            if(std::ranges::any_of(neighbors,[&](Cell d){return water(get(offset(target,d)));})) continue;
            if(!lavaHeat) {
                const double distance=std::sqrt(double(d.x*d.x+d.y*d.y+d.z*d.z));
                const Vec3 ray{d.x/distance,d.y/distance,d.z/distance};
                const double exit=.501/std::max({std::abs(ray.x),std::abs(ray.y),std::abs(ray.z)});
                const Vec3 start{c.x+.5+ray.x*exit,c.y+.5+ray.y*exit,c.z+.5+ray.z*exit};
                const auto hit=trace(start,ray,float(distance-exit+.01));
                if(!hit || hit->block!=target) continue;
            }
            const auto mate=bedMate(target);
            if(set(target,material==Material::coalBlock?Material::burningCoal:Material::fire)) {
                if(mate) set(*mate,Material::fire);
                ignitions_.emplace_back(target,material);
                changed=true;
                break;
            }
        }
        fire_.add(c);
    }
    return changed;
}

}
