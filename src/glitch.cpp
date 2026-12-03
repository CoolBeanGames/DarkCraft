#include "render.hpp"

#include <windows.h>
#include <gl/GL.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace darkcraft {
namespace {
std::uint32_t noise(std::uint32_t value) {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}
}

void SceneRenderer::drawGlitch(int width,int height,double seconds) {
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_PIXEL_MODE_BIT|GL_TEXTURE_BIT|GL_TRANSFORM_BIT|GL_CURRENT_BIT);
    if(!glitchTexture_) glGenTextures(1,&glitchTexture_);
    const int textureWidth=int(std::bit_ceil(unsigned(width)));
    const int textureHeight=int(std::bit_ceil(unsigned(height)));
    glBindTexture(GL_TEXTURE_2D,glitchTexture_);
    if(glitchWidth_!=textureWidth || glitchHeight_!=textureHeight) {
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,textureWidth,textureHeight,0,GL_RGB,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glitchWidth_=textureWidth;
        glitchHeight_=textureHeight;
    }
    glReadBuffer(GL_BACK);
    glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,width,height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_FOG);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_REPLACE);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0,width,height,0,-1,1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    const auto tick=std::uint32_t(std::fmod(seconds*18.,4294967296.));
    const auto burst=noise((tick/6)^0xa71au);
    const bool hardBurst=burst%5<3;
    const float scale=std::clamp(height/1080.f,.45f,3.f);
    const auto pixels=[&](int amount){return int(amount*scale);};
    const int jitter=pixels(int(noise(tick/2)%25)-12);
    const auto u=[&](float x){return std::clamp(x,.5f,width-.5f)/textureWidth;};
    const auto v=[&](float y){return std::clamp(height-y,.5f,height-.5f)/textureHeight;};
    const auto copy=[&](int x,int y,int w,int h,int fromX,int fromY) {
        const float left=u(float(fromX)),right=u(float(fromX+w));
        const float top=v(float(fromY)),bottom=v(float(fromY+h));
        glTexCoord2f(left,top);glVertex2i(x,y);
        glTexCoord2f(right,top);glVertex2i(x+w,y);
        glTexCoord2f(right,bottom);glVertex2i(x+w,y+h);
        glTexCoord2f(left,bottom);glVertex2i(x,y+h);
    };
    for(int channel=0;channel<3;++channel) {
        glColorMask(channel==0,channel==1,channel==2,GL_FALSE);
        glBegin(GL_QUADS);
        for(int top=0;top<height;) {
            const auto roll=noise(tick*733u+unsigned(top)*19u);
            const int rows=std::min(height-top,std::max(1,pixels(22+int(roll%109))));
            const bool tear=roll%10<(hardBurst?6u:3u);
            const int slide=tear?(int((roll>>9)%37)-18)*width/100:0;
            const int split=pixels(tear?14+int((roll>>23)%24):7);
            const int rise=tear?pixels(int((roll>>16)%49)-24):0;
            copy(0,top,width,rows,jitter+slide+(channel-1)*split,top+rise);
            top+=rows;
        }
        // Copy chunks from unrelated parts of the frame, with channels slightly out of register.
        for(unsigned i=0;i<(hardBurst?16u:8u);++i) {
            const auto key=noise((burst^tick/2)+i*467u);
            const int w=std::max(1,width*(8+int(key%23))/100);
            const int h=std::min(height,std::max(1,pixels(16+int((key>>9)%79))));
            const int x=int((key>>16)%unsigned(width-w+1));
            const int y=int(noise(key+1)%unsigned(height-h+1));
            const int fromX=int(noise(key+2)%unsigned(width-w+1))+pixels((channel-1)*11);
            const int fromY=int(noise(key+3)%unsigned(height-h+1));
            copy(x,y,w,h,fromX,fromY);
        }
        glEnd();
    }
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    const auto bar=[](int x,int y,int w,int h) {
        glVertex2i(x,y);glVertex2i(x+w,y);glVertex2i(x+w,y+h);glVertex2i(x,y+h);
    };
    glBegin(GL_QUADS);
    glColor4f(.02f,.025f,.035f,.24f);
    for(int y=int(tick%4);y<height;y+=4) bar(0,y,width,1);
    const int drift=int(tick%unsigned(height+45))-45;
    glColor4f(.10f,.23f,.27f,.18f);
    bar(0,drift*5%height,width,38);
    for(unsigned i=0;i<64;++i) {
        const auto roll=noise(tick*811u+i*211u);
        const int x=int(roll%unsigned(width)), y=int((roll>>13)%unsigned(height));
        const float strength=.18f+float(roll%22)*.01f;
        if(i%3==0) glColor4f(.85f,.26f,.51f,strength);
        else glColor4f(.22f,.69f,.74f,strength);
        bar(x,y,pixels(5+int((roll>>6)%180)),std::max(1,pixels(1+int((roll>>19)%6))));
        if(i>=8) continue;
        if(i%2) glColor4f(.01f,.01f,.02f,.68f);
        else glColor4f(.13f,.72f,.67f,.26f);
        bar(x,y,width/8+pixels(int((roll>>10)%113)),std::max(1,pixels(9+int((roll>>24)%27))));
    }
    glEnd();
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}
}
