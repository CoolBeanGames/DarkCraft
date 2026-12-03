#include "render.hpp"
#include "lighting.hpp"
#include "controller_crafting.hpp"

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <gl/GL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <fstream>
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

constexpr int lastMaterial=int(Material::count)-1;
constexpr int atlasWidth=96,atlasHeight=64,faceSize=32;
// The file's top row is front, top, back. OpenGL stores scanlines bottom first.
constexpr std::array<int,6> atlasX{2,1,1,0,2,0};
constexpr std::array<int,6> atlasY{0,0,1,0,1,1};
void faceUV(int side,float u,float v) {
    glTexCoord2f((atlasX[side]*faceSize+.5f+u*31)/atlasWidth,
                 (atlasY[side]*faceSize+.5f+v*31)/atlasHeight);
}
void atlasRect(UiRect r,int side=-1) {
    const auto uv=[&](float x,float y) {
        if(side<0) glTexCoord2f(x,y);
        else faceUV(side,x,y);
    };
    glBegin(GL_QUADS);
    uv(0,1);glVertex2i(r.x,r.y);
    uv(1,1);glVertex2i(r.x+r.width,r.y);
    uv(1,0);glVertex2i(r.x+r.width,r.y+r.height);
    uv(0,0);glVertex2i(r.x,r.y+r.height);
    glEnd();
}
void createTexture(unsigned texture, int material) {
    constexpr int size=faceSize;
    std::array<unsigned char,atlasWidth*atlasHeight*3> pixels{};
    const auto m=Material(material);
    for(int side=0;side<6;++side) {
    std::uint32_t noise = 91u + unsigned(material)*7 + unsigned(side)*123;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            noise = noise * 1664525u + 1013904223u;
            const float grain = float(noise >> 24) / 255.f;
            float tone = .68f + grain * .42f;
            auto color = tint(m);
            if(m==Material::grass && side!=2)
                color=(side!=3 && y>=29-(x*17%2)) ? tint(Material::grass) : tint(Material::soil);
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
                if(side==2 || side==3) {
                    color={.67f,.49f,.31f};
                    const float radius=std::hypot(float(x-15),float(y-17));
                    tone*=radius>14 ? .52f : .84f+.16f*std::cos(radius*2.75f+std::sin(x*.33f));
                } else tone *= .76f + .24f * std::cos(x*2.1f + std::sin(y*.33f));
            } else if (material == int(Material::growth)) {
                if (grain < .82f) tone *= .28f;
            } else if (m==Material::stone || m==Material::gravel || m==Material::coalOre || m==Material::cobblestone) {
                if(m==Material::stone || m==Material::coalOre) {
                    const float vein=std::sin(x*.37f+y*.16f+1.6f*std::sin(y*.31f))*.11f;
                    tone*=.94f+vein+.07f*std::cos(y*.63f-x*.39f);
                    if(m==Material::coalOre && ((x/4*19+y/4*53+x/8*y/8)%13<4) && grain>.12f)
                        tone*=.21f;
                } else {
                    const int span=m==Material::gravel?4:9;
                    int first=10000,second=10000;
                    unsigned pigment=0;
                    for(int dz=-1;dz<=1;++dz) for(int dx=-1;dx<=1;++dx) {
                        const int bx=x/span+dx,by=y/span+dz;
                        const unsigned chip=unsigned(bx*131+by*397)*2654435761u;
                        const auto rx=x-(bx*span+int((chip>>12)%span));
                        const auto ry=y-(by*span+int((chip>>22)%span));
                        const int distance=rx*rx+ry*ry;
                        if(distance<first) {second=first;first=distance;pigment=chip;}
                        else second=std::min(second,distance);
                    }
                    tone*=.76f+float(pigment%19)*.022f;
                    if(second-first<=2) tone*=.69f;
                }
            } else if (material>=int(Material::copperOre) && material<=int(Material::diamondOre)) {
                const bool fleck=(x/4*19+y/4*53+x/8*y/8)%13<4;
                if (!fleck) color=tint(Material::stone);
                else tone*=1.28f;
            } else if (material==int(Material::glass)||material==int(Material::pane)) {
                tone*= x<3||y<3||x>28||y>28||x==y+4 ? .9f : .22f;
            } else if (torch(Material(material))) {
                if (y<23) color=tint(Material::timber);
                else tone*=1.2f;
            } else if (material == int(Material::ladder)) {
                tone *= (x >= 4 && x < 9) || (x >= 23 && x < 28) || y % 8 < 2 ? 1.f : .14f;
            } else if (m==Material::furnace || m==Material::furnaceLit) {
                color=tint(Material::stone);
                const bool front=side==5, lit=m==Material::furnaceLit;
                if(front && x>6 && x<25 && y>6 && y<19) {
                    color=lit?Color{1.f,.33f,.055f}:Color{.15f,.135f,.112f};
                    const int grate=(x+y/3)%5;
                    tone*=grate==0?.48f:1.f;
                } else if((side==2||side==4) && x>11 && x<21 && y>12 && y<20)
                    tone*=.24f;
                else tone*=.82f+.15f*std::sin(x*.30f+y*.42f);
            } else if(m==Material::sorrowTimber) {
                tone*=.72f+.27f*std::sin(x*2.1f+y*.13f);
            } else if(m>=Material::crystalOre && m<=Material::energeniumOre) {
                if(((x/4*19+y/4*31+x/8*y/8)%13)>=4) color=tint(Material::sorrowStone);
                else tone*=1.35f;
            } else if(portalBlock(m)) {
                tone=.64f+.29f*std::sin((x+y)*.42f+std::sin(y*.55f)*2);
            } else if(m==Material::tnt) {
                if(side==2 || side==3) color={.46f,.13f,.09f};
                else if(y>=12 && y<=19) color={.83f,.69f,.46f};
                tone*=.84f+.16f*std::sin(x*1.5f);
            } else if(bedPart(m)) {
                color=side==3?Color{.42f,.28f,.19f}:Color{.62f,.12f,.10f};
                if(side==2 && bedHead(m)) {
                    const int heading=(int(m)-int(Material::bedNorth))/2;
                    const bool pillow=heading==0 ? y>18 : heading==1 ? y<13 : heading==2 ? x<13 : x>18;
                    if(pillow) color={.82f,.77f,.64f};
                } else if(side!=2 && y<9) color={.42f,.28f,.19f};
            } else if (material == int(Material::chest) || material == int(Material::craftingTable) ||
                       isDoor(Material(material)) || stairs(Material(material)) || material == int(Material::planks) ||
                       material == int(Material::stoneBrick)) {
                tone *= y % 8 == 0 || (m==Material::craftingTable && side==2 && x%8==0) ? .47f : 1.f;
                if(m==Material::chest && side==5 && x/3==5 && y/4==4) tone*=1.7f;
                if(m==Material::craftingTable && side==5 && x>9 && x<22 && y>7 && y<20)
                    tone*=.64f;
            } else if (material == int(Material::ember)) {
                tone = 1.f - .45f * grain;
            }

            const int offset=((atlasY[side]*size+y)*atlasWidth+atlasX[side]*size+x)*3;
            pixels[offset] = static_cast<unsigned char>(std::clamp(color.r * tone, 0.f, 1.f) * 255);
            pixels[offset + 1] = static_cast<unsigned char>(std::clamp(color.g * tone, 0.f, 1.f) * 255);
            pixels[offset + 2] = static_cast<unsigned char>(std::clamp(color.b * tone, 0.f, 1.f) * 255);
        }
    }
    }
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, atlasWidth, atlasHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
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
        atlasRect(r,5);
        glDisable(GL_TEXTURE_2D);
    } else if (stack.item>=Item::rawCopper && stack.item<=Item::diamond) {
        const unsigned offset=unsigned(stack.item)-unsigned(Item::rawCopper);
        const auto pigment=tint(Material(unsigned(Material::copperOre)+offset%5));
        glColor3f(pigment.r,pigment.g,pigment.b);
        const int x=r.x+r.width/5,y=r.y+r.height/4;
        rect({x,y,r.width*3/5,r.height/2});
        glColor3f(pigment.r*.63f,pigment.g*.63f,pigment.b*.63f);
        rect({x+3,y+r.height/2-3,r.width*3/5-3,3});
    } else if(stack.item>=Item::bone && stack.item<=Item::wheat) {
        constexpr Color pigments[]{{.87f,.83f,.71f},{.88f,.62f,.54f},{.91f,.87f,.74f},{.29f,.30f,.32f},{.24f,.56f,.60f},{.90f,.85f,.76f},{.81f,.66f,.28f}};
        const auto color=pigments[unsigned(stack.item)-unsigned(Item::bone)];
        glColor3f(color.r,color.g,color.b);
        rect({r.x+r.width/4,r.y+r.height/4,r.width/2,r.height/2});
        glColor3f(color.r*.69f,color.g*.69f,color.b*.69f);
        rect({r.x+r.width/3,r.y+r.height*2/3,r.width/3,r.height/6});
    } else if (stack.item==Item::bow || stack.item==Item::arrow) {
        glColor3f(.64f,.45f,.27f);
        rect({r.x+r.width/2,r.y+3,4,r.height-6});
        if(stack.item==Item::bow) {
            rect({r.x+r.width/3,r.y+3,r.width/4,4});
            rect({r.x+r.width/3,r.y+r.height-7,r.width/4,4});
        } else { glColor3f(.68f,.68f,.64f); rect({r.x+r.width/2-3,r.y+3,10,5}); }
    } else if(stack.item==Item::shears) {
        glColor3f(.63f,.68f,.71f);
        for(int i=0;i<r.height/2;++i) {
            const int offset=i/3;
            rect({r.x+r.width/2-2-offset,r.y+3+i,3,2});
            rect({r.x+r.width/2+offset,r.y+3+i,3,2});
        }
        glColor3f(.58f,.24f,.20f);
        rect({r.x+r.width/2-7,r.y+r.height-12,5,8});
        rect({r.x+r.width/2+3,r.y+r.height-12,5,8});
    } else if ((stack.item>=Item::bucket && stack.item<=Item::lavaBucket) || stack.item==Item::milkBucket) {
        glColor3f(.65f,.64f,.60f); rect({r.x+4,r.y+8,r.width-8,r.height-11});
        if(stack.item!=Item::bucket) {
            if(stack.item==Item::waterBucket) glColor3f(.28f,.49f,.76f);else if(stack.item==Item::milkBucket) glColor3f(.96f,.94f,.85f);else glColor3f(.95f,.37f,.09f);
            rect({r.x+7,r.y+11,r.width-14,7});
        }
    } else if (stack.item == Item::coal || stack.item == Item::charcoal) {
        const int u = std::max(1, r.width / 6);
        glColor3f(.26f, .25f, .23f);
        rect({r.x + u, r.y + u, 4 * u, 4 * u});
        glColor3f(.44f, .42f, .38f);
        rect({r.x + 2 * u, r.y + u, 2 * u, 2 * u});
        glColor3f(.13f, .12f, .11f);
        rect({r.x + 2 * u, r.y + 4 * u, 2 * u, u});
    } else if (stack.item == Item::stick) {
        glColor3f(.62f,.42f,.25f); rect({r.x+r.width/2,r.y+3,std::max(2,r.width/6),r.height-6});
    } else if (itemTool(stack.item) != Tool::hand) {
        const int u = std::max(1, r.width / 7);
        glColor3f(.54f, .33f, .17f);
        rect({r.x + 3 * u, r.y + 2 * u, u, 5 * u});
        glColor3f(.66f, .67f, .63f);
        if (toolTier(stack.item) == 1) glColor3f(.72f,.48f,.28f);
        switch (itemTool(stack.item)) {
        case Tool::pick:
        case Tool::hoe:
            rect({r.x, r.y + u, 7 * u, u});
            rect({r.x, r.y + 2 * u, u, 2 * u});
            if (itemTool(stack.item)==Tool::pick) rect({r.x + 6*u,r.y+2*u,u,u});
            break;
        case Tool::axe: rect({r.x + u,r.y + u,4*u,3*u}); break;
        case Tool::shovel: rect({r.x + 2*u,r.y + u,3*u,2*u}); break;
        case Tool::sword:
            rect({r.x + 3*u,r.y, u,4*u}); rect({r.x+u,r.y+4*u,5*u,u}); break;
        default: break;
        }
    } else {
        glColor3f(.52f, .54f, .56f);
        rect({r.x + r.width / 4, r.y + r.height / 4, r.width / 2, r.height / 2});
    }
}

