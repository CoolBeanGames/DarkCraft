#pragma once

#include "world.hpp"

namespace darkcraft {
struct GeometryBox { float x0,y0,z0,x1,y1,z1; };
struct FaceBoxes {
    std::array<GeometryBox,10> boxes{{{0,0,0,1,1,1}}};
    int count=1;
    const GeometryBox* begin() const {return boxes.data();}
    const GeometryBox* end() const {return boxes.data()+count;}
};
inline FaceBoxes faceBoxes(const World& world,Face face) {
    using Box=GeometryBox;
    const auto [cell,side,material]=face;
    const auto normal=neighbors[side];
    FaceBoxes result;
    auto& boxes=result.boxes;
    auto& segments=result.count;
    if (stairs(material)) {
        boxes[0]={0,0,0,1,.5f,1};
        boxes[1]={0,.5f,.5f,1,1,1};segments=2;
        if(side==2) boxes[0].z1=.5f;
    } else if (isDoor(material)) {
        boxes[0]=openDoor(material) ? Box{0,0,0,.13f,1,1}:Box{0,0,.44f,1,1,.57f};
        if(acrossDoor(material)) {
            std::swap(boxes[0].x0,boxes[0].z0);
            std::swap(boxes[0].x1,boxes[0].z1);
        }
    } else if(material==Material::ladder) {
        boxes[0]={.13f,0,.92f,.21f,1,.98f};
        boxes[1]={.79f,0,.92f,.87f,1,.98f};
        segments=2;
        for(int i=0;i<4;++i) boxes[segments++]={.21f,.09f+i*.25f,.92f,.79f,.17f+i*.25f,.98f};
    }
    else if(material==Material::sorrowPortalFloor) {
        if(side!=2 && side!=3) return FaceBoxes{{},0};
        boxes[0]={0,.49f,0,1,.51f,1};
    } else if(material==Material::sorrowPortal) {
        const bool alongX=world.get({cell.x-1,cell.y,cell.z})==material ||
                          world.get({cell.x+1,cell.y,cell.z})==material;
        if(alongX && side!=4 && side!=5) return FaceBoxes{{},0};
        if(!alongX && side!=0 && side!=1) return FaceBoxes{{},0};
        boxes[0]=alongX?Box{0,0,.49f,1,1,.51f}:Box{.49f,0,0,.51f,1,1};
    }
    else if(material==Material::pane) boxes[0]={0,0,.46f,1,1,.54f};
    else if(bedPart(material)) boxes[0]={0,0,0,1,.5f,1};
    else if(material==Material::hopper) {
        boxes[0]={.37f,0,.37f,.63f,.55f,.63f};
        boxes[1]={.14f,.43f,.14f,.86f,.82f,.86f};segments=2;
        boxes[segments++]={.08f,.78f,.08f,.92f,.94f,.92f};
        const auto d=world.hopperOutlet(cell);
        if(d.x || d.y>0 || d.z) {
            boxes[0].y0=.16f;
            boxes[segments++]={d.x<0?0.f:.38f,d.y>0?.55f:.16f,d.z<0?0.f:.38f,
                                d.x>0?1.f:.62f,d.y>0?1.f:.38f,d.z>0?1.f:.62f};
        }
    } else if(gate(material)) {
        boxes[0]={0,0,.42f,.13f,1,.58f};
        boxes[1]={.87f,0,.42f,1,1,.58f};
        segments=2;
        for(float y:{.37f,.69f}) {
            if(gateOpen(material)) {
                boxes[segments++]={.08f,y,.50f,.18f,y+.11f,.96f};
                boxes[segments++]={.82f,y,.50f,.92f,y+.11f,.96f};
            } else boxes[segments++]={.09f,y,.44f,.91f,y+.11f,.56f};
        }
        if(material>=Material::fenceGateAcross) for(int i=0;i<segments;++i) {
            std::swap(boxes[i].x0,boxes[i].z0);
            std::swap(boxes[i].x1,boxes[i].z1);
        }
    } else if(material==Material::fence) {
        boxes[0]={.38f,0,.38f,.62f,1,.62f};
        for(int i:{0,1,4,5}) {
            const auto d=neighbors[i];
            const auto adjacent=world.get({cell.x+d.x,cell.y,cell.z+d.z});
            if(!solid(adjacent) && !gate(adjacent)) continue;
            for(float h:{.37f,.69f}) {
                Box rail{.43f,h,.43f,.57f,h+.11f,.57f};
                if(d.x<0) rail.x0=0;
                if(d.x>0) rail.x1=1;
                if(d.z<0) rail.z0=0;
                if(d.z>0) rail.z1=1;
                boxes[segments++]=rail;
            }
        }
    } else if(torch(material)) {
        const bool permanent=permanentTorch(material);
        float x=.5f,z=.5f,height=permanent?.83f:.68f;
        if(material>=Material::wallTorchXPos && material<=Material::eternalWallZNeg) {
            const int mount=(int(material)-int(Material::wallTorchXPos))%4;
            if(mount==0) x=.16f;if(mount==1) x=.84f;
            if(mount==2) z=.16f;if(mount==3) z=.84f;
            boxes[0]={x-.052f,.24f,z-.052f,x+.052f,.24f+height*.74f,z+.052f};
        } else boxes[0]={x-.052f,0,z-.052f,x+.052f,height,z+.052f};
        if(permanent) {
            const auto stem=boxes[0];
            boxes[segments++]={x-.10f,stem.y1-.16f,z-.10f,x+.10f,stem.y1-.03f,z+.10f};
        }
    } else if(material==Material::fire) {
        boxes[0]={.13f,0,.29f,.69f,.57f,.64f};
        boxes[segments++]={.42f,0,.43f,.87f,.75f,.8f};
    } else if(liquid(material)) {
        boxes[0].y1=world.liquidHeight(cell);
        if(side!=2 && side!=3)
            boxes[0].y0=world.liquidHeight({cell.x+normal.x,cell.y,cell.z+normal.z});
    }
    if(stairs(material) && side==3) result.count=1;
    return result;
}
}
