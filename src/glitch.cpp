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
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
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
    const int pulse=int(noise(tick^0xa71aU)%8);
    const int jitter=int(noise(tick/2)%9)-4;
    const auto u=[&](float x){return std::clamp(x,.5f,width-.5f)/textureWidth;};
    const auto v=[&](float y){return std::clamp(height-y,.5f,height-.5f)/textureHeight;};
    const auto band=[&](int top,int bottom,int offset,int vertical) {
        const float left=u(float(offset)),right=u(float(width+offset));
        const float upper=v(float(top+vertical)),lower=v(float(bottom+vertical));
        glTexCoord2f(left,upper);glVertex2i(0,top);
        glTexCoord2f(right,upper);glVertex2i(width,top);
        glTexCoord2f(right,lower);glVertex2i(width,bottom);
        glTexCoord2f(left,lower);glVertex2i(0,bottom);
    };
    for(int channel=0;channel<3;++channel) {
        glColorMask(channel==0,channel==1,channel==2,GL_FALSE);
        glBegin(GL_QUADS);
        for(int top=0;top<height;) {
            const auto roll=noise(tick*733u+unsigned(top)*19u);
            const int bottom=std::min(height,top+12+int(roll%45));
            const bool tear=roll%9<2;
            const int horizontal=jitter+(tear?(int((roll>>9)%93)-46):0);
            const int split=2+(tear?5:pulse/2);
            band(top,bottom,horizontal+(channel-1)*split,tear?int((roll>>17)%13)-6:0);
            top=bottom;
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
    for(unsigned i=0;i<44;++i) {
        const auto roll=noise(tick*811u+i*211u);
        const int x=int(roll%unsigned(width)), y=int((roll>>13)%unsigned(height));
        const float strength=.12f+float(roll%14)*.01f;
        if(i%3==0) glColor4f(.85f,.26f,.51f,strength);
        else glColor4f(.22f,.69f,.74f,strength);
        bar(x,y,5+int((roll>>6)%112),1+int((roll>>19)%3));
    }
    glEnd();
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}
}