void slot(unsigned font, UiRect r, Stack stack, bool highlight, char key, const unsigned* textures,const char* amount=nullptr) {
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
    if (stack.count && (!amount || *amount)) {
        char count[16];
        const auto uses=durability(stack.item);
        if(amount) std::snprintf(count,sizeof(count),"%s",amount);
        else std::snprintf(count,sizeof(count),"%u",uses ? uses-stack.wear : stack.count);
        const int left = std::max(r.x + 3, r.x + r.width - 4 - int(std::strlen(count)) * 9);
        const int baseline = r.y + r.height - 4;
        glColor3f(.095f, .081f, .06f);
        rect({left - 2, baseline - 11, r.x + r.width - left - 1, 12});
        glColor3f(.97f, .92f, .81f);
        print(font, left, baseline, count);
    }
}

void drawPause(unsigned font, int width, int height, int x, int y,
               const GraphicsOptions& graphics, PausePage page) {
    const PauseLayout layout(width, height);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(.03f, .03f, .025f, .72f); rect({0,0,width,height});
    glDisable(GL_BLEND);
    glColor3f(.12f,.105f,.088f); rect(layout.panel);
    auto text = [&](int left, int top, const char* label) {
        glColor3f(.92f,.86f,.72f); print(font,left,top,label);
    };
    auto button = [&](UiRect r, const char* label, bool selected = false) {
        if (selected || r.hit(x,y)) glColor3f(.39f,.30f,.18f);
        else glColor3f(.22f,.19f,.15f);
        rect(r);
        text(r.x + 10,r.y + 27,label);
    };
    text(layout.panel.x + 24, layout.panel.y + 31, page == PausePage::pause ? "PAUSED" :
         (page == PausePage::options ? "OPTIONS" : "GRAPHICS"));
    if (page == PausePage::pause) {
        button(layout.buttons[0], "Resume");
        button(layout.buttons[1], "Options");
        button(layout.buttons[2], "Quit to title");
        button(layout.buttons[3], "Quit to Windows");
    } else if (page == PausePage::options) {
        button(layout.buttons[0], "Graphics");
        button(layout.buttons[1], graphics.autoJump ? "Auto-jump   On" : "Auto-jump   Off");
        button(layout.buttons[3], "Back");
    } else {
        const auto b = layout.buttons[0];
        char label[100];
        std::snprintf(label,sizeof(label),"Lighting     <  %s  >",GraphicsOptions::lightingNames[graphics.lighting]);
        button(b,label);
        text(b.x,layout.buttons[1].y + 23,"View distance");
        const auto slider = layout.buttons[2];
        glColor3f(.37f,.29f,.19f); rect({slider.x + 60, slider.y + 19, slider.width - 120, 4});
        for (int i = 0; i < 3; ++i) {
            const int w = slider.width / 3;
            button({slider.x + i * w + 4,slider.y,w - 8,slider.height},
                   GraphicsOptions::distanceNames[i], i == graphics.distance);
        }
        button(layout.buttons[3], "Back");
    }
}

