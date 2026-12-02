#pragma once
#include "world.hpp"
namespace darkcraft {
struct Portal {
    Cell base{};
    bool alongX=true;
    int width=4,height=5;
    bool flat=false;
    Material material() const { return flat?Material::sorrowPortalFloor:Material::sorrowPortal; }
    bool operator==(const Portal&) const=default;
    Cell cell(int side,int up,int normal=0) const {
        if(flat) return {base.x+side,base.y+normal,base.z+up};
        return {base.x+(alongX?side:normal),base.y+up,base.z+(alongX?normal:side)};
    }
};
inline bool portalFrame(World& world,Portal p,bool active) {
    for(int h=0;h<p.height;++h) for(int s=0;s<p.width;++s) {
        const bool vertical=s==0 || s==p.width-1, horizontal=h==0 || h==p.height-1;
        const auto c=p.cell(s,h);
        if(!world.contains(c) || (world.outdoors()&&!world.loaded(chunkAt(c.x,c.z)))) return false;
        if(vertical && horizontal) continue;
        const auto m=world.get(c);
        if(vertical || horizontal) {
            if(m!=Material::obsidian) return false;
        } else if(active ? m!=p.material() :
                   (m!=Material::air && m!=Material::fire && m!=p.material())) return false;
    }
    return true;
}
inline std::optional<Portal> findPortal(World& world,Cell at,bool active) {
    for(const auto plane:{Portal{{},true},Portal{{},false},Portal{{},true,4,5,true}}) {
        const auto interior=[&](Cell c) {
            if(!world.contains(c) || (world.outdoors() && !world.loaded(chunkAt(c.x,c.z)))) return false;
            const auto m=world.get(c);
            return m==plane.material() || (!active && (m==Material::air || m==Material::fire));
        };
        // Start from the hit cell or from an interior cell against the clicked frame face.
        for(const auto delta:{plane.cell(0,0),plane.cell(1,0),plane.cell(-1,0),plane.cell(0,1),plane.cell(0,-1)}) {
            Portal probe=plane;
            probe.base={at.x+delta.x,at.y+delta.y,at.z+delta.z};
            if(!interior(probe.base)) continue;
            int bottom=0,left=0,right=0,top=0;
            while(interior(probe.cell(0,-bottom))) ++bottom;
            while(interior(probe.cell(0,top))) ++top;
            if(bottom+top<3) continue;
            while(interior(probe.cell(-left,0))) ++left;
            while(interior(probe.cell(right,0))) ++right;
            if(left+right<3 || std::max(left+right,bottom+top)<4) continue;
            const Portal candidate{probe.cell(-left,-bottom),plane.alongX,left+right+1,bottom+top+1,plane.flat};
            if(portalFrame(world,candidate,active)) return candidate;
        }
    }
    return std::nullopt;
}
inline bool ignitePortal(World& world,Cell at) {
    const auto p=findPortal(world,at,false);
    if(!p) return false;
    for(int h=1;h<p->height-1;++h) for(int s=1;s<p->width-1;++s) world.set(p->cell(s,h),p->material());
    return true;
}
inline void collapsePortal(World& world,Cell missingFrame) {
    std::vector<Cell> cleared{missingFrame};
    for(std::size_t i=0;i<cleared.size();++i) {
        const auto at=cleared[i];
        for(const auto d:neighbors) {
            const Cell next{at.x+d.x,at.y+d.y,at.z+d.z};
            if(!portalBlock(world.get(next))) continue;
            if(i==0 && findPortal(world,next,true)) continue;
            if(world.set(next,Material::air))
                cleared.push_back(next);
        }
    }
}
inline void buildSisterPortal(World& world,Portal p) {
    if(!p.flat) for(int side=-1;side<=p.width;++side) for(int normal=-2;normal<=2;++normal) {
        world.set(p.cell(side,0,normal),Material::obsidian);
        for(int y=1;y<p.height;++y) world.set(p.cell(side,y,normal),Material::air);
    }
    for(int side=0;side<p.width;++side) for(int y=0;y<p.height;++y)
        world.set(p.cell(side,y),side==0 || side==p.width-1 || y==0 || y==p.height-1 ? Material::obsidian : p.material());
}
}