void drawInventory(unsigned font, int width, int height, const Inventory& inventory,
                   int mouseX, int mouseY, const unsigned* textures, const SidePanel& side,bool creative,bool controller) {
    const InventoryLayout layout(width,height,int(side.items.size()),side.columns,side.catalog);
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
    if(side.catalog) {
        print(font,panel.x+24,panel.y+30,"CREATIVE CATALOG");
        print(font,panel.x+panel.width-104,panel.y+30,controller?"[B] CLOSE":"TAB CLOSE");
        glColor3f(.17f,.14f,.10f);
        rect({panel.x+24,panel.y+43,panel.width-48,25});
        glColor3f(.94f,.87f,.74f);
        const auto query=side.query.empty()?std::string("Type to search by name"):"Search   "+side.query;
        print(font,panel.x+32,panel.y+60,query.c_str());
        glColor3f(.32f,.25f,.16f);
        rect(layout.clearSearch);
        glColor3f(.94f,.87f,.74f);
        print(font,layout.clearSearch.x+9,layout.clearSearch.y+17,"CLEAR");
        if(side.items.empty()) print(font,panel.x+32,panel.y+105,"No matching items");
        const int hover=layout.at(mouseX,mouseY);
        for(int i=0;i<int(side.items.size());++i) {
            const int index=Inventory::slots+i;
            slot(font,layout.slots[index],side.items[i],hover==index,0,textures,"");
        }
        for(int i=0;i<Hotbar::slots;++i)
            slot(font,layout.slots[i],inventory.at(i),hover==i || inventory.hotbar.selected()==i,
                controller?0:char('0'+(i+1)%10),textures,"INF");
        const auto pageButton=[&](UiRect box,const char* label,bool enabled) {
            if(!enabled) return;
            glColor3f(.30f,.24f,.16f);
            rect(box);
            glColor3f(.93f,.87f,.75f);
            print(font,box.x+7,box.y+15,label);
        };
        pageButton(layout.previousPage,"< PREV",side.page>0);
        pageButton(layout.nextPage,"NEXT >",side.page+1<side.pages);
        char footer[96]{};
        if(hover>=Inventory::slots && hover-Inventory::slots<int(side.items.size())) {
            const auto name=itemName(side.items[hover-Inventory::slots].item);
            std::snprintf(footer,sizeof(footer),"%d/%d  %.*s",side.page+1,side.pages,int(name.size()),name.data());
        } else std::snprintf(footer,sizeof(footer),"%d/%d",side.page+1,side.pages);
        glColor3f(.94f,.87f,.74f);
        print(font,panel.x+(panel.width-int(std::strlen(footer))*9)/2,panel.y+panel.height-11,footer);
        if(inventory.carried.count)
            slot(font,{mouseX+12,mouseY+12,42,42},inventory.carried,true,0,textures,
                 inventory.infiniteCursor?"INF":nullptr);
        return;
    }
    print(font, panel.x + 24, panel.y + 30, "PLAYER INVENTORY");
    print(font, panel.x + panel.width - 104, panel.y + 30, controller?"[B] CLOSE":"TAB CLOSE");
    const int hover = layout.at(mouseX, mouseY);
    for (int i = 0; i < Inventory::slots; ++i) {
        const bool key = i < Hotbar::slots;
        slot(font, layout.slots[i], inventory.at(i), i == hover || (key && i == inventory.hotbar.selected()),
             key && !controller ? char('0' + (i + 1) % Hotbar::slots) : 0, textures, key&&creative?"INF":nullptr);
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
    if (!side.items.empty()) {
        const auto r = layout.extraPanel;
        glColor3f(.35f, .28f, .19f); rect(r);
        glColor3f(.074f, .065f, .054f); rect({r.x+2,r.y+2,r.width-4,r.height-4});
        glColor3f(.92f,.83f,.66f); print(font,r.x+18,r.y+29,side.title);
        for (int i = 0; i < int(side.items.size()); ++i) {
            if (!side.enabled[i]) continue;
            const auto box = layout.slots[Inventory::slots+i];
            slot(font,box,side.items[i],hover == Inventory::slots+i,0,textures);
            if ((side.columns==3 || side.columns==4) && i==side.columns-1 &&
                std::string_view(side.title).starts_with("CRAFTING")) {
                glColor3f(.76f,.69f,.56f); print(font,box.x+3,box.y+box.height+15,"Result");
            }
            if (std::string_view(side.title) == "FURNACE") {
                constexpr const char* furnaceLabels[]{"Input","Fuel","Result"};
                glColor3f(.76f,.69f,.56f); print(font,box.x+3,box.y+box.height+15,furnaceLabels[i]);
            }
        }
        if (side.progress > 0) {
            glColor3f(.82f,.46f,.16f);
            rect({r.x+18,r.y+r.height-20,int((r.width-36)*side.progress),4});
        }
    }
    const auto active = inventory.carried.count ? inventory.carried :
        hover >= Inventory::slots ? side.items[hover - Inventory::slots] :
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
        slot(font, {mouseX + 12, mouseY + 12, 42, 42}, inventory.carried, true, 0, textures,inventory.infiniteCursor?"INF":nullptr);
}

void dropBox(float w,float h,float d,float x,float y,float z,Color color={.81f,.78f,.72f},bool flat=false) {
    constexpr float shades[]{.7f,.9f,1.f,.50f,.85f,.60f};
    constexpr float uv[4][2]{{0,0},{0,1},{1,1},{1,0}};
    glBegin(GL_QUADS);
    for (int face = 0; face < 6; ++face) {
        const auto shade=flat?1.f:shades[face];
        glColor3f(color.r*shade,color.g*shade,color.b*shade);
        for (int i = 0; i < 4; ++i) {
            const auto v = vertices[face][i];
            faceUV(face,uv[i][0],uv[i][1]);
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
        } else if (drop.stack.item == Item::coal || drop.stack.item == Item::charcoal) {
            glBindTexture(GL_TEXTURE_2D, textures[int(Material::coalOre)]);
            dropBox(.21f, .15f, .17f, 0, 0, 0);
            dropBox(.10f, .10f, .11f, .04f, .06f, -.02f);
        } else if (itemTool(drop.stack.item) != Tool::hand || drop.stack.item == Item::stick) {
            glRotatef(-24, 0, 0, 1);
            glBindTexture(GL_TEXTURE_2D, textures[int(Material::timber)]);
            dropBox(.06f, .36f, .055f, 0, -.04f, 0);
            glBindTexture(GL_TEXTURE_2D, textures[int(toolTier(drop.stack.item) == 2 ? Material::stone : Material::planks)]);
            if (drop.stack.item != Item::stick)
                dropBox(itemTool(drop.stack.item) == Tool::sword ? .10f : .37f, .065f, .075f, 0, .11f, 0);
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
    if(glitchTexture_) glDeleteTextures(1,&glitchTexture_);
    release(mesh_);
    for (const auto& [key, mesh] : meshes_) release(mesh);
    glDeleteTextures(GLsizei(entityTextures_.size()),entityTextures_.data());
    if (textures_[0]) glDeleteTextures(int(Material::count), textures_);
}

void SceneRenderer::release(const Mesh& mesh) {
    if (mesh.terrain) glDeleteLists(mesh.terrain, 1);
    if (mesh.lit) glDeleteLists(mesh.lit, 1);
    if (mesh.transparent) glDeleteLists(mesh.transparent,1);
    if (mesh.leaves) glDeleteLists(mesh.leaves,1);
}

void SceneRenderer::initTextures() {
    if (textures_[0]) return;
    glGenTextures(int(Material::count), textures_);
    for (int material = 1; material < int(Material::count); ++material)
        createTexture(textures_[material], material);
}

void SceneRenderer::loadEntityTextures(const std::filesystem::path& directory) {
    Gdiplus::GdiplusStartupInput startup;
    ULONG_PTR token=0;
    if(Gdiplus::GdiplusStartup(&token,&startup,nullptr)!=Gdiplus::Ok) return;
    constexpr const wchar_t* filenames[]{L"monster.png",L"sheep.png",L"cow.png"};
    for(std::size_t i=0;i<entityTextures_.size();++i) {
        Gdiplus::Bitmap image((directory/filenames[i]).c_str());
        if(image.GetLastStatus()!=Gdiplus::Ok || image.GetWidth()!=atlasWidth || image.GetHeight()!=atlasHeight)
            continue;
        Gdiplus::BitmapData layout{};
        const Gdiplus::Rect rect(0,0,atlasWidth,atlasHeight);
        if(image.LockBits(&rect,Gdiplus::ImageLockModeRead,PixelFormat32bppARGB,&layout)!=Gdiplus::Ok) continue;
        std::array<unsigned char,atlasWidth*atlasHeight*4> rgba{};
        for(int y=0;y<atlasHeight;++y) {
            const auto row=static_cast<const unsigned char*>(layout.Scan0)+y*layout.Stride;
            for(int x=0;x<atlasWidth;++x) {
                const auto output=((atlasHeight-1-y)*atlasWidth+x)*4;
                rgba[output]=row[x*4+2]; rgba[output+1]=row[x*4+1];
                rgba[output+2]=row[x*4]; rgba[output+3]=row[x*4+3];
            }
        }
        image.UnlockBits(&layout);
        glGenTextures(1,&entityTextures_[i]);
        glBindTexture(GL_TEXTURE_2D,entityTextures_[i]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,atlasWidth,atlasHeight,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    }
    Gdiplus::GdiplusShutdown(token);
}

void SceneRenderer::exportContent(const std::filesystem::path& folder) {
    initTextures();
    std::filesystem::create_directories(folder/"textures");
    std::ofstream json(folder/"catalog.json");
    json.imbue(std::locale::classic());
    json<<"{\n  \"schema\": 2, \"texture_width\": 96, \"texture_height\": 64, \"face_size\": 32,\n  \"blocks\": [\n";
    glViewport(0,0,atlasWidth,atlasHeight);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0,atlasWidth,atlasHeight,0,-1,1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glClearColor(0,0,0,1);
    auto capture=[&](const std::string& name) {
        if (!saveFrame(folder/"textures"/name,atlasWidth,atlasHeight)) throw std::runtime_error("Catalog texture export failed.");
    };
    for(unsigned id=0;id<unsigned(Material::count);++id) {
        const auto material=Material(id);
        const auto& def=block(material);
        const std::string file="block-"+std::to_string(id)+".png";
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        if(id) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D,textures_[id]);
            glColor3f(1,1,1);
            atlasRect({0,0,atlasWidth,atlasHeight});
            glDisable(GL_TEXTURE_2D);
        }
        capture(file);
        if(id) json<<",\n";
        json<<"    {\"id\":"<<id<<",\"name\":\""<<def.name<<"\",\"texture\":\"textures/"<<file
            <<"\",\"mass\":"<<def.mass<<",\"health\":"<<def.maxHealth<<",\"contact_damage\":"<<def.contactDamagePerSecond
            <<",\"resistance\":"<<def.resistance<<",\"effective_tool\":"<<int(def.preferredTool)
            <<",\"effective_block\":"<<int(def.effectiveBlock)<<",\"emission\":"<<def.emission<<",\"light_radius\":"<<def.lightRange
            <<",\"mined_item\":"<<unsigned(miningYield(material))<<"}";
    }
    json<<"\n  ],\n  \"items\": [\n";
    bool first=true;
    for(unsigned id=1;id<256;++id) {
        const auto item=Item(id);
        if(!validItem(item)) continue;
        const auto material=materialOf(item);
        std::string file="block-"+std::to_string(unsigned(material))+".png";
        if(material==Material::air) {
            file="item-"+std::to_string(id)+".png";
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            for(int row=0;row<2;++row) for(int col=0;col<3;++col)
                icon({item,1},{col*faceSize,row*faceSize,faceSize,faceSize},textures_);
            capture(file);
        }
        if(!std::exchange(first,false)) json<<",\n";
        json<<"    {\"id\":"<<id<<",\"name\":\""<<itemName(item)<<"\",\"texture\":\"textures/"<<file
            <<"\",\"material_id\":"<<unsigned(material)<<",\"tool\":"<<int(itemTool(item))
            <<",\"tier\":"<<toolTier(item)<<",\"durability\":"<<durability(item)<<"}";
    }
    json<<"\n  ],\n  \"entities\":[{\"name\":\"Monster\",\"texture\":\"../entities/monster.png\"},"
          "{\"name\":\"Sheep\",\"texture\":\"../entities/sheep.png\"},"
          "{\"name\":\"Cow\",\"texture\":\"../entities/cow.png\"}]\n}\n";
    if(!json) throw std::runtime_error("Catalog JSON export failed.");
}

void SceneRenderer::setLighting(const World& world, int mode) {
    if (lighting_ == mode) return;
    lighting_ = mode;
    if (!world.outdoors()) rebuild(world);
    else for (const auto& entry : meshes_) pending_.insert(entry.first);
}

void SceneRenderer::resetWorld() {
    release(mesh_);
    mesh_={};
    for(const auto& [key,mesh]:meshes_) release(mesh);
    meshes_.clear();
    pending_.clear();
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
    std::array<std::vector<Face>,lastMaterial+1> clearFaces;
    std::vector<Face> leaves;
    mesh.plants.clear();
    std::array<std::vector<AmbientFace>, lastMaterial + 1> groups;
    std::array<std::vector<LitFace>, lastMaterial + 1> highlights;
    const auto bounces = bakeBounces(world, emitters, std::max(0, lighting_ - 1), originX, originZ);
    for (const Face face : faces) {
        const auto [cell, side, material] = face;
        if(material==Material::leaves) {leaves.push_back(face);continue;}
        if (plant(material)) {
            if (side==2) mesh.plants.push_back(face);
            continue;
        }
        if (!lava(material) && (liquid(material)||material==Material::glass||material==Material::pane||material==Material::ice||portalBlock(material))) {
            clearFaces[int(material)].push_back(face);
            continue;
        }
        const int texture=int(material);
        const auto ao = lighting_ ? voxelOcclusion(world, face) : std::array{1.f, 1.f, 1.f, 1.f};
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
                const auto occluder = world.trace(surface, delta * float(1 / distance), float(distance), true);
                if (occluder && occluder->block != source.cell) continue;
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

    auto emit = [&](Face face, const std::array<Color, 4>& colors, bool flip, float alpha=1.f) {
        constexpr float shade[]{.73f, .61f, 1.f, .46f, .67f, .85f};
        constexpr float uv[4][2]{{0,0},{0,1},{1,1},{1,0}};
        const auto [cell, side, material] = face;
        const auto normal = neighbors[side];
        glNormal3f(float(normal.x), float(normal.y), float(normal.z));
        constexpr std::array<int, 6> regular{0, 1, 2, 0, 2, 3}, flipped{0, 1, 3, 1, 2, 3};
        struct Box { float x0,y0,z0,x1,y1,z1; };
        std::array<Box,10> boxes{{{0,0,0,1,1,1}}};
        int segments=1;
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
            if(side!=2 && side!=3) return;
            boxes[0]={0,.49f,0,1,.51f,1};
        } else if(material==Material::sorrowPortal) {
            const bool alongX=world.get({cell.x-1,cell.y,cell.z})==material ||
                              world.get({cell.x+1,cell.y,cell.z})==material;
            if(alongX && side!=4 && side!=5) return;
            if(!alongX && side!=0 && side!=1) return;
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
        for (int segment=0;segment<segments;++segment) {
            if (stairs(material) && side==3 && segment==1) continue;
            const auto box=boxes[segment];
            for (int i : flip ? flipped : regular) {
                const auto& v=vertices[side][i];
                const auto color=colors[i];
                glColor4f(color.r*shade[side],color.g*shade[side],color.b*shade[side],alpha);
                faceUV(side,uv[i][0],uv[i][1]);
                glVertex3f(cell.x-originX+std::lerp(box.x0,box.x1,float(v[0])),
                           cell.y+std::lerp(box.y0,box.y1,float(v[1])),
                           cell.z-originZ+std::lerp(box.z0,box.z1,float(v[2])));
            }
        }
    };

    if (!mesh.terrain) mesh.terrain = glGenLists(1);
    glNewList(mesh.terrain, GL_COMPILE);
    glEnable(GL_TEXTURE_2D);
    for (int key = 1; key <= lastMaterial; ++key) {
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

    if (std::ranges::any_of(clearFaces,[](const auto& group){return !group.empty();})) {
        if(!mesh.transparent) mesh.transparent=glGenLists(1);
        glNewList(mesh.transparent,GL_COMPILE);
        glEnable(GL_TEXTURE_2D);
        std::array<Color,4> clearTint{};
        for(int key=1;key<=lastMaterial;++key) {
            if(clearFaces[key].empty()) continue;
            glBindTexture(GL_TEXTURE_2D,textures_[key]);
            clearTint.fill(liquid(Material(key))?Color{.48f,.62f,.8f}:Color{.78f,.83f,.86f});
            glBegin(GL_TRIANGLES);
            for(const auto& face:clearFaces[key]) emit(face,clearTint,false,portalBlock(Material(key))?.73f:liquid(Material(key))?.56f:.25f);
            glEnd();
        }
        glDisable(GL_TEXTURE_2D);
        glEndList();
    } else if(mesh.transparent) glDeleteLists(std::exchange(mesh.transparent,0),1);

    if(!leaves.empty()) {
        if(!mesh.leaves) mesh.leaves=glGenLists(1);
        glNewList(mesh.leaves,GL_COMPILE);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,textures_[int(Material::leaves)]);
        glBegin(GL_TRIANGLES);
        constexpr Color leafTint{.76f,.81f,.70f};
        for(const auto& face:leaves) emit(face,{leafTint,leafTint,leafTint,leafTint},false,.61f);
        glEnd();
        glDisable(GL_TEXTURE_2D);
        glEndList();
    } else if(mesh.leaves) glDeleteLists(std::exchange(mesh.leaves,0),1);

    if (std::ranges::all_of(highlights, [](const auto& faces) { return faces.empty(); })) {
        if (mesh.lit) glDeleteLists(std::exchange(mesh.lit, 0), 1);
        return;
    }
    if (!mesh.lit) mesh.lit = glGenLists(1);
    glNewList(mesh.lit, GL_COMPILE);
    glEnable(GL_TEXTURE_2D);
    for (int key = 1; key <= lastMaterial; ++key) {
        if (highlights[key].empty()) continue;
        glBindTexture(GL_TEXTURE_2D, textures_[key]);
        glBegin(GL_TRIANGLES);
        for (const auto& face : highlights[key]) emit(face.face, face.color, face.flip);
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
    glEndList();
}

void SceneRenderer::drawMeshes(Vec3 eye, int referenceX, int referenceZ, int pass, int radius) const {
    if (mesh_.terrain) {
        const auto list = pass==3 ? mesh_.leaves : pass==2 ? mesh_.transparent : pass==1 ? mesh_.lit : mesh_.terrain;
        if (list) glCallList(list);
        return;
    }
    for (const auto& [key, mesh] : meshes_) {
        const auto list = pass==3 ? mesh.leaves : pass==2 ? mesh.transparent : pass==1 ? mesh.lit : mesh.terrain;
        if (!list) continue;
        const int ox = key.x * chunkSize, oz = key.z * chunkSize;
        const double dx = eye.x - std::clamp(eye.x, double(ox), double(ox + chunkSize));
        const double dz = eye.z - std::clamp(eye.z, double(oz), double(oz + chunkSize));
        // Terrain still writes depth throughout the resident window to hide distant lights.
        if (dx * dx + dz * dz > radius * radius) continue;
        glPushMatrix();
        glTranslatef(float(ox - referenceX), 0, float(oz - referenceZ));
        glCallList(list);
        glPopMatrix();
    }
}

void SceneRenderer::draw(Vec3 eye, float yaw, float pitch, int width, int height, unsigned font,
                         const char* overlay, const char* status, bool detailed, bool flashlight, const Inventory& inventory, float health,
                         const DropField& drops, float seconds, bool menuOpen, int mouseX, int mouseY, const GraphicsOptions& graphics,
                         PausePage pause, float daylight, bool testDay, const SidePanel& side, float swing, std::optional<Vec3> enemy, bool hitFlash, bool dead,const std::array<Animal,Livestock::capacity>& livestock, float aim,
                         bool sleeping, const WorldEffects& effects) const {
    const int distance = graphics.distance;
    const int clipDistance = std::max(64 + 26 * distance, daylight > 0 ? 100 : 64);
    const float litEnd = float(42 + 19 * distance);
    const float dayEnd = float(std::max(66, 58 + 23 * distance));
    constexpr GLfloat black[]{0,0,0,1};
    const GLfloat sky[]{.34f * daylight, .55f * daylight, .74f * daylight, 1};
    glClearColor(sky[0], sky[1], sky[2], 1);
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    const double top = .06 * (1.-std::min(aim,1.f)*.21);
    const double right = top * width / height;
    glFrustum(-right, right, -top, top, .08, clipDistance);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    if (flashlight) {
        constexpr GLfloat origin[]{0, 0, 0, 1};
        constexpr GLfloat direction[]{0, 0, -1};
        constexpr GLfloat beam[]{1.f, .96f, .78f, 1.f};
        glLightfv(GL_LIGHT0, GL_POSITION, origin);
        glLightfv(GL_LIGHT0, GL_SPOT_DIRECTION, direction);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, beam);
        glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, 39.f);
        glLightf(GL_LIGHT0, GL_SPOT_EXPONENT, 9.f);
        glLightf(GL_LIGHT0, GL_QUADRATIC_ATTENUATION, .008f);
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
    glFogf(GL_FOG_END, daylight > 0 ? dayEnd : 14.f);
    if (daylight > 0) glFogf(GL_FOG_START, dayEnd * .55f);
    glFogfv(GL_FOG_COLOR, sky);
    const GLfloat ambient[]{.015f + daylight * .76f, .017f + daylight * .79f,
                            .021f + daylight * .82f, 1.f};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, ambient);
    glColorMaterial(GL_FRONT, GL_AMBIENT);
    glEnable(GL_COLOR_MATERIAL);
    glEnable(GL_LIGHTING);
    drawMeshes(eye, referenceX, referenceZ, false, clipDistance);
    glDisable(GL_LIGHTING);
    glDisable(GL_COLOR_MATERIAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_EQUAL);
    glFogf(GL_FOG_START, 20.f);
    glFogf(GL_FOG_END, litEnd);
    glFogfv(GL_FOG_COLOR, black);
    drawMeshes(eye, referenceX, referenceZ, true, clipDistance);
    if (flashlight) {
        glFogf(GL_FOG_START, 4.f);
        glFogf(GL_FOG_END, 20.f);
        constexpr GLfloat dark[]{0, 0, 0, 1};
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, dark);
        glColorMaterial(GL_FRONT, GL_DIFFUSE);
        glEnable(GL_COLOR_MATERIAL);
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        drawMeshes(eye, referenceX, referenceZ, false, clipDistance);
        glDisable(GL_LIGHT0);
        glDisable(GL_LIGHTING);
        glDisable(GL_COLOR_MATERIAL);
    }
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glFogf(GL_FOG_START, 4.f);
    glFogf(GL_FOG_END, 14.f);
    if(effects.crack && effects.crackStage>0) {
        const auto cell=*effects.crack;
        constexpr float lines[][4]{
            {.12f,.18f,.36f,.44f},{.36f,.44f,.53f,.53f},{.53f,.53f,.76f,.83f},{.36f,.44f,.20f,.62f},
            {.53f,.53f,.71f,.40f},{.71f,.40f,.86f,.23f},{.53f,.53f,.47f,.76f},{.47f,.76f,.32f,.88f},
            {.71f,.40f,.94f,.49f},{.76f,.83f,.94f,.91f},{.36f,.44f,.15f,.39f},{.47f,.76f,.59f,.95f}};
        glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glLineWidth(2.f);
        glBegin(GL_LINES);
        const float height=bedPart(effects.crackedMaterial)?.5f:1.f;
        for(int face=0;face<6;++face) {
            const auto direction=neighbors[face];
            const auto& o=vertices[face][0];const auto& u=vertices[face][3];const auto& v=vertices[face][1];
            for(int i=0;i<effects.crackStage*4;++i)
                for(int pair=0;pair<2;++pair) {
                    const auto x=lines[i][pair*2],y=lines[i][pair*2+1];
                    glColor4f(.035f,.022f,.017f,.84f);
                    glVertex3f(cell.x-referenceX+o[0]+(u[0]-o[0])*x+(v[0]-o[0])*y+direction.x*.002f,
                        cell.y+height*(o[1]+(u[1]-o[1])*x+(v[1]-o[1])*y)+direction.y*.002f,
                        cell.z-referenceZ+o[2]+(u[2]-o[2])*x+(v[2]-o[2])*y+direction.z*.002f);
                }
        }
        glEnd(); glLineWidth(1.f);glDisable(GL_BLEND);
    }
    const auto drawHostile=[&](const Vec3* enemy,Hostile kind,float death,bool hitFlash,float gait,float stride) {
        glPushMatrix();
        glTranslatef(float(enemy->x-referenceX),float(enemy->y),float(enemy->z-referenceZ));
        if(death>=1.f) {
            const float time=(death-1.f)/.55f;
            glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);
            glRotatef(float(std::atan2(eye.x-enemy->x,eye.z-enemy->z)*57.29578),0,1,0);
            glBegin(GL_QUADS);
            for(int i=0;i<14;++i) {
                const float angle=i*2.399963f;
                const float cx=std::cos(angle)*(.14f+time*.9f),cz=std::sin(angle)*.17f;
                const float y=.22f+time*(.55f+.09f*i),w=.11f+time*.16f;
                const float shade=.21f+(i%4)*.07f;
                glColor4f(shade,shade,shade*.94f,(1-time)*.92f);
                glVertex3f(cx-w,y-w,cz);glVertex3f(cx+w,y-w,cz);
                glVertex3f(cx+w,y+w,cz);glVertex3f(cx-w,y+w,cz);
            }
            glEnd();glDepthMask(GL_TRUE);glEnable(GL_CULL_FACE);glDisable(GL_BLEND);
        } else {
            glRotatef(float(std::atan2(eye.x-enemy->x,eye.z-enemy->z)*57.29578),0,1,0);
            const auto fall=std::clamp(death/.26f,0.f,1.f);
            glTranslatef(0,.29f*fall,0);
            glRotatef(89.f*fall,0,0,1);
            if(!hitFlash) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D,kind==Hostile::skeleton?textures_[int(Material::wool)]:kind==Hostile::griefer?textures_[int(Material::leaves)]:entityTextures_[0]?entityTextures_[0]:textures_[int(Material::slate)]);
            }
            const auto body=[&](float w,float h,float d,float x,float y,float z) {
                const auto tint=kind==Hostile::skeleton?Color{1.f,1.f,.89f}:
                    kind==Hostile::griefer?Color{.67f,.83f,.37f}:kind==Hostile::wraith?Color{.92f,.31f,.49f}:Color{.86f,.86f,.86f};
                dropBox(w,h,d,x,y,z,hitFlash?Color{1,1,1}:tint,hitFlash);
            };
            body(.52f,.82f,.32f,0,.8f,0);
            body(.43f,.40f,.36f,0,1.42f,0);
            const auto step=death>0?0.f:std::sin(gait)*.163f*stride;
            body(.16f,.47f,.18f,-.14f,.23f,step);
            body(.16f,.47f,.18f,.14f,.23f,-step);
            if(kind==Hostile::skeleton) {
                dropBox(.07f,.68f,.08f,.42f,1.02f,.19f,{.63f,.39f,.20f},true);
                dropBox(.18f,.07f,.08f,.39f,1.32f,.19f,{.63f,.39f,.20f},true);
            } else if(kind==Hostile::griefer) {
                body(.24f,.32f,.22f,-.24f,.18f,.13f);
                body(.24f,.32f,.22f,.24f,.18f,.13f);
            }
            glDisable(GL_TEXTURE_2D);
            const auto eyes=hitFlash?Color{1,1,1}:Color{.64f,.84f,.83f};
            dropBox(.07f,.05f,.025f,-.10f,1.46f,.18f,eyes,true);
            dropBox(.07f,.05f,.025f,.10f,1.46f,.18f,eyes,true);
        }
        glPopMatrix();
    };
    if(enemy) drawHostile(&*enemy,Hostile::brine,effects.enemyDeath,hitFlash,effects.enemyGait,effects.enemyStride);
    for(const auto& other:effects.hostiles)
        if(other) drawHostile(&other->position,other->kind,other->death,other->flash,other->gait,other->stride);
    for(const auto& animal:livestock) {
        if(!animal.feet) continue;
        const auto p=*animal.feet;
        glPushMatrix();
        glTranslatef(float(p.x-referenceX),float(p.y),float(p.z-referenceZ));
        glRotatef(animal.yaw,0,1,0);
        const auto size=animal.size();
        glScalef(size,size,size);
        if(animal.chicken) {
            const auto light=std::max(daylight*.82f,effects.chickenLight);
            const auto plumage=animal.hit>0?Color{1,1,1}:Color{.92f*light,.89f*light,.76f*light};
            dropBox(.42f,.38f,.50f,0,.42f,0,plumage,animal.hit>0);
            dropBox(.23f,.26f,.24f,0,.65f,.26f,plumage,animal.hit>0);
            dropBox(.13f,.09f,.15f,0,.64f,.42f,{.92f*light,.65f*light,.19f*light},true);
            const auto step=std::sin(animal.gait)*.105f*animal.stride;
            for(float x:{-.10f,.10f}) dropBox(.05f,.25f,.08f,x,.14f,x<0?step:-step,{.82f*light,.57f*light,.25f*light},true);
            glPopMatrix();
            continue;
        }
        const auto skin=entityTextures_[animal.sheep?1:2];
        if(animal.hit<=0 && animal.woolRegrow<=0) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D,skin?skin:textures_[int(animal.sheep?Material::wool:Material::soil)]);
        }
        const bool flash=animal.hit>0;
        const auto body=[&](float w,float h,float d,float x,float y,float z) {
            dropBox(w,h,d,x,y,z,flash?Color{1,1,1}:animal.woolRegrow>0?Color{.62f,.48f,.38f}:Color{.91f,.91f,.91f},flash || animal.woolRegrow>0);
        };
        body(animal.sheep?.65f:.77f,animal.sheep?.52f:.64f,animal.sheep?.86f:1.13f,0,.70f,0);
        body(animal.sheep?.32f:.42f,.38f,.42f,0,.89f,animal.sheep?.47f:.64f);
        const auto step=std::sin(animal.gait)*.13f*animal.stride;
        for(float x:{-.20f,.20f}) for(float z:{-.27f,.27f})
            body(.15f,.46f,.15f,x,.24f,z+(x*z>0?step:-step));
        glDisable(GL_TEXTURE_2D);
        if(animal.love>0 && animal.growth<=0) {
            const float bob=.04f*std::sin(seconds*3.f);
            const Color pink{.90f,.26f,.33f};
            dropBox(.09f,.095f,.04f,-.045f,1.40f+bob,0,pink,true);
            dropBox(.09f,.095f,.04f,.045f,1.40f+bob,0,pink,true);
            dropBox(.085f,.085f,.04f,0,1.34f+bob,0,pink,true);
        }
        const auto accent=flash?Color{1,1,1}:animal.sheep?Color{.26f,.20f,.17f}:Color{.83f,.74f,.57f};
        if(animal.sheep) {
            dropBox(.17f,.067f,.12f,-.23f,1.f,.49f,accent,flash);
            dropBox(.17f,.067f,.12f,.23f,1.f,.49f,accent,flash);
        } else {
            dropBox(.10f,.20f,.093f,-.22f,1.14f,.62f,accent,flash);
            dropBox(.10f,.20f,.093f,.22f,1.14f,.62f,accent,flash);
            dropBox(.46f,.17f,.18f,0,.79f,.86f,flash?Color{1,1,1}:Color{.60f,.41f,.36f},flash);
        }
        glPopMatrix();
    }
    if(!effects.arrows.empty()) {
        glColor3f(.87f,.76f,.53f);
        glLineWidth(2);
        glBegin(GL_LINES);
        for(const auto& [tail,point]:effects.arrows) {
            glVertex3d(tail.x-referenceX,tail.y,tail.z-referenceZ);
            glVertex3d(point.x-referenceX,point.y,point.z-referenceZ);
        }
        glEnd();glLineWidth(1);
    }
    for(const auto f:effects.fish) {
        glPushMatrix();
        glTranslatef(float(f.x-referenceX),float(f.y),float(f.z-referenceZ));
        glRotatef(seconds*45.f+float(f.x*13),0,1,0);
        dropBox(.18f,.17f,.44f,0,0,0,{.52f,.76f,.82f},true);
        dropBox(.12f,.21f,.08f,0,0,-.25f,{.26f,.49f,.57f},true);
        glPopMatrix();
    }
    auto plants=[&](const Mesh& mesh) {
        for(const auto& face:mesh.plants) {
            const auto c=face.cell;
            const double dx=eye.x-c.x-.5,dz=eye.z-c.z-.5;
            const double distance=std::hypot(dx,dz);
            if(distance>31) continue;
            glPushMatrix();
            glTranslatef(float(c.x-referenceX+.5),float(c.y),float(c.z-referenceZ+.5));
            glRotatef(float(std::atan2(dx,dz)*57.29578),0,1,0);
            const float light=.18f+daylight*.6f;
            const auto material=tint(face.material);
            glColor3f(material.r*light,material.g*light,material.b*light);
            glBegin(GL_TRIANGLES);
            for(int blade=-2;blade<=2;++blade) {
                const float x=blade*.113f;
                glVertex3f(x-.045f,0,0); glVertex3f(x+.063f,0,0);
                glVertex3f(x*1.34f,(wheatCrop(face.material)?.25f+.21f*(int(face.material)-int(Material::wheatSeedling)):.52f)-std::abs(blade)*.052f,0);
            }
            glEnd();
            glPopMatrix();
        }
    };
    glDisable(GL_CULL_FACE);
    plants(mesh_);
    for(const auto& [key,mesh]:meshes_) plants(mesh);
    glEnable(GL_CULL_FACE);
    drawDrops(drops, eye, referenceX, referenceZ, seconds, textures_);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    if(effects.underwater) glDisable(GL_CULL_FACE);
    drawMeshes(eye,referenceX,referenceZ,2,clipDistance);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
    drawMeshes(eye,referenceX,referenceZ,3,clipDistance);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_EQUAL);
    drawMeshes(eye,referenceX,referenceZ,3,clipDistance);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);

    const auto equipped=inventory.hotbar.selectedStack().item;
    if(!menuOpen && !dead && pause==PausePage::closed &&
       (itemTool(equipped)!=Tool::hand || equipped==Item::bow)) {
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        const float arc=std::sin(swing*3.14159f);
        glTranslatef(.83f-.42f*arc,-.58f+.32f*arc,-1.43f+.21f*arc);
        glRotatef(-21.f-53.f*arc,0,0,1);
        glRotatef(-16.f+42.f*arc,1,0,0);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,textures_[int(Material::timber)]);
        dropBox(.068f,.63f,.074f,0,.07f,0);
        const auto tool=itemTool(equipped);
        if(equipped==Item::bow) {
            dropBox(.24f,.10f,.067f,-.073f,.37f,0);
            dropBox(.24f,.10f,.067f,-.073f,-.23f,0);
            glDisable(GL_TEXTURE_2D);
            glColor3f(.65f,.6f,.48f); glBegin(GL_LINES);
            glVertex3f(-.18f,.40f,0);glVertex3f(-.19f,-.24f,0);glEnd();
        } else {
            glBindTexture(GL_TEXTURE_2D,textures_[int(toolTier(equipped)>=4 ? Material::ironBlock :
                                                  toolTier(equipped)>=2 ? Material::stone:Material::planks)]);
            if(tool==Tool::sword) {
                dropBox(.26f,.063f,.09f,0,.23f,0);
                dropBox(.12f,.53f,.065f,0,.51f,0);
            } else if(tool==Tool::axe) dropBox(.37f,.20f,.09f,-.082f,.34f,0);
            else if(tool==Tool::shovel) dropBox(.18f,.24f,.07f,0,.42f,0);
            else dropBox(.39f,.075f,.072f,0,.38f,0);
            glDisable(GL_TEXTURE_2D);
        }
    }
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, width, height, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    if(effects.underwater) {
        glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(.07f,.34f,.68f,.39f);rect({0,0,width,height});
        glDisable(GL_BLEND);
    }
    glColor3f(.83f, .81f, .72f);
    glBegin(GL_LINES);
    glVertex2i(width / 2 - 5, height / 2);
    glVertex2i(width / 2 + 6, height / 2);
    glVertex2i(width / 2, height / 2 - 5);
    glVertex2i(width / 2, height / 2 + 6);
    glEnd();
    print(font, 18, 30, overlay);
    if (detailed) print(font, 18, 51, status);

    const auto glyphs=[&](std::initializer_list<std::pair<const char*,const char*>> actions) {
        int x=14;
        const int y=height-28;
        for(const auto& [button,label]:actions) {
            const auto cap=12+8*int(std::strlen(button));
            if(x+cap+8*int(std::strlen(label))+10>width) break;
            glColor3f(.18f,.23f,.22f); rect({x,y,cap,20});
            glColor3f(.91f,.87f,.73f); print(font,x+6,y+14,button);
            glColor3f(.87f,.85f,.78f); print(font,x+cap+5,y+14,label);
            x+=cap+8*int(std::strlen(label))+18;
        }
    };
    if (dead) {
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(.25f,.032f,.025f,.76f); rect({0,0,width,height});
        glDisable(GL_BLEND);
        glColor3f(1.f,.85f,.74f);
        print(font,width/2-36,height/2-20,"YOU DIED");
        print(font,width/2-96,height/2+18,effects.controllerGlyphs?"A  RESPAWN":"ENTER OR CLICK TO RESPAWN");
        return;
    }
    if (testDay) print(font, 18, 72, "F3 TEST DAY CYCLE");
    if (pause != PausePage::closed) {
        drawPause(font, width, height, mouseX, mouseY, graphics, pause);
        if(effects.controllerGlyphs) glyphs({{"LS","Move pointer"},{"A","Select"},{"B","Back"}});
        return;
    }
    if (menuOpen) {
        drawInventory(font, width, height, inventory, mouseX, mouseY, textures_, side,effects.creative,effects.controllerGlyphs);
        if(effects.recipeSelection>=0) {
            const UiRect panel{width/2-135,height/2-137,270,274};
            glColor3f(.075f,.09f,.085f);rect(panel);
            glColor3f(.93f,.87f,.72f);print(font,panel.x+16,panel.y+22,"RECIPE BOOK");
            for(int i=0;i<int(controllerRecipes.size());++i) {
                const int y=panel.y+40+i*22;
                if(i==effects.recipeSelection) {
                    glColor3f(.24f,.33f,.28f);rect({panel.x+8,y-15,panel.width-16,20});
                }
                const auto& preset=controllerRecipes[i];
                if(preset.width>effects.recipeGrid || preset.height>effects.recipeGrid) glColor3f(.55f,.55f,.51f);
                else glColor3f(.91f,.86f,.72f);
                print(font,panel.x+16,y,preset.name);
            }
            if(effects.recipeFeedback) print(font,panel.x+12,panel.y+255,effects.recipeFeedback);
            glyphs({{"D-PAD","Browse"},{"A","Fill grid"},{"Y","Craft"},{"B","Back"}});
        } else if(effects.controllerGlyphs) {
            if(!side.catalog && side.title && std::string_view(side.title).starts_with("CRAFTING"))
                glyphs({{"D-PAD","Slots"},{"A","Stack"},{"X","Split / place one"},{"Y","Quick move"},{"RB","Recipes"},{"B","Close"}});
            else glyphs({{"D-PAD","Slots"},{"A","Stack"},{"X","Split / place one"},{"Y","Quick move"},{"B","Close"}});
        }
        return;
    }
    const auto& hotbar = inventory.hotbar;
    const int size = std::clamp(width / 15, 24, 55);
    const int start = (width - Hotbar::slots * size) / 2;
    const int topSlot = height - size - 24;
    for (int i = 0; i < Hotbar::slots; ++i)
        slot(font, {start + i * size, topSlot, size - 3, size - 3}, hotbar.stacks()[i],
             i == hotbar.selected(), effects.controllerGlyphs?0:char('0' + (i + 1) % Hotbar::slots), textures_,effects.creative?"INF":nullptr);
    char label[96];
    const auto name = itemName(hotbar.selectedStack().item);
    std::snprintf(label, sizeof(label), "%.*s", int(name.size()), name.data());
    if(effects.creative) {
        glColor3f(.92f,.83f,.66f);
        print(font,start,topSlot-20,"CREATIVE");
    }
    for (int i = 0; !effects.creative && i < 10; ++i) {
        const int x = start + i * 19, y = topSlot - 30;
        glColor3f(.25f,.13f,.12f);
        rect({x,y,5,8}); rect({x+9,y,5,8}); rect({x+2,y+4,10,7}); rect({x+5,y+10,4,4});
        const float fraction = std::clamp((health - i * 10) / 10.f, 0.f, 1.f);
        if (fraction > 0) {
            glColor3f(.84f,.19f,.16f);
            rect({x,y,5,8}); rect({x+2,y+4,int(10*fraction),7});
            if (fraction > .5f) { rect({x+9,y,5,8}); rect({x+5,y+10,4,4}); }
        }
    }
    if (sleeping) {
        glColor3f(.91f,.84f,.69f); print(font,width/2-64,height/2+42,"RESTING");
    }
    glColor3f(.9f, .87f, .79f);
    print(font, start, topSlot - 8, label);
    if(effects.controllerGlyphs) glyphs({{"RT","Mine / attack"},{"LT","Use / place"},{"LB/RB","Hotbar"},{"A","Jump"},{"Y","Inventory"}});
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
